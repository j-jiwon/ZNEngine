// Close to the sea or in it: the sky, the surface and the open water, over the whole picture. The land and the
// bottom of the sea are drawn over it (globe.hlsli).
#include "sea.hlsli"
#include "fullscreen.hlsli"
#include "space.hlsli"

float4 PS_Main(VS_OUT input) : SV_Target
{
    const float3 way = WayOf(input.uv);
    const float glass = AtGlass(way);
    float3 color;
    if (glass < 0.f)
    {
        const Day day = DayAt(above);
        const float there = DistanceToSea(way, min(altitude, -0.1f));
        const bool isSurface = dot(way, above) > 0.f && there < 2000.f;
        color = ThroughSea(isSurface ? SurfaceFromBelow(way, there, day) : 0.f, way, isSurface ? there : 2000.f, day);
    }
    else
    {
        const float there = DistanceToSea(way, max(altitude, 0.3f));
        if (there > 0.f)
        {
            const float3 up = normalize(eye + way * there / (kEarth * 1000.f));
            const Day day = DayAt(up);
            color = kDeepSea * (day.beam * saturate(day.height) + day.sky + day.night);
            color = SeaFromAbove(color, up, way, waveEye + way * there, there * 0.0008f / max(-dot(way, above), 0.02f), day, 1.f, 1.f);
            color = ThroughAir(color, up, way, there / (kEarth * 1000.f));
        }
        else
            color = Sky(way, above * max(length(eye), 1.000001f), sun);
    }
    return float4(EdgeAtGlass(color, glass), 1.f);
}
