// Puts the small cloud among the solid things, before drawing.hlsli: that one then draws it by hand like everything
// else. Only where the style is not the real one.
#include "fullscreen.hlsli"
#include "drawing_cloud_volume.hlsli"

Texture2D depthTexture : register(t6);

struct PS_OUT
{
    float4 picture   : SV_Target0;
    float4 baseColor : SV_Target1;   // these three as in gbuffer_common.hlsli
    float4 normal    : SV_Target2;
    float4 worldPos  : SV_Target3;
};

PS_OUT PS_Main(VS_OUT input)
{
    const float2 side = (input.uv * 2.f - 1.f) * float2(1.f, -1.f) * halfView;
    const float3 way = normalize(cameraForward + side.x * cameraRight + side.y * cameraUp);
    const int    style = StyleOfCloud(way);
    if (style == REAL)
        discard;
    const float farthest = depthRow.y / min(depthTexture.Load(int3(input.pos.xy, 0)).r - depthRow.x, -1e-6f) / dot(way, cameraForward);
    const float now = TimeOf(style);
    const Cloud seen = LookThrough(way, farthest, now, 64.f, 0.5f, true);
    if (seen.distance <= 0.f)
        discard;

    // Seen from its large shape more than from the lumps, or each of them would get a line.
    const float3 at = cameraPosition + way * seen.distance, p = (at - cloud) / cloudSize;
    const float  grow = smoothstep(0.f, 1.f, cloudThere) * 0.75f + 0.25f, e = 0.03f, lumps = 0.5f, here = OutsideOfLumps(p, now, grow, lumps);
    const float3 facing = normalize(float3(OutsideOfLumps(p + float3(e, 0.f, 0.f), now, grow, lumps), OutsideOfLumps(p + float3(0.f, e, 0.f), now, grow, lumps),
                                           OutsideOfLumps(p + float3(0.f, 0.f, e), now, grow, lumps)) - here + float3(0.f, 1e-5f, 0.f));
    PS_OUT output;
    output.picture = float4(seen.color.rgb * lerp(1.f, 0.60f, rain), 1.f);
    output.baseColor = float4(pow(lerp(float3(0.96f, 0.97f, 0.98f), float3(0.36f, 0.365f, 0.38f), rain), 2.2f), 1.f);
    output.normal = float4(facing * 0.5f + 0.5f, 1.f);
    output.worldPos = float4(at, 1.f);
    return output;
}
