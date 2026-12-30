// Shared by drawing_cloud.hlsli, drawing_cloud_solid.hlsli, drawing_drops.hlsli and drawing_bolt.hlsli: the weather below one small cloud (LittleWeather).
#include "drawing_common.hlsli"

cbuffer cbWeather : register(b1)
{
    float3 cloud;    float cloudSize;      // its middle, half as wide as it is
    float3 cloudWay; float cloudThere;     // m/s; 0 none, 1 all of it
    float3 below;    float seconds;        // the feet of the person; since it began
    float3 toSun;    float spotCount;
    float  rain;     float snow;  float2 depthRow;   // depth = x + y / how far ahead
    float  storm;    float sun;   float rainbow; float flash;   // 0..1; the sun is where the cloud was
    float3 strike;   float strikeNumber;   // where the lightning ends, above the head
    float  onBody;   float3 weatherPadding;   // snow on the person
};

// How the time runs where it is drawn: only several pictures a second.
float TimeOf(int style) { return style == COMIC ? floor(seconds * 12.f) / 12.f : style == SKETCH ? floor(seconds * 8.f) / 8.f : seconds; }
