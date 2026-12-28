// Someone as they were a moment ago, in one flat color that breaks up into dots (DrawingMarks::Echo).
#include "drawing_common.hlsli"

cbuffer cbEcho : register(b1)
{
    float3 echoAt; float echoAge;
    float2 echoTurn; float echoColor; float echoPadding;   // sine and cosine of the heading
};

struct VS_IN
{
    float3 pos    : POSITION;
    float4 color  : COLOR;
    float2 uv     : TEXCOORD;
    float3 normal : NORMAL;
};

struct VS_OUT
{
    float4 pos   : SV_Position;
    float3 world : TEXCOORD0;
};

VS_OUT VS_Main(VS_IN input)
{
    VS_OUT output;
    const float3 p = input.pos;
    output.world = echoAt + float3(p.x * echoTurn.y + p.z * echoTurn.x, p.y, -p.x * echoTurn.x + p.z * echoTurn.y);
    output.pos = OnScreen(output.world);
    return output;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const Seen  seen = Look(input.pos.xy);
    const float away = length(input.world - cameraPosition);
    if (away > seen.distance || IsPerson(seen) || StyleAt(input.world) != COMIC)
        discard;
    const float part = (0.95f - 0.80f * echoAge) * smoothstep(0.8f, 1.6f, away);
    if (DotsAt(input.pos.xy / (9.f * size.y / 1080.f), part, 0.06f) < 0.5f)
        discard;
    return float4(echoColor < 0.5f ? float3(0.05f, 0.95f, 1.f) : echoColor < 1.5f ? float3(1.f, 0.10f, 0.62f) : float3(1.f, 0.88f, 0.12f), 1.f);
}
