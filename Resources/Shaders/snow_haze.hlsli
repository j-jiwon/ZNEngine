// The light of spotlights in snow that is too fine or too far to see each flake: their cones. Half as large as the
// picture, with few steps that differ per pixel; snow_haze_blur.hlsli evens them out. a: how far it was looked.
#include "snow_sight.hlsli"
#include "noise.hlsli"

float4 PS_Main(VS_OUT input) : SV_Target
{
    float from, to;
    const float3 way = Sight(int2(input.pos.xy) * 2, from, to);
    if (to <= from)
        return float4(0.f, 0.f, 0.f, to);

    static const int kSteps = 16;
    const float noise = PixelNoise(input.pos.xy);
    float3 sum = 0.f;
    [loop] for (int i = 0; i < spots; ++i)
    {
        const SpotLightData light = ReadSpotLight(spotLights[i]);
        if (light.intensity <= 0.f)
            continue;
        // More steps where the light is strong: they are evenly spread over the angle seen from the light.
        const float3 toLight = light.position - eye;
        const float  closest = dot(toLight, way);
        const float  apart = sqrt(max(dot(toLight, toLight) - closest * closest, 0.f) + light.attenuationConstant / max(light.attenuationQuadratic, 1e-3f) + 1e-4f);
        const float  first = atan((from - closest) / apart), last = atan((to - closest) / apart);
        [loop] for (int k = 0; k < kSteps; ++k)
        {
            const float  bend = tan(lerp(first, last, (k + noise) / kSteps));
            const float3 at = eye + way * (closest + apart * bend);
            sum += SpotLightAt(light, at, -way) * (InBox(at) * apart * (1.f + bend * bend) * (last - first) / kSteps);
        }
    }
    return float4(haze * sum / 12.566371f, to);
}
