#include "GBufferManager.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace
{
    struct TargetInfo
    {
        const char* name;
        DXGI_FORMAT format;
        float       clear[4];
    };

    // In the order of GBufferManager::Target.
    const TargetInfo kTargets[GBufferManager::Count] = {
        { "GBuf_BaseColor", DXGI_FORMAT_R8G8B8A8_UNORM,     { 0.f, 0.f, 0.f, 1.f } },
        { "GBuf_Normal",    DXGI_FORMAT_R16G16B16A16_FLOAT, { 0.f, 0.f, 0.f, 0.f } },
        { "GBuf_DepthCopy", DXGI_FORMAT_R32_FLOAT,          { 1.f, 0.f, 0.f, 0.f } },   // far
        { "GBuf_WorldPos",  DXGI_FORMAT_R16G16B16A16_FLOAT, { 0.f, 0.f, 0.f, 0.f } },
        { "GBuf_ARM",       DXGI_FORMAT_R8G8B8A8_UNORM,     { 0.f, 0.f, 0.f, 0.f } },   // AO, roughness, metallic
        { "GBuf_Emissive",  DXGI_FORMAT_R11G11B10_FLOAT,    { 0.f, 0.f, 0.f, 0.f } },   // may be brighter than 1
    };
}

const char* GBufferManager::GetName(Target target) { return kTargets[target].name; }

SurfaceTextures GBufferManager::GetSurface()
{
    return { textures[BaseColor], textures[Normal], textures[DepthCopy], textures[WorldPos], textures[ARM], textures[Emissive] };
}

void GBufferManager::Init(uint32 width, uint32 height)
{
    for (int i = 0; i < Count; ++i)
    {
        const float* clear = kTargets[i].clear;
        textures[i].SetClearColor(clear[0], clear[1], clear[2], clear[3]);
        textures[i].Init(width, height, kTargets[i].format, DXGI_FORMAT_UNKNOWN);
    }
}

void GBufferManager::Resize(uint32 width, uint32 height)
{
    for (RenderTexture& texture : textures)
        texture.Resize(width, height);
}
