
// Lights everything that is in view, from what the G-buffer holds of it. See Graphics/Effects/ZNLighting.
#include "fullscreen.hlsli"

#define MAX_DISCO_SOURCES 4

// A facet-covered mirror body (disco ball, monster's mirror tiles) that scatters each
// spotlight onto the room. See ComputeDiscoCaustics below. Must match DiscoSourceData in
// ZNLighting.cpp (2x float4 = 32 bytes).
struct DiscoSourceData
{
    float3 center;        // world-space center of the reflecting body
    float  facetGridN;    // facet grid resolution (cells per lat/long axis)
    float3 rotationDeg;   // current X/Y/Z rotation (deg); must match Transform::rotation's
                           // Rx*Ry*Rz composition order (ZNTransform.h)
    float  brightness;    // overall intensity multiplier
};

#include "spot_light.hlsli"

struct PointLightData
{
    float3 position;
    float intensity;
    float3 color;
    float radius;
    float attenuationConstant;
    float attenuationLinear;
    float attenuationQuadratic;
    int   shadow;   // which cube of lampShadows, below 0: none
};

// As they come: float4 only, which every compiler lays out in the same way.
struct PointLightRows { float4 positionIntensity, colorRadius, attenuationShadow; };

// Must match LightingConstants in ZNLighting.cpp.
cbuffer cbLight : register(b0)
{
    // Directional Light
    float3 dirLightDirection;
    float dirLightIntensity;
    float3 dirLightColor;
    float dirAmbientIntensity;

    // Camera
    float3 viewPosition;
    int numSpotLights;

    // View mode
    int unlitMode;  // 1 = skip lighting, output baseColor directly (wireframe/unlit)
    int numPointLights;
    int numDiscoSources;
    int _cbPad;

    // Disco sources array
    DiscoSourceData discoSources[MAX_DISCO_SOURCES];
};

// G-Buffer textures
Texture2D baseColorTexture : register(t0);
Texture2D normalTexture : register(t1);
Texture2D worldPosTexture : register(t2);
Texture2D armTexture : register(t3);  // ARM: R=AO, G=Roughness, B=Metallic
Texture2D emissiveTexture : register(t4);    // Self-illumination written by the GBuffer pass
Texture2D occlusionTexture : register(t5);   // r: openness of the surroundings, g: sunlight that arrives
TextureCube irradianceCube : register(t6);   // IBL diffuse irradiance (cosine-convolved surroundings); black without any
TextureCube prefilteredCube : register(t7);  // IBL specular, roughness-mip chain (GGX prefiltered)
Texture2D brdfLUT : register(t8);            // Split-sum BRDF LUT (scale,bias in .rg)
TextureCubeArray lampDepth : register(t9);     // depth around each lamp, see ZNLampShadows. Twice, as Metal
TextureCubeArray lampShadows : register(t10);  // tells reading and comparing apart
StructuredBuffer<SpotLightRows> spotLights : register(t11);
StructuredBuffer<PointLightRows> pointLights : register(t12);
TextureCubeArray spotDepth : register(t13);    // the same of spotlights, see ZNSpotShadows
TextureCubeArray spotShadows : register(t14);

SamplerState sampler0 : register(s0);
SamplerComparisonState shadowSampler : register(s1);
SamplerState clamped : register(s2);

SpotLightData GetSpotLight(int index)
{
    return ReadSpotLight(spotLights[index]);
}

PointLightData GetPointLight(int index)
{
    const PointLightRows rows = pointLights[index];
    PointLightData light;
    light.position = rows.positionIntensity.xyz;
    light.intensity = rows.positionIntensity.w;
    light.color = rows.colorRadius.xyz;
    light.radius = rows.colorRadius.w;
    light.attenuationConstant = rows.attenuationShadow.x;
    light.attenuationLinear = rows.attenuationShadow.y;
    light.attenuationQuadratic = rows.attenuationShadow.z;
    light.shadow = (int)rows.attenuationShadow.w;
    return light;
}

#include "pbr.hlsli"

// ============================================================================
// Disco caustics (single-bounce mirror-facet scatter)
// ============================================================================
//
// Physically-motivated stand-in for light reflecting off a disco ball's (or the monster's
// mirror-tile) small mirror facets and landing on the room. NOT a full raytrace and NOT
// re-reflected — each spotlight bounces exactly once off the nearest matching facet.
//
// For a surface pixel P and a reflecting body centered at C (treated as a point since it's
// small relative to the room), the beam that could reach P travels along d = normalize(P-C).
// A facet reflects spotlight L into direction d only if the facet normal equals the half
// vector h = normalize(dirToLight + d). A perfect mirror sphere has every h, so no dots — the
// DOTS come from facets being discrete: we rotate h back into the body's local frame (undoing
// its spin) and snap it to a lat/long facet grid; a glint appears only where h lands near a
// facet center. As the body spins, the set of matching facets sweeps -> the dots sweep, in
// the same direction and speed as the real rotation. Color/intensity come straight from the
// live spotlight, so any (e.g. music-driven) change shows up immediately.

float DiscoHash(float2 c)
{
    return frac(sin(dot(c, float2(127.1f, 311.7f))) * 43758.5453f);
}

// Builds the same Rx*Ry*Rz rotation matrix as Transform::GetWorldMatrix() (ZNTransform.h). Callers
// use mul(M, v) to apply its inverse (world->local) without an explicit transpose: for a rotation
// matrix, mul(M,v) with v as a column vector equals v * transpose(M).
float3x3 EulerXYZToMatrix3(float3 rotDeg)
{
    float cx = cos(radians(rotDeg.x)), sx = sin(radians(rotDeg.x));
    float cy = cos(radians(rotDeg.y)), sy = sin(radians(rotDeg.y));
    float cz = cos(radians(rotDeg.z)), sz = sin(radians(rotDeg.z));

    float3x3 Rx = float3x3(1, 0, 0,     0, cx, -sx,   0, sx, cx);
    float3x3 Ry = float3x3(cy, 0, -sy,  0, 1, 0,      sy, 0, cy);
    float3x3 Rz = float3x3(cz, -sz, 0,  sz, cz, 0,    0, 0, 1);

    return mul(mul(Rx, Ry), Rz);
}

float3 ComputeDiscoCaustics(float3 worldPos, float3 N)
{
    float3 result = float3(0.0f, 0.0f, 0.0f);

    for (int s = 0; s < numDiscoSources; ++s)
    {
        DiscoSourceData disco = discoSources[s];
        float3 C = disco.center;

        float3 toPixel = worldPos - C;
        float pixelDist = length(toPixel);
        if (pixelDist < 1e-4f)
            continue;
        float3 d = toPixel / pixelDist; // body -> pixel direction (the outgoing beam)

        // Receiver term: how squarely the beam (traveling along d) strikes this surface.
        float NdotBeam = max(dot(N, -d), 0.0f);
        if (NdotBeam <= 0.0f)
            continue;

        // Beam distance falloff (keeps far glints from over-brightening).
        float atten = 1.0f / (1.0f + 2.0f * pixelDist * pixelDist);

        // Undo the body's full XYZ spin so facets are evaluated in its local frame.
        float3x3 discoRotInv = EulerXYZToMatrix3(disco.rotationDeg); // see mul(M,v) note above

        for (int i = 0; i < numSpotLights; ++i)
        {
            SpotLightData spot = GetSpotLight(i);

            float3 dirToLight = normalize(spot.position - C); // body -> light

            // Avoid normalizing opposite vectors.
            float3 hSum = dirToLight + d;
            if (dot(hSum, hSum) < 1e-8f)
                continue;
            float3 h = normalize(hSum);                       // required facet normal (world)

            // Only facets that actually face both the light and the pixel can reflect.
            if (dot(h, dirToLight) <= 0.0f || dot(h, d) <= 0.0f)
                continue;

            // Rotate the required normal into the body's local frame (full X/Y/Z spin).
            float3 hLocal = mul(discoRotInv, h);

            // Snap to a lat/long facet grid; distance to the nearest facet center = glint.
            float phi   = atan2(hLocal.z, hLocal.x);              // [-PI, PI]
            float theta = acos(clamp(hLocal.y, -1.0f, 1.0f));     // [0, PI]
            float2 uv = float2(phi / (2.0f * PI) + 0.5f, theta / PI);
            float2 cell = uv * disco.facetGridN;
            float2 cellId = floor(cell);
            float2 frc = frac(cell) - 0.5f;

            float distToCenter = length(frc) * 2.0f; // 0 at facet center -> ~1 at edge
            float glint = saturate(1.0f - distToCenter / 0.6f);
            glint = glint * glint * glint;           // sharpen into a tight dot
            if (glint <= 0.0f)
                continue;

            // Irregular sparkle: some facets brighter than others (a real ball isn't uniform).
            float facetVar = 0.6f + 0.4f * DiscoHash(cellId + float2(s * 17.0f, i * 7.0f));

            // Gate by whether the spotlight is actually aimed at the body.
            float3 spotToBody = normalize(C - spot.position);
            float coneCos = dot(spotToBody, normalize(spot.direction));
            float coneFactor = saturate((coneCos - spot.outerCutoff) /
                                        max(spot.innerCutoff - spot.outerCutoff, 1e-4f));

            result += spot.color * spot.intensity * disco.brightness
                    * glint * facetVar * coneFactor * atten * NdotBeam;
        }
    }

    return result;
}

// ============================================================================

#include "noise.hlsli"

// How much of a lamp is seen from a point, 0..1. The lamp is as large as kLamp, so shadows get softer
// away from what casts them.
float LampLight(float3 at, float3 normal, PointLightData lamp, float distance, float noise)
{
    static const float kLamp = 0.07f;      // its radius, m
    static const float kNear = 0.05f;      // ZNLampShadows::kNear
    static const float kTexel = 2.f / 512; // of ZNLampShadows::kSize, 1 m away
    static const int   kSearch = 8, kSamples = 16;

    const float  scale = lamp.radius / (lamp.radius - kNear);   // depth = scale * (1 - kNear / metres)
    const float  texel = kTexel * distance;
    const float3 ray = (at - lamp.position) / distance;
    const float  facing = max(-dot(ray, normal), 0.12f);
    const float3 to = at + normal * (0.004f + 1.5f * texel) - lamp.position;
    const float3 side = normalize(cross(ray, abs(ray.y) < 0.9f ? float3(0.f, 1.f, 0.f) : float3(1.f, 0.f, 0.f)));
    const float3 up = cross(side, ray);

    // Everything around the point is looked at where its ray meets the surface, so that shades nothing itself.
    float found = 0.f, total = 0.f;
    [loop] for (int i = 0; i < kSearch; ++i)
    {
        const float angle = i * 2.39996323f + noise * 6.2831853f;
        float3 off = 1.6f * kLamp * sqrt((i + 0.5f) / kSearch) * (cos(angle) * side + sin(angle) * up);
        off += ray * dot(off, normal) / facing;
        const float3 way = abs(to + off);
        const float  mine = max(way.x, max(way.y, way.z));
        const float  there = kNear / max(1.f - lampDepth.SampleLevel(clamped, float4(to + off, lamp.shadow), 0).r / scale, 1e-4f);
        if (there < mine - 0.01f)
        {
            total += there / mine;
            found += 1.f;
        }
    }
    [branch] if (found < 0.5f)
        return 1.f;
    [branch] if (found > kSearch - 0.5f)
        return 0.f;   // nothing but shade around: another room, mostly
    const float part = max(total / found, 0.05f);   // of the way, where the thing in between is
    const float radius = clamp(kLamp * (1.f - part) / part, 1.2f * texel, 0.25f);

    float light = 0.f;
    [loop] for (int j = 0; j < kSamples; ++j)
    {
        const float angle = j * 2.39996323f + noise * 6.2831853f;
        float3 off = radius * sqrt((j + 0.5f) / kSamples) * (cos(angle) * side + sin(angle) * up);
        off += ray * dot(off, normal) / facing;
        const float3 way = abs(to + off);
        const float  mine = max(way.x, max(way.y, way.z)) - 0.004f;
        light += lampShadows.SampleCmpLevelZero(shadowSampler, float4(to + off, lamp.shadow), scale * (1.f - kNear / mine));
    }
    return light / kSamples;
}

// The same for a spotlight, which has a flat picture of what it sees.
float SpotLight(float3 at, float3 normal, SpotLightData light, float noise)
{
    static const float kLamp = 0.06f;       // its radius, m
    static const float kTexel = 2.f / 1024; // of ZNSpotShadows::kSize
    static const int   kSearch = 8, kSamples = 16;

    const float  scale = light.range / (light.range - kSpotNear);   // depth = scale * (1 - kSpotNear / metres)
    const float3 away = at - light.position;
    const float  texel = kTexel * light.spread * max(dot(away, light.direction), kSpotNear);
    const float3 ray = normalize(away);
    const float  facing = max(-dot(ray, normal), 0.12f);
    const float3 to = away + normal * (0.004f + 1.5f * texel);
    const float3 side = normalize(cross(ray, abs(ray.y) < 0.9f ? float3(0.f, 1.f, 0.f) : float3(1.f, 0.f, 0.f)));
    const float3 up = cross(side, ray);

    float found = 0.f, total = 0.f;
    [loop] for (int i = 0; i < kSearch; ++i)
    {
        const float angle = i * 2.39996323f + noise * 6.2831853f;
        float3 off = 1.6f * kLamp * sqrt((i + 0.5f) / kSearch) * (cos(angle) * side + sin(angle) * up);
        off += ray * dot(off, normal) / facing;
        const float3 way = to + off;
        const float  mine = max(dot(way, light.direction), kSpotNear);
        const float2 place = float2(dot(way, light.right), dot(way, light.up)) / (mine * light.spread);
        const float  there = kSpotNear / max(1.f - spotDepth.SampleLevel(clamped, InSpotShadow(light.shadow, place), 0).r / scale, 1e-4f);
        if (there < mine - 0.01f)
        {
            total += there / mine;
            found += 1.f;
        }
    }
    [branch] if (found < 0.5f)
        return 1.f;
    const float part = max(total / found, 0.05f);
    const float radius = clamp(kLamp * (1.f - part) / part, 1.2f * texel, 0.25f);

    float seen = 0.f;
    [loop] for (int j = 0; j < kSamples; ++j)
    {
        const float angle = j * 2.39996323f + noise * 6.2831853f;
        float3 off = radius * sqrt((j + 0.5f) / kSamples) * (cos(angle) * side + sin(angle) * up);
        off += ray * dot(off, normal) / facing;
        const float3 way = to + off;
        const float  mine = max(dot(way, light.direction), kSpotNear);
        const float2 place = float2(dot(way, light.right), dot(way, light.up)) / (mine * light.spread);
        seen += spotShadows.SampleCmpLevelZero(shadowSampler, InSpotShadow(light.shadow, place), scale * (1.f - kSpotNear / max(mine - 0.004f, kSpotNear)));
    }
    return seen / kSamples;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const int3 pixel = int3(input.pos.xy, 0);

    // Sample G-Buffer
    float4 baseColor = baseColorTexture.Load(pixel);

    // Unlit / wireframe mode: skip all lighting, output raw baseColor
    if (unlitMode != 0)
        return float4(baseColor.rgb, baseColor.a);
    float4 encodedNormal = normalTexture.Load(pixel);

    // Decode normal from [0,1] to [-1,1]
    float3 normal = encodedNormal.rgb * 2.0f - 1.0f;
    normal = normalize(normal);

    // Sample ARM texture (AO, Roughness, Metallic) - already converted in gbuffer pass
    float4 arm = armTexture.Load(pixel);
    float ao = arm.r;
    // Floored here too — this value also drives the split-sum IBL (prefiltered mip + BRDF LUT).
    float roughness = max(arm.g, MIN_ROUGHNESS);
    float metallic = arm.b;

    ao = max(ao, 0.1f);
    
    // Reconstruct world position
    float3 worldPos = worldPosTexture.Load(pixel).rgb;

    // Common vectors
    float3 N = normal;
    float3 V = normalize(viewPosition - worldPos);
    float3 albedo = baseColor.rgb;

    float3 Lo = float3(0.0f, 0.0f, 0.0f);

    // DIRECTIONAL LIGHT (PBR) with Shadow
    float3 L_dir = normalize(-dirLightDirection);
    const float2 occlusion = occlusionTexture.Load(pixel).rg;   // see occlusion.hlsli
    const float shadow = occlusion.g;
    ao *= occlusion.r;

    float3 radiance_dir = dirLightColor * dirLightIntensity * shadow;
    const float3 LoSun = CalculatePBR(N, V, L_dir, radiance_dir, albedo, metallic, roughness);

    // SPOT LIGHTS (PBR) - loop through all active spot lights
    for (int i = 0; i < numSpotLights; ++i)
    {
        SpotLightData spot = GetSpotLight(i);

        float3 spotLightVec = spot.position - worldPos;
        float spotDistance = length(spotLightVec);
        float3 L_spot = normalize(spotLightVec);

        // Distance attenuation
        float attenuation = 1.0f / (spot.attenuationConstant +
                                     spot.attenuationLinear * spotDistance +
                                     spot.attenuationQuadratic * spotDistance * spotDistance);

        // Cone cutoff (inner/outer)
        float theta = dot(L_spot, normalize(-spot.direction));
        float epsilon = spot.innerCutoff - spot.outerCutoff;
        float spotIntensity = clamp((theta - spot.outerCutoff) / epsilon, 0.0f, 1.0f);

        [branch] if (spot.shadow >= 0)
        {
            spotIntensity *= SpotFade(spot, spotDistance);
            [branch] if (spotIntensity > 0.0f && dot(N, L_spot) > 0.0f)
                spotIntensity *= SpotLight(worldPos, N, spot, PixelNoise(input.pos.xy));
        }

        float3 radiance_spot = spot.color * spot.intensity * attenuation * spotIntensity;
        Lo += CalculatePBR(N, V, L_spot, radiance_spot, albedo, metallic, roughness);
    }

    // POINT LIGHTS (PBR) - omnidirectional, distance-attenuated
    for (int j = 0; j < numPointLights; ++j)
    {
        PointLightData pt = GetPointLight(j);

        float3 ptVec     = pt.position - worldPos;
        float  ptDist    = length(ptVec);
        float3 L_pt      = normalize(ptVec);

        // Hard cutoff at radius (smooth rolloff in last 10%)
        float  falloff   = saturate(1.0f - ptDist / max(pt.radius, 0.001f));
        falloff          = falloff * falloff;

        // Inverse-square attenuation
        float  atten     = 1.0f / (pt.attenuationConstant +
                                    pt.attenuationLinear    * ptDist +
                                    pt.attenuationQuadratic * ptDist * ptDist);

        // Really skipped where no light arrives: looking for shadows takes far longer than all the rest.
        [branch] if (falloff * atten * pt.intensity > 0.002f && dot(N, L_pt) > 0.0f)
        {
            [branch] if (pt.shadow >= 0)
                atten *= LampLight(worldPos, N, pt, ptDist, PixelNoise(input.pos.xy));
            float3 radiance_pt = pt.color * pt.intensity * atten * falloff;
            Lo += CalculatePBR(N, V, L_pt, radiance_pt, albedo, metallic, roughness);
        }
    }

    // Most small lights cast no shadows, so at least corners and gaps get less of them.
    Lo = lerp(Lo * ao, Lo, 0.45f) + LoSun;

    // Image-Based Lighting (split-sum approximation, Karis 2013): diffuse irradiance +
    // roughness-prefiltered specular + BRDF LUT. irradianceCube/prefilteredCube are
    // made by ZNImageLight and black in a scene without surroundings.
    float NdotV = max(dot(N, V), 0.0f);
    float3 F0 = lerp(float3(0.04f, 0.04f, 0.04f), albedo, metallic);
    float3 F = FresnelSchlick(NdotV, F0);

    // Energy conservation: only the non-reflected (non-metallic) portion contributes diffuse.
    float3 kD = (1.0f - F) * (1.0f - metallic);
    float3 diffuseIBL = irradianceCube.Sample(sampler0, N).rgb * albedo;

    // Split-sum specular: sample the prefiltered mip matching this surface's roughness,
    // scale by (F0 * brdf.x + brdf.y) — the precomputed Fresnel/geometry integral.
    // kPrefilterMipCount-1 must match kMips-1 of ZNImageLight.cpp (currently 5 mips -> 4.0).
    static const float kMaxPrefilterMip = 4.0f;
    float3 R = reflect(-V, N);
    float3 prefilteredColor = prefilteredCube.SampleLevel(sampler0, R, roughness * kMaxPrefilterMip).rgb;
    float2 brdf = brdfLUT.Sample(sampler0, float2(NdotV, roughness)).rg;
    float3 specularIBL = prefilteredColor * (F0 * brdf.x + brdf.y);

    // Reflections see a narrower part of the surroundings than diffuse light does.
    const float specularAo = saturate(pow(abs(NdotV + ao), exp2(-16.0f * roughness - 1.0f)) - 1.0f + ao);
    float3 ambient = (kD * diffuseIBL * ao + specularIBL * specularAo) * dirAmbientIntensity;

    // Disco caustics: light scattered off mirror-facet bodies (ball, monster tiles) landing
    // on this pixel. Purely additive, tracks live spotlight color/intensity and body rotation.
    float3 disco = ComputeDiscoCaustics(worldPos, N);

    // Emission is unlit and remains in HDR for bloom.
    float3 emissive = emissiveTexture.Load(pixel).rgb;

    // Combine ambient IBL, direct lighting, disco scatter and emission
    float3 finalColor = ambient + Lo + disco + emissive;
    return float4(finalColor, baseColor.a);
}
