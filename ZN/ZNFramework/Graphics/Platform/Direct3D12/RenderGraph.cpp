#include "RenderGraph.h"
#include "CubeRenderTexture.h"
#include "RenderTexture.h"
#include "DirectX/d3dx12.h"
#include <algorithm>

namespace ZNFramework {

RGResource* RenderGraph::Import(const std::string& name, ID3D12Resource* res, D3D12_RESOURCE_STATES state) {
    auto& r  = resources[name];
    r.name   = name;
    r.resource = res;
    r.ownState = state;
    r.state = &r.ownState;
    return &r;
}

RGResource* RenderGraph::Import(const std::string& name, RenderTexture& texture) {
    RGResource* r = Import(name, texture.GetResource(), texture.State());
    r->state = &texture.State();
    return r;
}

RGResource* RenderGraph::Import(const std::string& name, CubeRenderTexture& texture) {
    RGResource* r = Import(name, texture.GetResource(), texture.State());
    r->state = &texture.State();
    return r;
}

RGResource* RenderGraph::GetResource(const std::string& name) {
    auto it = resources.find(name);
    return (it != resources.end()) ? &it->second : nullptr;
}

void RenderGraph::Transition(ID3D12GraphicsCommandList* cmd, RGResource* res, D3D12_RESOURCE_STATES newState) {
    if (!res || !res->resource || *res->state == newState) return;
    auto barrier = CD3DX12_RESOURCE_BARRIER::Transition(res->resource, *res->state, newState);
    cmd->ResourceBarrier(1, &barrier);
    *res->state = newState;
}

void RenderGraph::AddPass(std::unique_ptr<RenderPass> pass) {
    passes.push_back(std::move(pass));
}

RenderPass* RenderGraph::GetPass(const std::string& name) {
    for (auto& p : passes)
        if (p->GetName() == name) return p.get();
    return nullptr;
}

void RenderGraph::Execute(ID3D12GraphicsCommandList* cmd, ID3D12QueryHeap* queryHeap, UINT baseQueryIndex) {
    for (size_t i = 0; i < passes.size(); ++i) {
        auto& pass = passes[i];
        if (!pass->IsEnabled()) continue;

        if (queryHeap)
            cmd->EndQuery(queryHeap, D3D12_QUERY_TYPE_TIMESTAMP, baseQueryIndex + static_cast<UINT>(i) * 2);

        pass->Execute(cmd, *this);

        if (queryHeap)
            cmd->EndQuery(queryHeap, D3D12_QUERY_TYPE_TIMESTAMP, baseQueryIndex + static_cast<UINT>(i) * 2 + 1);
    }
}

} // namespace ZNFramework
