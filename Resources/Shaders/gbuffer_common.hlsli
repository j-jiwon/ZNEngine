// Shared by gbuffer.hlsli and gbuffer_instanced.hlsli, which differ only in where the world matrix
// comes from. They declare gView and gProjection at b0 before including this.
#include "surface_patterns.hlsli"

cbuffer cbMaterial : register(b1)
{
    float4 albedoColor;
    float metallic;
    float roughness;
    float ao;
    float useAlbedoTexture; // 1.0 = sample t0; 0.0 = albedoColor only
    float4 emissiveColor;   // rgb = glTF emissiveFactor, scales tex_emissive; a unused
    float roughnessScale;   // multiplies the final roughness (texture or scalar); 1.0 = unchanged
    float metallicScale;    // multiplies the final metallic  (texture or scalar); 1.0 = unchanged
    float useARMTexture;
    float surface;          // see surface_patterns.hlsli; 0 is plain
};

Texture2D tex_0 : register(t0); // Albedo (BaseColor)
Texture2D tex_1 : register(t1); // Normal map
Texture2D tex_arm : register(t2); // ARM
// t3 is reserved for instance data or the forward shadow map.
Texture2D tex_emissive : register(t4);

SamplerState sam_0 : register(s0);

struct VS_IN
{
    float3 pos : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos : SV_Position;
    float3 worldPos : POSITION;
    float4 color : COLOR;
    float2 uv : TEXCOORD;
    float3 normal : NORMAL;
    // For the pattern: in metres along the object's own axes, which are given in the world.
    float3 ownPos : OWN0;
    float3 ownNormal : OWN1;
    nointerpolation float3 size : OWN2;
    nointerpolation float3 axisX : OWN3;
    nointerpolation float3 axisY : OWN4;
    nointerpolation float3 axisZ : OWN5;
};

struct PS_MRT_OUTPUT
{
    float4 baseColor : SV_Target0;  // Base color (albedo)
    float4 normal : SV_Target1;     // World normal (encoded)
    float4 depth : SV_Target2;      // Depth value for visualization (R32_FLOAT writes to .r channel)
    float4 worldPos : SV_Target3;
    float4 arm : SV_Target4;        // ARM texture: R=AO, G=Roughness, B=Metallic
    float4 emissive : SV_Target5;   // Self-illumination, added unlit in deferred_lighting.hlsli
};

// `world` for row vectors: mul(v, world).
VS_OUT Place(VS_IN input, float4x4 world)
{
    VS_OUT output = (VS_OUT) 0;
    const float4 worldPos = mul(float4(input.pos, 1.f), world);
    output.pos = mul(mul(worldPos, gView), gProjection);
    output.worldPos = worldPos.xyz;
    // Transform normal to world space (assuming uniform scaling, or faces along the axes)
    output.normal = normalize(mul(input.normal, (float3x3)world));
    output.color = input.color;
    output.uv = input.uv;

    output.size = max(float3(length(world[0].xyz), length(world[1].xyz), length(world[2].xyz)), 1e-5f);
    output.axisX = world[0].xyz / output.size.x;
    output.axisY = world[1].xyz / output.size.y;
    output.axisZ = world[2].xyz / output.size.z;
    output.ownPos = input.pos * output.size;
    output.ownNormal = input.normal;
    return output;
}

PS_MRT_OUTPUT PS_Main(VS_OUT input)
{
    PS_MRT_OUTPUT output;

    float3 baseColor = albedoColor.rgb;
    if (useAlbedoTexture > 0.5)
        baseColor *= tex_0.Sample(sam_0, input.uv).rgb;

    // Normal (normalized and encoded to [0,1] range for storage)
    float3 normalSample = tex_1.Sample(sam_0, input.uv).rgb;
    float3 N = normalize(input.normal);
    if (dot(normalSample, normalSample) >= 0.01)
    {
        float3 vN = N;
        float3 up = abs(vN.y) < 0.999 ? float3(0, 1, 0) : float3(1, 0, 0);
        float3 vT = normalize(cross(up, vN));
        float3 vB = cross(vN, vT);

        float3 tsNormal = normalSample * 2.0 - 1.0;
        N = normalize(tsNormal.x * vT + tsNormal.y * vB + tsNormal.z * vN);
    }

    // ARM (AO, Roughness, Metallic)
    float4 armSample = tex_arm.Sample(sam_0, input.uv);
    float3 arm = useARMTexture < 0.5 ? float3(ao, roughness, metallic) : armSample.rgb;

    ApplyPattern((int)(surface + 0.5), input.ownPos, input.ownNormal, input.size, float3x3(input.axisX, input.axisY, input.axisZ), baseColor, arm.g, N);

    output.baseColor = float4(baseColor, albedoColor.a);
    output.normal = float4(N * 0.5 + 0.5, 1.0); // Encode [-1,1] to [0,1]

    // Preserve texture variation while allowing per-material tuning.
    const float kMinRoughness = 0.045;
    output.arm = float4(arm.r,
                        max(saturate(arm.g * roughnessScale), kMinRoughness),
                        saturate(arm.b * metallicScale), 1.0);

    // Depth (R32_FLOAT only uses .r channel). Use the rasterizer's screen-space depth (SV_Position.z,
    // already [0,1] and perspective-correct) rather than interpolating a VS-computed z/w varying --
    // the latter is garbage for primitives spanning a large depth range (e.g. a 120 m lane line from
    // behind the camera to past the far plane), which made such geometry read as background and get
    // overwritten by the skybox resolve.
    output.depth = float4(input.pos.z, 0.0, 0.0, 1.0);
    output.worldPos = float4(input.worldPos, 1.0f);
    output.emissive = float4(tex_emissive.Sample(sam_0, input.uv).rgb * emissiveColor.rgb, 1.0);
    return output;
}
