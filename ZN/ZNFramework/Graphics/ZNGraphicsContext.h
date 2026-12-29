#pragma once
#include <vector>
#include "ZNFramework/Graphics/DrawingMarks.h"
#include "ZNFramework/Graphics/StyleDoors.h"
#include "ZNFramework/Math/ZNVector3.h"

namespace ZNFramework
{
    class ZNGraphicsDevice;
    class ZNCommandQueue;
    class ZNRootSignature;
    class ZNConstantBuffer;
    class ZNDepthStencilBuffer;
    class ZNTableDescriptorHeap;
    class ZNShader;
    class ZNCamera;
    class ZNSpotLight;
    class ZNPointLight;
    class ZNDirectionalLight;

    // A "disco source" is a small facet-covered mirror body (the ball, the monster's mirror
    // tiles) that scatters each spotlight's light onto the room. The deferred lighting pass
    // reads this list and, per pixel, adds a physically-motivated single-bounce caustic term
    // (see deferred_lighting.hlsli ComputeDiscoCaustics) — reflected light lands on floor,
    // walls, geometry alike, and tracks live light color/intensity and the source's rotation.
    struct DiscoSource
    {
        ZNVector3 center;               // world-space center of the reflecting body
        ZNVector3 rotationDeg;          // current X/Y/Z rotation (deg); drives the glint sweep
        float     facetGridN   = 16.f;  // facet grid resolution (cells per lat/long axis)
        float     brightness   = 1.f;   // overall intensity multiplier
    };

    // The water the camera is in. Density: how much a metre of it hides; 0 when it is not in water.
    struct UnderWater
    {
        ZNVector3 color;
        float     density = 0.f;
        float     surface = 0.f;   // height
    };

    class ZNGraphicsContext
    {
    public:
        static ZNGraphicsContext& GetInstance()
        {
            static ZNGraphicsContext instance;
            return instance;
        }

        template <typename T>
        T* GetAs() const
        {
            if constexpr (std::is_base_of_v<ZNGraphicsDevice, T>)
            {
                return dynamic_cast<T*>(device);
            }
            else if constexpr (std::is_base_of_v<ZNCommandQueue, T>)
            {
                return dynamic_cast<T*>(queue);
            }
            else if constexpr (std::is_base_of_v<ZNRootSignature, T>)
            {
                return dynamic_cast<T*>(rootSignature);
            }
            else if constexpr (std::is_base_of_v<ZNConstantBuffer, T>)
            {
                return dynamic_cast<T*>(constantBuffer);
            }
            else if constexpr (std::is_base_of_v<ZNTableDescriptorHeap, T>)
            {
                return dynamic_cast<T*>(descHeap);
            }
            else if constexpr (std::is_base_of_v<ZNDepthStencilBuffer, T>)
            {
                return dynamic_cast<T*>(depthStencilBuffer);
            }
            else
            {
                static_assert(std::is_same_v<T, void>, "Unsupported type for GetAs");
                return nullptr;
            }
        }

        // GraphicsDevice
        void SetDevice(ZNGraphicsDevice* inDevice) { device = inDevice; }
        ZNGraphicsDevice* GetDevice() const { return device; }

        // CommandQueue
        void SetCommandQueue(ZNCommandQueue* inQueue) { queue = inQueue; }
        ZNCommandQueue* GetCommandQueue() const { return queue; }

        // RootSignature
        void SetRootSignature(ZNRootSignature* inSignature) { rootSignature = inSignature; }
        ZNRootSignature* GetRootSignature() const { return rootSignature; }

        // ConstantBuffer
        void SetConstantBuffer(ZNConstantBuffer* inConstantBuffer) { constantBuffer = inConstantBuffer; }
        ZNConstantBuffer* GetConstantBuffer() const { return constantBuffer; }

        // DepthStencilBuffer
        void SetDepthStencilBuffer(ZNDepthStencilBuffer* inDepthStencilBuffer) { depthStencilBuffer = inDepthStencilBuffer; }
        ZNDepthStencilBuffer* GetDepthStencilBuffer() const { return depthStencilBuffer; }

        // TableDescriptorHeap
        void SetTableDescriptorHeap(ZNTableDescriptorHeap* inDescHeap) { descHeap = inDescHeap; }
        ZNTableDescriptorHeap* GetTableDescriptorHeap() const { return descHeap; }

        // Camera
        void SetCamera(ZNCamera* inCamera) { camera = inCamera; }
        ZNCamera* GetCamera() const { return camera; }

        // Spot Lights
        void SetSpotLights(const std::vector<ZNSpotLight*>& lights) { spotLights = lights; }
        const std::vector<ZNSpotLight*>& GetSpotLights() const { return spotLights; }

        // Point Lights
        void SetPointLights(const std::vector<ZNPointLight*>& lights) { pointLights = lights; }
        const std::vector<ZNPointLight*>& GetPointLights() const { return pointLights; }

        // Disco Sources (facet-mirror bodies scattering the spotlights onto the room)
        void SetDiscoSources(const std::vector<DiscoSource>& sources) { discoSources = sources; }
        const std::vector<DiscoSource>& GetDiscoSources() const { return discoSources; }

        // Directional Light
        void SetDirectionalLight(ZNDirectionalLight* inLight) { directionalLight = inLight; }
        ZNDirectionalLight* GetDirectionalLight() const { return directionalLight; }

        // Shaders
        void SetGBufferShader(ZNShader* inShader) { gbufferShader = inShader; }
        ZNShader* GetGBufferShader() const { return gbufferShader; }

        // Instanced GBuffer variant (world matrix comes from a per-instance StructuredBuffer
        // instead of cbTransform) — used by ZNScene::Render() to batch objects that share a Mesh.
        void SetGBufferInstancedShader(ZNShader* inShader) { gbufferInstancedShader = inShader; }
        ZNShader* GetGBufferInstancedShader() const { return gbufferInstancedShader; }

        // The same two without back faces, for scenes that ask for it (see ZNScene::HideBackFaces).
        void SetGBufferFrontShaders(ZNShader* single, ZNShader* instanced) { gbufferFrontShader = single; gbufferFrontInstancedShader = instanced; }
        ZNShader* GetGBufferFrontShader() const { return gbufferFrontShader; }
        ZNShader* GetGBufferFrontInstancedShader() const { return gbufferFrontInstancedShader; }

        // Instanced shadow-depth variant, same idea as the GBuffer one -- used by
        // ZNScene::RenderShadow() to batch shadow casters that share a Mesh.
        void SetShadowInstancedShader(ZNShader* inShader) { shadowInstancedShader = inShader; }
        ZNShader* GetShadowInstancedShader() const { return shadowInstancedShader; }

        // Off: only whole frames reach the monitor, which also limits the frame rate. On: as many frames
        // as possible, for measuring, with a visible break where one replaces another.
        void SetTearingAllowed(bool v) { tearingAllowed = v; }
        bool IsTearingAllowed() const  { return tearingAllowed; }

        // Master switch for every instanced-draw path (GBuffer, shadow, offscreen cameras). Off
        // means each object issues its own draw, i.e. exactly the pre-instancing behaviour -- so
        // before/after draw-call and frame-time numbers can be taken back to back on the same
        // scene, camera and object count instead of across two builds. Exposed in the Debug panel.
        void SetInstancingEnabled(bool v) { instancingEnabled = v; }
        bool IsInstancingEnabled() const  { return instancingEnabled; }

        // Set by the scene every frame. The time, in seconds, moves ripples and the light below them.
        void SetUnderWater(const UnderWater& water) { underWater = water; }
        const UnderWater& GetUnderWater() const { return underWater; }
        // Doors to another style, for ZNDrawing. None unless the scene that is shown sets them.
        void SetStyleDoors(const StyleDoors& doors) { styleDoors = doors; }
        const StyleDoors& GetStyleDoors() const { return styleDoors; }
        // Echoes, speed lines and sounds where the style is Comic. The meshes stay with the scene.
        void SetDrawingMarks(const DrawingMarks& marks) { drawingMarks = marks; }
        const DrawingMarks& GetDrawingMarks() const { return drawingMarks; }

        // How far from corners of rooms and below furniture it still gets darker, m. Set per scene by ZNScene::SetSoftCorners.
        void  SetSoftCorners(float metres) { softCorners = metres; }
        float GetSoftCorners() const { return softCorners; }

        void  SetWaterTime(float seconds) { waterTime = seconds; }
        float GetWaterTime() const { return waterTime; }

        // Whether the G-buffer strip is shown. The app's UI (SceneDebugUI) has the button for it, but
        // the strip is drawn from the engine's ImGui pass.
        void SetGBufferShown(bool v) { gbufferShown = v; }
        bool IsGBufferShown() const { return gbufferShown; }

    private:
        ZNGraphicsDevice* device = nullptr;
        ZNCommandQueue* queue = nullptr;
        ZNRootSignature* rootSignature = nullptr;
        ZNConstantBuffer* constantBuffer = nullptr;
        ZNDepthStencilBuffer* depthStencilBuffer = nullptr;
        ZNTableDescriptorHeap* descHeap = nullptr;
        ZNShader* gbufferShader = nullptr;
        ZNShader* gbufferInstancedShader = nullptr;
        ZNShader* gbufferFrontShader = nullptr;
        ZNShader* gbufferFrontInstancedShader = nullptr;
        ZNShader* shadowInstancedShader = nullptr;
        UnderWater underWater;
        StyleDoors styleDoors;
        DrawingMarks drawingMarks;
        float waterTime = 0.f;
        float softCorners = 0.0f;
        bool instancingEnabled = true;
        bool tearingAllowed = false;
        ZNCamera* camera = nullptr;
        std::vector<ZNSpotLight*> spotLights;
        std::vector<ZNPointLight*> pointLights;
        std::vector<DiscoSource> discoSources;
        ZNDirectionalLight* directionalLight = nullptr;
        bool gbufferShown = false;

        ZNGraphicsContext() = default;
        ~ZNGraphicsContext() = default;
        ZNGraphicsContext(const ZNGraphicsContext&) = delete;
        ZNGraphicsContext& operator=(const ZNGraphicsContext&) = delete;
    };
}
