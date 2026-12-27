#pragma once
#include "D3D12Utils.h"
#include "ZNFramework/Math/ZNVector3.h"
#include <functional>
#include <vector>

namespace ZNFramework
{
    class ZNMatrix4;
    class ZNPointLight;

    // What each lamp (a point light with SetCastShadow) can see: depth in six directions, one cube per
    // lamp. A cube is drawn again only when the lamp moves or what casts shadows changes, so lamps that
    // just hang there cost nothing after the first frame.
    class LampShadows
    {
    public:
        static constexpr uint32 kLamps = 16;    // as many as the lighting pass takes
        static constexpr uint32 kSize = 512;    // of a side, in texels
        static constexpr float  kNear = 0.05f;  // must match deferred_lighting.hlsli

        void Init();

        // `casters` changes whenever a shadow could. `draw` draws what casts shadows with a view-projection matrix.
        void Update(ID3D12GraphicsCommandList* cmd, const std::vector<ZNPointLight*>& lights, uint64 casters,
                    const std::function<void(const ZNMatrix4&)>& draw);

        enum : int { None = -1, NotYet = -2 };   // casts no shadow / is waiting for its first one
        int SlotOf(const ZNPointLight* light) const;

        D3D12_CPU_DESCRIPTOR_HANDLE GetSRV() const { return srvHeap->GetCPUDescriptorHandleForHeapStart(); }

    private:
        struct Slot
        {
            ZNVector3 position;
            float     radius = 0.0f;
            uint64    casters = 0;
            bool      filled = false;
            const ZNPointLight* light = nullptr;   // that uses it now
        };

        void CreateTexture();   // by the first lamp: 100 MB
        void Transition(ID3D12GraphicsCommandList* cmd, D3D12_RESOURCE_STATES to);
        void Fill(ID3D12GraphicsCommandList* cmd, uint32 slot, const std::function<void(const ZNMatrix4&)>& draw);

        Slot                          slots[kLamps];
        ComPtr<ID3D12Resource>        texture;
        D3D12_RESOURCE_STATES         state = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
        ComPtr<ID3D12DescriptorHeap>  dsvHeap;
        ComPtr<ID3D12DescriptorHeap>  srvHeap;
    };
}
