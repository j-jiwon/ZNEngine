#pragma once
#include "ZNFramework/Graphics/Platform/Direct3D12/RenderGraph.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/GBufferManager.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/DepthStencilBuffer.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/SwapChain.h"
#include "ZNFramework/Graphics/ZNShader.h"
#include <functional>

namespace ZNFramework {

class GBufferPass : public RenderPass {
public:
    GBufferPass(GBufferManager* gbufMgr, ZNShader* gbufShader,
                DepthStencilBuffer* dsBuffer, SwapChain* swapChain,
                ID3D12RootSignature* rootSig, ID3D12DescriptorHeap* tableDescHeap,
                std::function<void()> cb)
        : RenderPass("GBuffer")
        , gbufMgr(gbufMgr), gbufShader(gbufShader)
        , dsBuffer(dsBuffer), swapChain(swapChain)
        , rootSig(rootSig), tableDescHeap(tableDescHeap)
        , renderCb(std::move(cb))
    {}

    void Execute(ID3D12GraphicsCommandList* cmd, RenderGraph& rg) override {
        // Restore main viewport (shadow pass may have changed it)
        float w = (float)swapChain->Width(), h = (float)swapChain->Height();
        D3D12_VIEWPORT vp   = { 0, 0, w, h, 0.f, 1.f };
        D3D12_RECT     rect = { 0, 0, (LONG)w, (LONG)h };
        cmd->RSSetViewports(1, &vp);
        cmd->RSSetScissorRects(1, &rect);

        // Re-bind the shared root signature + descriptor heap. The one-shot IBLBakePass /
        // CubeCapturePass that run just before us leave THEIR own shader-visible heap bound, so
        // without this the per-object CommitTable() here would set a root table with a shared-heap
        // handle while a different heap is current — the GPU then reads garbage descriptors for
        // the whole GBuffer on that frame (same "restore" convention as Forward/Offscreen passes).
        cmd->SetGraphicsRootSignature(rootSig);
        cmd->SetDescriptorHeaps(1, &tableDescHeap);

        if (gbufShader) gbufShader->Bind();

        D3D12_CPU_DESCRIPTOR_HANDLE rtvs[GBufferManager::Count];
        for (int i = 0; i < GBufferManager::Count; ++i) {
            const auto target = static_cast<GBufferManager::Target>(i);
            const RenderTexture& texture = gbufMgr->Get(target);
            rg.Transition(cmd, rg.GetResource(GBufferManager::GetName(target)), D3D12_RESOURCE_STATE_RENDER_TARGET);
            rtvs[i] = texture.GetRTV();
            cmd->ClearRenderTargetView(rtvs[i], texture.GetClearColor(), 0, nullptr);
        }
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = dsBuffer->GetDSVCpuHandle();
        cmd->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, 1.0f, 0, 0, nullptr);
        cmd->OMSetRenderTargets(_countof(rtvs), rtvs, FALSE, &dsv);

        if (renderCb) renderCb();

        // Transition all GBuffer targets → PIXEL_SHADER_RESOURCE for lighting pass
        for (int i = 0; i < GBufferManager::Count; ++i)
            rg.Transition(cmd, rg.GetResource(GBufferManager::GetName(static_cast<GBufferManager::Target>(i))), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

private:
    GBufferManager*       gbufMgr;
    ZNShader*             gbufShader;
    DepthStencilBuffer*   dsBuffer;
    SwapChain*            swapChain;
    ID3D12RootSignature*  rootSig;
    ID3D12DescriptorHeap* tableDescHeap;
    std::function<void()> renderCb;
};

} // namespace ZNFramework
