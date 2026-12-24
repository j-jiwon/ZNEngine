#pragma once
#include "ZNObjectHandle.h"
#include "ZNSim/World.h"
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ZNSim { class Simulation; }

namespace ZNFramework
{
	class ZNScene;
	class ZNMesh;
	class ZNMaterial;

	// Shows a simulated world in a scene: one game object per world object. Copies one way only,
	// world -> scene. Moving a scene object by hand does nothing to the world.
	class ZNWorldView
	{
	public:
		explicit ZNWorldView(ZNScene& scene);
		~ZNWorldView();
		ZNWorldView(const ZNWorldView&) = delete;
		ZNWorldView& operator=(const ZNWorldView&) = delete;

		// Which material an ObjectDesc::look name means. The caller keeps ownership.
		void SetLook(const std::string& look, ZNMaterial* material);

		// Creates the scene objects, replacing the ones from an earlier Build(). Objects without a
		// look are invisible; a look that was never set is reported.
		void Build(const ZNSim::World& world);

		// Every frame: move the scene objects to where the simulation is now.
		void Sync(const ZNSim::Simulation& simulation);

	private:
		ZNMesh* MeshFor(const ZNSim::Object& object, ZNMaterial* material);

		ZNScene& scene;
		std::unordered_map<std::string, ZNMaterial*> looks;
		// Shared per (shape, look), so equal-looking objects are drawn instanced. Most shapes are
		// unit-sized and scaled; stretching would spoil a capsule's ends, so those are made to measure.
		std::map<std::pair<std::string, std::vector<float>>, std::unique_ptr<ZNMesh>> meshes;   // by look and measurements
		std::vector<ZNObjectHandle> handles;   // same order as World::GetObjects()
	};
}
