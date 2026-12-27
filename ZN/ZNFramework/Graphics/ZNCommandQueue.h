#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNSwapChain.h"
#include "ViewMode.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace ZNFramework
{
	// Per-RenderGraph-pass GPU timing, one entry per registered pass (see RenderGraph).
	struct GpuPassTiming
	{
		std::string name;
		float       ms = 0.0f;
	};

	class ZNWindow;
	class ZNSwapChain;
	class ZNCamera;
	class ZNRenderTexture;
	class ZNCubeTexture;
	class ZNCommandQueue
	{
	public:
		ZNCommandQueue() = default;
		virtual ~ZNCommandQueue() noexcept = default;

		virtual void Init(ZNSwapChain* inSwapChain) = 0;
		virtual void RenderBegin() = 0;
		virtual void RenderEnd() = 0;
		virtual void FlushResourceQueue() = 0;
		virtual void WaitSync() = 0;

		virtual float GetGpuFrameTimeMs() const { return 0.0f; }
		virtual const std::vector<GpuPassTiming>& GetGpuPassTimings() const
		{
			static const std::vector<GpuPassTiming> empty;
			return empty;
		}

		void SetForwardRenderCallback(std::function<void()> callback) { forwardRenderCallback = callback; }
		void SetImGuiRenderCallback(std::function<void()> callback) { imguiRenderCallback = callback; }

		// Draw something else into a texture before the scene, every frame. The name must be the only one of
		// its kind. These two must be called before the first frame.
		virtual void AddOffscreenCamera(ZNCamera* camera, ZNRenderTexture* target, const std::string& name,
		                                std::function<void()> draw) = 0;
		// Draw the six sides of a cube, only in the first frame: draw(side) is called for each, on top of
		// what sky() returns then (null: black).
		virtual std::shared_ptr<ZNCubeTexture> AddCubemapCapture(const std::vector<ZNCamera*>& cameras, uint32 resolution,
		                                                         const std::string& name, std::function<ZNCubeTexture*()> sky,
		                                                         std::function<void(uint32 side)> draw) = 0;

		// What the scene reflects, and the sky behind it. Null for none. Not owned.
		virtual void SetEnvironment(const ZNCubeTexture* cube) = 0;
		virtual void SetSkybox(const ZNCubeTexture* cube) = 0;

		// For ImGui::Image, in this frame. A slot is a place for one picture; 8 to 47 are for the app.
		virtual uint64 GetUIImage(const ZNRenderTexture& texture, int slot) = 0;

		ViewMode GetViewMode() const { return viewMode; }
		void SetViewMode(ViewMode mode) { viewMode = mode; }

		// Bloom tuning. The state lives in the backend's bright-pass chain and tone-map pass,
		// so these forward there; no-ops on backends without one.
		virtual bool  HasBloomControls() const   { return false; }
		virtual float GetBloomThreshold() const  { return 0.0f; }
		virtual void  SetBloomThreshold(float)   {}
		virtual float GetBloomIntensity() const  { return 0.0f; }
		virtual void  SetBloomIntensity(float)   {}

		// Wireframe selection highlight: set once per frame before GBuffer pass.
		// SetWireframeCurrentObject is called per-object in ZNGameObject::Render().
		void SetWireframeSelectedObject(void* obj) { wireframeSelectedObject = obj; }
		void SetWireframeCurrentObject(void* obj)  { wireframeCurrentObject = obj; }
		bool IsCurrentObjectSelected() const {
			return wireframeSelectedObject != nullptr
			    && wireframeCurrentObject == wireframeSelectedObject;
		}

	protected:
		std::function<void()> forwardRenderCallback;
		std::function<void()> imguiRenderCallback;
		ViewMode viewMode = ViewMode::Lit;
		void* wireframeSelectedObject = nullptr;
		void* wireframeCurrentObject  = nullptr;
	};
}
