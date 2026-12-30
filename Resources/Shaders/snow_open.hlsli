// How high the ground is that carries snow: without what is narrow, like poles, signs and branches, and without
// joints. The highest within reach, then the lowest and then the highest of that. Within a circle, so slanted edges stay straight.
#include "fullscreen.hlsli"
#include "snow_map.hlsli"

SNOW_MAP
    int reach;
    int how;        // 0: from depth, highest. 1: lowest. 2: highest
    int stride;     // looks at every so many places
    int unused;
};
Texture2D source : register(t0);

float HeightAt(int2 texel)
{
    const float value = source.Load(int3(clamp(texel, 0, kMapSize - 1), 0)).r;
    return how == 0 ? mapTop - value * mapSize.y : value;
}

float4 PS_Main(VS_OUT input) : SV_Target
{
    const int2 here = int2(input.pos.xy);
    float found = HeightAt(here);
    [loop] for (int y = -reach; y <= reach; y += stride)
    {
        [loop] for (int x = -reach; x <= reach; x += stride)
        {
            if (x * x + y * y > reach * reach)
                continue;
            const float other = HeightAt(here + int2(x, y));
            found = how == 1 ? min(found, other) : max(found, other);
        }
    }
    return found;
}
