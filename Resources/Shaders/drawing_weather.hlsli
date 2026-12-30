// Shared by drawing_cloud.hlsli, drawing_cloud_solid.hlsli and drawing_drops.hlsli: the weather below one small cloud (LittleWeather).
#include "drawing_common.hlsli"

cbuffer cbWeather : register(b1)
{
    float3 cloud;    float cloudSize;      // its middle, half as wide as it is
    float3 cloudWay; float cloudThere;     // m/s; 0 none, 1 all of it
    float3 below;    float seconds;        // the feet of the person; since it began
    float3 toSun;    float spotCount;
    float  rain;     float snow;  float2 depthRow;   // depth = x + y / how far ahead
};

// How the time runs where it is drawn: only several pictures a second.
float TimeOf(int style) { return style == COMIC ? floor(seconds * 12.f) / 12.f : style == SKETCH ? floor(seconds * 8.f) / 8.f : seconds; }
