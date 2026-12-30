// Spotlights: how they are handed over (ZNLighting.cpp), and how much of one is seen from a point. What includes
// this has a texture array of cubes with their depth (ZNSpotShadows) twice, as `spotDepth` and `spotShadows`, and
// the samplers `clamped` and `shadowSampler`.

struct SpotLightData
{
    float3 position;
    float intensity;
    float3 direction;
    float innerCutoff;
    float3 color;
    float outerCutoff;
    float attenuationConstant;
    float attenuationLinear;
    float attenuationQuadratic;
    int    shadow;       // which side of the cubes, below 0: none
    float3 right, up;    // of its shadow
    float  spread;       // tangent of half the angle that is in there
    float  range;        // m, with a shadow only
};

// As they come: float4 only, which every compiler lays out in the same way.
struct SpotLightRows { float4 positionIntensity, directionInner, colorOuter, attenuationShadow, rightSpread, upRange; };

SpotLightData ReadSpotLight(SpotLightRows rows)
{
    SpotLightData light;
    light.position = rows.positionIntensity.xyz;
    light.intensity = rows.positionIntensity.w;
    light.direction = rows.directionInner.xyz;
    light.innerCutoff = rows.directionInner.w;
    light.color = rows.colorOuter.xyz;
    light.outerCutoff = rows.colorOuter.w;
    light.attenuationConstant = rows.attenuationShadow.x;
    light.attenuationLinear = rows.attenuationShadow.y;
    light.attenuationQuadratic = rows.attenuationShadow.z;
    light.shadow = (int)rows.attenuationShadow.w;
    light.right = rows.rightSpread.xyz;
    light.spread = rows.rightSpread.w;
    light.up = rows.upRange.xyz;
    light.range = rows.upRange.w;
    return light;
}

// Where in the cubes a light has what is at `place`, -1..1 to the right and up in its picture. The sides are
// those of CubeSides.h.
float4 InSpotShadow(int side, float2 place)
{
    static const float3 kForward[6] = { float3(1, 0, 0), float3(-1, 0, 0), float3(0, 1, 0), float3(0, -1, 0), float3(0, 0, 1), float3(0, 0, -1) };
    static const float3 kRight[6]   = { float3(0, 0, -1), float3(0, 0, 1), float3(1, 0, 0), float3(1, 0, 0), float3(1, 0, 0), float3(-1, 0, 0) };
    static const float3 kUp[6]      = { float3(0, 1, 0), float3(0, 1, 0), float3(0, 0, -1), float3(0, 0, 1), float3(0, 1, 0), float3(0, 1, 0) };
    place = clamp(place, -0.997f, 0.997f);   // the next side belongs to another light
    const int face = side % 6;
    return float4(kForward[face] + place.x * kRight[face] + place.y * kUp[face], side / 6);
}

static const float kSpotNear = 0.1f;   // ZNSpotShadows::kNear

// Its light ends softly at its range.
float SpotFade(SpotLightData light, float distance)
{
    const float part = distance / light.range;
    const float left = saturate(1.f - part * part * part * part);
    return left * left;
}
