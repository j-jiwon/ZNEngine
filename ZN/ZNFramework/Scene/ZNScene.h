#pragma once
#include "ZNFramework/Math/ZNTransform.h"
#include "ZNFramework/Window/ZNInputDef.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h" // for DiscoSource
#include "ZNObjectHandle.h"
#include <filesystem>
#include <functional>
#include <vector>
#include <string>
#include <memory>
#include <unordered_map>

namespace ZNFramework
{
	class ZNGameObject;
	class ZNCamera;
	class ZNLight;
	class ZNDirectionalLight;
	class ZNSpotLight;
	class ZNPointLight;
	class ZNCubeTexture;
	class ZNShader;
	class ZNMatrix4;
	class ZNMaterial;
	class ZNMesh;
	class ZNRenderCommands;
	class ZNRenderTexture;

	class ZNScene
	{
	public:
		ZNScene() = default;
		// out-of-line: pool holds unique_ptr<ZNGameObject> (needs complete type in .cpp).
		// frees every scene-owned gameobject.
		virtual ~ZNScene();

		virtual void Initialize() {}
		virtual void Update(float deltaTime);
		virtual void Render();
		virtual void RenderShadow(const ZNMatrix4& lightViewProj, ZNShader* shadowShader, bool ofLamp = false);  // Shadow passes
		void SyncGraphicsContext();    // hands camera and lights to ZNGraphicsContext; Render() does it too
		// What is in the way of lamps: once a frame, before those below.
		void FindLampCasters() const;
		// Another number when the shadows may look different: of this lamp, and in this view.
		uint64 GetLampShadowVersion(const ZNPointLight& light) const;
		uint64 GetLampShadowVersion(const ZNMatrix4& viewProjection) const;
		// Those that can be in this view: by mesh, with all places it is at.
		void ForEachLampCaster(const ZNMatrix4& viewProjection, const std::function<void(ZNMesh&, const std::vector<ZNMatrix4>&)>& draw) const;
		virtual void RenderForward();  // Forward pass for non-deferred objects (e.g., grid)
		// Drawn by the scene itself with the shared commands: behind all objects, over the sky.
		virtual void DrawScenery(ZNRenderCommands& commands, ZNRenderTexture& target) const {}
		virtual void RenderUI() {}     // the scene's own panel, and its part of the shared ones
		virtual void OnKeyboardEvent(const KeyboardEvent& event) {}
		virtual void OnMouseEvent(const MouseEvent& event) {}   // not over panels; the camera gets them too

		// False while the scene moves the camera itself: then W, A, S, D, Q and E are its own.
		virtual bool CameraMovesFreely() const { return true; }

		// Debug camera registration — call from scene's Initialize() to get free indicators
		struct DebugCameraEntry { ZNCamera* cam; std::string name; };
		void RegisterDebugCamera(ZNCamera* cam, const std::string& name);
		const std::vector<DebugCameraEntry>& GetDebugCameras() const { return debugCameras; }

		// R1: creates a mesh-less model root at `modelTransform`, registers it, and returns it.
		// Parent mesh objects under it (root->AddChild(part)) so the model moves as one unit.
		ZNGameObject* AddModelRoot(const std::string& name, const Transform& modelTransform);

		// Add* adopt ownership into the scene's pool (don't delete the object elsewhere) and
		// return a handle. the raw pointer stays valid for the object's lifetime (heap-fixed).
		ZNObjectHandle AddGameObject(ZNGameObject* obj);
		void           RemoveGameObject(ZNGameObject* obj);   // frees the object
		// Ownership enumeration (all live objects of this category), rebuilt on call from
		// objectSlots. NOT the render path — passes iterate the slots directly (see .cpp).
		const std::vector<ZNGameObject*>& GetGameObjects() const;

		// Forward objects (rendered after deferred lighting)
		ZNObjectHandle AddForwardGameObject(ZNGameObject* obj);
		void           RemoveForwardGameObject(ZNGameObject* obj);  // frees the object
		const std::vector<ZNGameObject*>& GetForwardGameObjects() const;

		// Resolve returns null for a stale/null handle instead of a dangling pointer. Destroy
		// frees the object + its child subtree, detaches from parent, drops from render list.
		ZNGameObject* Resolve(ZNObjectHandle h) const;
		bool          IsValid(ZNObjectHandle h) const { return Resolve(h) != nullptr; }
		void          Destroy(ZNObjectHandle h);
		void          Destroy(ZNGameObject* obj);  // no-op if obj isn't pool-owned

		// Camera
		void SetCamera(ZNCamera* cam);
		ZNCamera* GetCamera() const { return camera; }

		// Active scene. All scenes are eagerly initialised, so every scene's offscreen cameras stay
		// registered in the shared CommandQueue and their passes run every frame. Each offscreen
		// render callback early-outs when its scene isn't active, skipping the geometry work for
		// inactive scenes. Set by ApplicationContext::SetScene().
		static void     SetActiveScene(ZNScene* s) { s_activeScene = s; }
		static ZNScene* GetActiveScene()           { return s_activeScene; }
		bool            IsActiveScene() const      { return s_activeScene == this; }

		// Lighting
		void AddSpotLight(ZNSpotLight* light);
		void RemoveSpotLight(ZNSpotLight* light);
		const std::vector<ZNSpotLight*>& GetSpotLights() const { return spotLights; }

		void SetDirectionalLight(ZNDirectionalLight* light);
		ZNDirectionalLight* GetDirectionalLight() const { return directionalLight; }

		void AddPointLight(ZNPointLight* light);
		void RemovePointLight(ZNPointLight* light);
		const std::vector<ZNPointLight*>& GetPointLights() const { return pointLights; }

		// Disco sources — facet-mirror bodies (ball, monster tiles) that scatter the spotlights
		// onto the room. Rebuilt each frame by the owning scene's Update() (rotation changes),
		// pushed to ZNGraphicsContext by Render()/RenderForward() alongside the lights. Empty for
		// scenes that never set it, so nothing leaks between scenes.
		void SetDiscoSources(const std::vector<DiscoSource>& sources) { sceneDiscoSources = sources; }

		// What AddOffscreenCamera and AddCubemapCapture below were given, for ZNSceneDrawer. The other members
		// are for the D3D12 renderer.
		struct OffscreenCamEntry {
			ZNCamera*    cam;
			ZNRenderTexture* rt;
			std::string  resourceName;
			ZNShader*    forwardShader;
			ZNShader*    forwardInstancedShader;   // null -> this pass stays fully per-object
			std::unordered_map<ZNMaterial*, ZNMaterial*> matCache;
		};
		struct CubemapCaptureEntry {
			std::vector<ZNCamera*> cams;           // one per side
			uint32       resolution;
			ZNShader*    forwardShader;
			std::vector<ZNGameObject*> excludeObjects;
			std::unordered_map<ZNMaterial*, ZNMaterial*> matCache;
		};
		const std::vector<OffscreenCamEntry>&   GetOffscreenCameras() const { return offscreenCamEntries; }
		const std::vector<CubemapCaptureEntry>& GetCubemapCaptures() const { return cubemapCaptureEntries; }

		ZNGameObject* FindGameObjectWithTag(const std::string& tag);
		ZNGameObject* FindGameObjectWithName(const std::string& name);

		// Registers an offscreen camera that auto-renders all scene gameObjects using
		// their existing material params (metallic, roughness, albedo) through forwardShader.
		// No manual per-object material matching needed.
		// Pass `forwardInstancedShader` (the forward_pbr_instanced.hlsli variant) to let objects
		// that share a Mesh be drawn into this RT with one instanced call each, the same way
		// Render() batches the main GBuffer pass. Null keeps the pass fully per-object.
		void AddOffscreenCamera(ZNCamera* cam, ZNRenderTexture* rt,
		                        const std::string& resourceName, ZNShader* forwardShader,
		                        ZNShader* forwardInstancedShader = nullptr);

		// Captures a static environment cubemap from `position` (6 faces, 90 deg FOV) on the
		// first frame only, using each gameObject's own material params through forwardShader
		// (same auto-render approach as AddOffscreenCamera). Objects in `excludeObjects` are
		// skipped (e.g. the reflective object itself, to avoid capturing it from inside).
		// Sets this cubemap as the active environment reflection for the deferred lighting pass.
		void AddCubemapCapture(const ZNVector3& position, float nearZ, float farZ,
		                       uint32 resolution, const std::string& resourceName,
		                       ZNShader* forwardShader,
		                       const std::vector<ZNGameObject*>& excludeObjects = {});

		// Loads a static equirectangular panorama image, resamples it into a cubemap on the
		// CPU, and sets it as the active environment reflection — overrides (or replaces)
		// whatever AddCubemapCapture set, since only one environment is used at a time.
		void SetEnvCubemapTexture(const std::filesystem::path& panoramaPath, uint32 faceSize = 512);

		// Re-applies this scene's own env cubemap (or clears it, if this scene never called
		// AddCubemapCapture/SetEnvCubemapTexture) to the single global CommandQueue slot.
		// AddCubemapCapture/SetEnvCubemapTexture only record the source at Initialize() time —
		// they don't push it live, since every scene is eagerly Initialize()'d up front
		// (see App.cpp) and would otherwise clobber each other's slot. Call this whenever
		// the active scene changes (ApplicationContext::SetScene() does this automatically).
		void ApplyEnvCubemap();
		ZNCubeTexture* GetEnvironment() const { return environment.get(); }

		// Loads a static equirectangular panorama image as the visible background — drawn
		// wherever the depth buffer has no scene geometry (see deferred_lighting.hlsli).
		// Separate from AddCubemapCapture/SetEnvCubemapTexture above, which only feed
		// reflections/IBL and are never drawn directly.
		void SetSkyboxTexture(const std::filesystem::path& panoramaPath, uint32 faceSize = 512);

		// Same re-apply-on-scene-switch pattern as ApplyEnvCubemap(), for the skybox slot.
		void ApplySkybox();
		const ZNCubeTexture* GetSkybox() const { return skybox.get(); }

		// Per-scene bloom grade. The bright-pass cutoff is in HDR units, so the value that
		// isolates highlights depends on the scene's own light intensities. Held here and pushed
		// to the single global bloom slot on scene switch, for the same reason as
		// ApplyEnvCubemap(). Editing the active scene applies immediately (Debug panel sliders).
		void  SetBloom(float threshold, float intensity);
		float GetBloomThreshold() const { return bloomThreshold; }
		float GetBloomIntensity() const { return bloomIntensity; }

		// Rooms lit from all around: the light falls off towards their corners and below furniture over this many
		// metres, on top of the narrow shade in every corner. Counts from the next time the scene is shown.
		void  SetSoftCorners(float metres) { softCorners = metres; }
		float GetSoftCorners() const { return softCorners; }

		// Draw only the outsides of opaque objects. Where two solids touch, their faces are in the same
		// place and flicker when seen from inside one of them; of the two, only one faces the camera.
		// Needs meshes with consistent triangles, which ZNMeshFactory::CreateCube does not make.
		void HideBackFaces(bool hide) { hideBackFaces = hide; }
		bool HidesBackFaces() const { return hideBackFaces; }

		// Same re-apply-on-scene-switch pattern as ApplyEnvCubemap(), for the bloom settings.
		void ApplyBloom();

	protected:
		// Enumeration caches (ownership per category), rebuilt on demand by the getters from
		// objectSlots — the single source of truth. The render passes DON'T read these; they
		// iterate objectSlots directly (ForEachLiveObject), so "what's drawn" is always derived
		// from "what exists" and can't desync (no manually-maintained render list -> no ghosts).
		mutable std::vector<ZNGameObject*> gameObjects;
		mutable std::vector<ZNGameObject*> forwardGameObjects;
		std::vector<ZNSpotLight*> spotLights;
		std::vector<ZNPointLight*> pointLights;
		std::vector<DiscoSource> sceneDiscoSources;
		ZNCamera* camera = nullptr;
		ZNDirectionalLight* directionalLight = nullptr;

	private:
		// owns every gameobject. one live slot = one unique_ptr (heap-fixed, so pointers/hierarchy
		// links stay valid across pool growth). generation goes stale on reuse; forward records
		// which render-list view the object is in.
		struct ObjectSlot {
			std::unique_ptr<ZNGameObject> obj;        // null when free
			uint32 generation = 0;                    // bumped on (re)use
			bool   forward    = false;                // forwardGameObjects vs gameObjects
		};
		std::vector<ObjectSlot> objectSlots;
		std::vector<uint32>     freeSlots;            // reusable slot indices

		static ZNScene* s_activeScene;                // see SetActiveScene()

		ZNObjectHandle AdoptObject(ZNGameObject* obj, bool forward);
		void           DestroyObjectInternal(ZNGameObject* obj);

		// Single live-object traversal (one category). Both the render passes and the enumeration
		// caches derive from this, keeping objectSlots the one source of truth. Rebuilt every frame
		// with no dirty-flag caching — cheap at this scale; add caching later only if profiling says.
		template<typename F>
		void ForEachLiveObject(bool forward, F&& action) const
		{
			for (const auto& slot : objectSlots)
				if (slot.obj && slot.forward == forward)
					action(slot.obj.get());
		}
		void RebuildEnumeration(std::vector<ZNGameObject*>& out, bool forward) const;

		// One mesh shared by >= 2 live objects -> one instanced draw. Everything else stays on the
		// per-object path. Shared by all three batched passes (GBuffer, shadow, offscreen cameras)
		// so they can never disagree about what counts as a batch.
		struct MeshBatch { ZNMesh* mesh; std::vector<ZNGameObject*> objects; };
		enum class Casters { All, Sun, Lamps };   // everything, or only what casts a shadow in that light
		static bool Casts(const ZNGameObject& object, Casters casters);
		void BuildMeshBatches(bool forward, Casters casters,
		                      std::vector<MeshBatch>& batches,
		                      std::vector<ZNGameObject*>& singles) const;
		// False when the instanced shader is missing, the master toggle is off, or the view mode
		// can't express a shared draw (wireframe's per-object selection highlight).
		static bool InstancingUsable(const ZNShader* instancedShader);

		struct LampCaster { ZNMesh* mesh; ZNMatrix4 world; ZNVector3 middle; float radius; uint64 version; };
		mutable std::vector<LampCaster> lampCasters;
		mutable bool lampCastersSorted = false;

		std::vector<DebugCameraEntry> debugCameras;

		std::vector<OffscreenCamEntry> offscreenCamEntries;
		std::vector<CubemapCaptureEntry> cubemapCaptureEntries;

		// Set by AddCubemapCapture/SetEnvCubemapTexture (whichever was called last, if both
		// were), applied to CommandQueue only via ApplyEnvCubemap().
		std::shared_ptr<ZNCubeTexture> environment;

		// Set by SetSkyboxTexture(), applied to CommandQueue only via ApplySkybox().
		// Scenes with the same panorama share the texture.
		std::shared_ptr<ZNCubeTexture> skybox;

		// Bloom grade (see SetBloom). Defaults mirror ZNBloom's and ZNToneMapping's own.
		float bloomThreshold = 1.6f;
		float bloomIntensity = 0.35f;

		bool hideBackFaces = false;
		float softCorners = 0.0f;
	};
}
