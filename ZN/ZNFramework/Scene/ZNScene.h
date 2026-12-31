#pragma once
#include "ZNFramework/Math/ZNTransform.h"
#include "ZNFramework/Window/ZNInputDef.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h" // for DiscoSource
#include "ZNFramework/Graphics/Mirror.h"
#include "ZNFramework/Graphics/Snowfall.h"
#include "ZNObjectHandle.h"
#include <filesystem>
#include <functional>
#include <vector>
#include <string>
#include <memory>

namespace ZNFramework
{
	class ZNGameObject;
	class ZNCamera;
	class ZNLight;
	class ZNDirectionalLight;
	class ZNSpotLight;
	class ZNPointLight;
	class ZNCubeTexture;
	class ZNMatrix4;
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
		virtual void Leave() {}        // another scene is shown from now on
		void SyncGraphicsContext();    // hands camera and lights to ZNGraphicsContext
		// What is in the way of lamps: once a frame, before those below.
		void FindLampCasters() const;
		// Another number when the shadows may look different: of this lamp, and in this view.
		uint64 GetLampShadowVersion(const ZNPointLight& light) const;
		uint64 GetLampShadowVersion(const ZNMatrix4& viewProjection) const;
		// Those that can be in this view: by mesh, with all places it is at.
		void ForEachLampCaster(const ZNMatrix4& viewProjection, const std::function<void(ZNMesh&, const std::vector<ZNMatrix4>&)>& draw) const;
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
		// objectSlots.
		const std::vector<ZNGameObject*>& GetGameObjects() const;

		// Drawn after the lighting, each with the shader of its material: what is see-through, water, a grid.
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

		// The scene that is shown. Set by ZNApplicationContext::SetScene.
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
		// handed to ZNGraphicsContext with the lights. Empty for
		// scenes that never set it, so nothing leaks between scenes.
		void SetDiscoSources(const std::vector<DiscoSource>& sources) { sceneDiscoSources = sources; }

		// Has everything drawn as this camera sees it as well, into its own picture, every frame while the scene
		// is shown.
		struct OffscreenCamEntry { ZNCamera* cam; ZNRenderTexture* rt; };
		void AddOffscreenCamera(ZNCamera* cam, ZNRenderTexture* rt) { offscreenCamEntries.push_back({ cam, rt }); }

		// Draws the surroundings of `position` once, the first time the scene is shown, and uses them as what is
		// reflected. Without `excludeObjects`, such as the mirror itself.
		struct CubemapCaptureEntry {
			std::vector<ZNCamera*>     cams;           // one per side
			uint32                     resolution;
			std::vector<ZNGameObject*> excludeObjects;
		};
		void AddCubemapCapture(const ZNVector3& position, float nearZ, float farZ, uint32 resolution,
		                       const std::vector<ZNGameObject*>& excludeObjects = {});

		const std::vector<OffscreenCamEntry>&   GetOffscreenCameras() const { return offscreenCamEntries; }
		const std::vector<CubemapCaptureEntry>& GetCubemapCaptures() const { return cubemapCaptureEntries; }

		ZNGameObject* FindGameObjectWithTag(const std::string& tag);
		ZNGameObject* FindGameObjectWithName(const std::string& name);

		// Loads a static equirectangular panorama image, resamples it into a cubemap on the
		// CPU, and sets it as the active environment reflection — overrides (or replaces)
		// whatever AddCubemapCapture set, since only one environment is used at a time.
		void SetEnvCubemapTexture(const std::filesystem::path& panoramaPath, uint32 faceSize = 512);

		ZNCubeTexture* GetEnvironment() const { return environment.get(); }

		// Loads a static equirectangular panorama image as the visible background — drawn
		// wherever the depth buffer has no scene geometry (see deferred_lighting.hlsli).
		// Separate from AddCubemapCapture/SetEnvCubemapTexture above, which only feed
		// reflections/IBL and are never drawn directly.
		void SetSkyboxTexture(const std::filesystem::path& panoramaPath, uint32 faceSize = 512);

		const ZNCubeTexture* GetSkybox() const { return skybox.get(); }

		// Bloom: how bright something has to be for it, in HDR units, so it depends on the lights of the scene,
		// and how much of it is added.
		void  SetBloom(float threshold, float intensity) { bloomThreshold = threshold; bloomIntensity = intensity; }
		float GetBloomThreshold() const { return bloomThreshold; }
		float GetBloomIntensity() const { return bloomIntensity; }

		// Rooms lit from all around: the light falls off towards their corners and below furniture over this many
		// metres, on top of the narrow shade in every corner. Counts from the next time the scene is shown.
		void  SetSoftCorners(float metres) { softCorners = metres; }
		float GetSoftCorners() const { return softCorners; }

		// Falls in the light of the sun and of spotlights, in front of what is solid.
		void SetSnowfall(const Snowfall& snow) { snowfall = snow; }
		const Snowfall& GetSnowfall() const { return snowfall; }
		void SetMirror(const Mirror& glass) { mirror = glass; }
		const Mirror& GetMirror() const { return mirror; }

		// Draw only the outsides of opaque objects. Where two solids touch, their faces are in the same
		// place and flicker when seen from inside one of them; of the two, only one faces the camera.
		// Needs meshes with consistent triangles, which ZNMeshFactory::CreateCube does not make.
		void HideBackFaces(bool hide) { hideBackFaces = hide; }
		bool HidesBackFaces() const { return hideBackFaces; }

	protected:
		// Enumeration caches (ownership per category), rebuilt on demand by the getters from
		// objectSlots, the single source of truth: what is drawn is always derived from what exists.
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

		// Every live object of one category.
		template<typename F>
		void ForEachLiveObject(bool forward, F&& action) const
		{
			for (const auto& slot : objectSlots)
				if (slot.obj && slot.forward == forward)
					action(slot.obj.get());
		}
		void RebuildEnumeration(std::vector<ZNGameObject*>& out, bool forward) const;

		struct LampCaster { ZNMesh* mesh; ZNMatrix4 world; ZNVector3 middle; float radius; uint64 version; };
		mutable std::vector<LampCaster> lampCasters;
		mutable bool lampCastersSorted = false;

		std::vector<DebugCameraEntry> debugCameras;

		std::vector<OffscreenCamEntry> offscreenCamEntries;
		std::vector<CubemapCaptureEntry> cubemapCaptureEntries;

		// Set by AddCubemapCapture or SetEnvCubemapTexture, whichever was called last.
		std::shared_ptr<ZNCubeTexture> environment;

		// Scenes with the same panorama share the texture.
		std::shared_ptr<ZNCubeTexture> skybox;

		// See SetBloom. The same as ZNBloom's and ZNToneMapping's own.
		float bloomThreshold = 1.6f;
		float bloomIntensity = 0.35f;

		bool hideBackFaces = false;
		float softCorners = 0.0f;
		Snowfall snowfall;
		Mirror   mirror;
	};
}
