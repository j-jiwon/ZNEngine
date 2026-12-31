// The map of the snow that lies, seen from above: x to the right, z up. See Graphics/Effects/ZNSnowGround.
#define SNOW_MAP cbuffer cbSnowMap : register(b0) { float3 mapLow; float mapTop; float3 mapSize; float pile;

static const int kMapSize = 2048;       // ZNSnowGround::kSize
static const int kPressedSize = 2048;   // ZNSnowGround::kPressedSize, of the map of footprints

// How deep and how high two places are: does the snow on them hang together? Not over a step of the ground, unless
// it is buried.
bool HangsTogether(float2 a, float2 b)
{
    const float tops = abs(a.y - b.y), grounds = abs((a.y - a.x) - (b.y - b.x));
    return tops < 0.07f && (grounds < 0.07f || tops < 0.02f);
}

#define PLACE_IN_MAP \
    float2 PlaceOf(int2 texel) { return mapLow.xz + float2(texel.x + 0.5f, kMapSize - texel.y - 0.5f) / kMapSize * mapSize.xz; }
