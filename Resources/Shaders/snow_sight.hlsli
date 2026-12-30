// The line of sight through a pixel, as far as it goes through falling snow. For the haze.
#include "fullscreen.hlsli"
#include "snow.hlsli"

cbuffer cbView : register(b1)
{
    float3 forward;    float halfWidth;   // tangents of half the view
    float  halfHeight; float3 viewPadding;
    float4 glass;                         // a plane: nothing is seen before it. 0: there is none
};
Texture2D worldPosTexture : register(t7);

// Of this pixel of the whole picture. From where to where, in m from the eye.
float3 Sight(int2 pixelOfPicture, out float from, out float to)
{
    float2 picture;
    worldPosTexture.GetDimensions(picture.x, picture.y);
    const float2 on = ((pixelOfPicture + 0.5f) / picture * 2.f - 1.f) * float2(halfWidth, -halfHeight);
    const float3 way = normalize(forward + on.x * right + on.y * up);
    const float3 slope = 1.f / (abs(way) < 1e-5f ? 1e-5f : way);
    const float3 one = (middle - 0.5f * size - eye) * slope, other = (middle + 0.5f * size - eye) * slope;
    const float3 enters = min(one, other), leaves = max(one, other);
    from = max(max(enters.x, max(enters.y, enters.z)), 0.f);
    to = min(leaves.x, min(leaves.y, leaves.z));
    const float behind = -(dot(glass.xyz, eye) + glass.w), towards = dot(glass.xyz, way);
    if (behind > 0.f)
        from = max(from, towards > 1e-4f ? behind / towards : 1e6f);
    const float4 seen = worldPosTexture.Load(int3(pixelOfPicture, 0));
    if (seen.w > 0.5f)
        to = min(to, length(seen.xyz - eye));
    to = max(to, from);
    return way;
}
