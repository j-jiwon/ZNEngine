#include "ScreenEffect.h"
#include "CommandQueue.h"
#include "GraphicsDevice.h"
#include "Shader.h"
#include "ZNFramework.h"

using namespace ZNFramework;

ScreenEffect::ScreenEffect(const wchar_t* shaderFile, DXGI_FORMAT target, uint32 constantBytes)
    : shader(std::make_unique<Shader>()), constantBytes(constantBytes)
{
    shader->Load(GetResourcePath() / L"Shaders" / shaderFile);
    shader->DisableDepthTest();
    shader->SetRenderTargetFormats(1, &target);

    ID3D12Device* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>()->Device().Get();

    D3D12_DESCRIPTOR_HEAP_DESC heapDesc = {};
    heapDesc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
    heapDesc.NumDescriptors = TOTAL_DESCRIPTOR_TABLE_SIZE;
    heapDesc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
    ThrowIfFailed(device->CreateDescriptorHeap(&heapDesc, IID_PPV_ARGS(&descriptorHeap)));

    if (constantBytes == 0)
        return;
    const D3D12_HEAP_PROPERTIES heapProps = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
    const D3D12_RESOURCE_DESC   desc = CD3DX12_RESOURCE_DESC::Buffer((constantBytes + 255) & ~255);
    ThrowIfFailed(device->CreateCommittedResource(&heapProps, D3D12_HEAP_FLAG_NONE, &desc,
        D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&constantBuffer)));
    ThrowIfFailed(constantBuffer->Map(0, nullptr, &mappedConstants));

    D3D12_CONSTANT_BUFFER_VIEW_DESC view = {};
    view.BufferLocation = constantBuffer->GetGPUVirtualAddress();
    view.SizeInBytes    = static_cast<UINT>(desc.Width);
    device->CreateConstantBufferView(&view, descriptorHeap->GetCPUDescriptorHandleForHeapStart());
}

ScreenEffect::~ScreenEffect() = default;

void ScreenEffect::Draw(ID3D12GraphicsCommandList* cmd, D3D12_CPU_DESCRIPTOR_HANDLE target, uint32 width, uint32 height,
                        std::initializer_list<D3D12_CPU_DESCRIPTOR_HANDLE> textures, const void* constants)
{
    if (mappedConstants && constants)
        memcpy(mappedConstants, constants, constantBytes);

    ID3D12Device* device = ZNGraphicsContext::GetInstance().GetAs<GraphicsDevice>()->Device().Get();
    const uint32 size = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
    CD3DX12_CPU_DESCRIPTOR_HANDLE slot(descriptorHeap->GetCPUDescriptorHandleForHeapStart(), CBV_REGISTER_COUNT, size);
    for (const D3D12_CPU_DESCRIPTOR_HANDLE& texture : textures)
    {
        device->CopyDescriptorsSimple(1, slot, texture, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        slot.Offset(1, size);
    }

    const D3D12_VIEWPORT viewport = { 0.f, 0.f, static_cast<float>(width), static_cast<float>(height), 0.f, 1.f };
    const D3D12_RECT     scissor  = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
    cmd->RSSetViewports(1, &viewport);
    cmd->RSSetScissorRects(1, &scissor);
    cmd->OMSetRenderTargets(1, &target, FALSE, nullptr);

    // Filled, also while the scene is shown as wires.
    CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
    const ViewMode shown = queue->GetViewMode();
    queue->SetViewMode(ViewMode::Lit);
    shader->Bind();
    queue->SetViewMode(shown);

    ID3D12DescriptorHeap* heaps[] = { descriptorHeap.Get() };
    cmd->SetDescriptorHeaps(1, heaps);
    cmd->SetGraphicsRootDescriptorTable(0, descriptorHeap->GetGPUDescriptorHandleForHeapStart());
    cmd->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    cmd->DrawInstanced(3, 1, 0, 0);
}
