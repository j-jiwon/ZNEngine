// The world matrices of objects that share a mesh and are drawn at once, one per SV_InstanceID.
// As rows and not as a matrix: compilers do not agree on how a matrix lies in a StructuredBuffer.
struct InstanceWorld { float4 x, y, z, w; };
StructuredBuffer<InstanceWorld> gInstanceWorlds : register(t3);

float4x4 GetInstanceWorld(uint instance)   // for row vectors: mul(v, world)
{
    const InstanceWorld world = gInstanceWorlds[instance];
    return float4x4(world.x, world.y, world.z, world.w);
}
