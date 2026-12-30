// Puts the small cloud, the sun and the rainbow among the solid things, before drawing.hlsli: that one then draws it by hand like everything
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

// `color` as it is seen in white light, `light`: how much of that there is.
void Put(inout PS_OUT output, float3 color, float light, float3 normal, float distance, float3 way)
{
    output.picture = float4(saturate(color * light), 1.f);
    output.baseColor = float4(pow(color, 2.2f), 1.f);
    output.normal = float4(normal * 0.5f + 0.5f, 1.f);
    output.worldPos = float4(cameraPosition + way * distance, 1.f);
}

PS_OUT PS_Main(VS_OUT input)
{
    const float2 side = (input.uv * 2.f - 1.f) * float2(1.f, -1.f) * halfView;
    const float3 way = normalize(cameraForward + side.x * cameraRight + side.y * cameraUp);
    const float farthest = depthRow.y / min(depthTexture.Load(int3(input.pos.xy, 0)).r - depthRow.x, -1e-6f) / dot(way, cameraForward);
    PS_OUT output = (PS_OUT)0;
    float  nearest = farthest;

    const float3 onRainbow = OnRainbow(way);
    if (rainbow > 0.f && IsOnRainbow(onRainbow) && onRainbow.z < nearest && StyleAt(cameraPosition + way * onRainbow.z) != REAL)
    {
        // Few enough that the lines between them leave some of each.
        static const float3 BANDS[4] = { float3(0.15f, 0.42f, 0.95f), float3(0.15f, 0.75f, 0.35f), float3(1.00f, 0.88f, 0.15f), float3(0.93f, 0.15f, 0.15f) };
        nearest = onRainbow.z;
        Put(output, BANDS[clamp((int)(onRainbow.y * 4.f), 0, 3)], 1.f, -way, nearest, way);
    }

    const int style = StyleOfCloud(way);
    if (style != REAL && sun > 0.01f)
    {
        // A ball, and rays that go around it.
        const float3 to = cloud - cameraPosition;
        const float  middle = dot(to, way), round_ = SunSize(), beside2 = dot(to, to) - middle * middle;
        const float  ball = middle - sqrt(max(round_ * round_ - beside2, 0.f));
        if (beside2 < round_ * round_ && ball < nearest)
        {
            nearest = ball;
            const float3 normal = normalize(cameraPosition + way * ball - cloud);
            Put(output, float3(1.f, 0.84f, 0.12f), 1.02f + 0.28f * dot(normal, normalize(cameraUp - 0.7f * cameraRight)), normal, nearest, way);
        }
        else if (middle < nearest)
        {
            const float3 from = cameraPosition + way * middle - cloud;
            const float2 at = float2(dot(from, cameraRight), dot(from, cameraUp)) / round_;
            const float  around = (atan2(at.y, at.x) / 6.2831853f + 0.04f * TimeOf(style)) * 11.f, part = (length(at) - 1.28f) / ((int)floor(around + 0.5f) & 1 ? 0.45f : 0.62f);
            if (part > 0.f && part < 1.f && abs(frac(around + 0.5f) - 0.5f) < 0.30f * (1.f - part))
            {
                nearest = middle;
                Put(output, float3(1.f, 0.60f, 0.08f), 1.f, -way, nearest, way);
            }
        }
    }
    if (style == REAL || cloudThere <= 0.f)
    {
        if (nearest >= farthest)
            discard;
        return output;
    }

    const float now = TimeOf(style);
    const Cloud seen = LookThrough(way, nearest, now, 64.f, 0.5f, true);
    if (seen.distance <= 0.f)
    {
        if (nearest >= farthest)
            discard;
        return output;
    }

    // Seen from its large shape more than from the lumps, or each of them would get a line.
    const float3 at = cameraPosition + way * seen.distance, p = (at - cloud) / cloudSize;
    const float  grow = smoothstep(0.f, 1.f, cloudThere) * 0.75f + 0.25f, e = 0.03f, lumps = 0.5f, here = OutsideOfLumps(p, now, grow, lumps);
    const float3 facing = normalize(float3(OutsideOfLumps(p + float3(e, 0.f, 0.f), now, grow, lumps), OutsideOfLumps(p + float3(0.f, e, 0.f), now, grow, lumps),
                                           OutsideOfLumps(p + float3(0.f, 0.f, e), now, grow, lumps)) - here + float3(0.f, 1e-5f, 0.f));
    output.picture = float4(seen.color.rgb * lerp(1.f, lerp(0.60f, 0.42f, storm), rain) * (1.f + 1.4f * flash), 1.f);
    output.baseColor = float4(pow(lerp(float3(0.96f, 0.97f, 0.98f), lerp(float3(0.36f, 0.365f, 0.38f), float3(0.27f, 0.27f, 0.30f), storm), rain), 2.2f), 1.f);
    output.normal = float4(facing * 0.5f + 0.5f, 1.f);
    output.worldPos = float4(at, 1.f);
    return output;
}
