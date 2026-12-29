#pragma once
#include "ZNObjectHandle.h"
#include "ZNFramework/Simulation/World.h"
#include <deque>
#include <functional>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ZNSim { class Simulation; }

namespace ZNFramework
{
	class ZNScene;
	class ZNGameObject;
	class ZNMesh;
	class ZNMaterial;
	struct Vertex;

	class ZNPointLight;

	// LEDs that go on when something touches the object they belong to (ZNSim::TouchRule), and lamps.
	struct TouchGlow
	{
		ZNVector3 color;            // of the light when on; above 1 blooms
		float     seconds = 0.3f;   // stays on, then goes out quickly
		float     idle = 0.0f;      // part of the light that is always there
		float     reach = 0.0f;     // only LEDs this close to the touch go on, m. 0: all of them
		float     spill = 0.0f;     // how strongly it lights up what is around
		float     swell = 0.0f;     // the object grows sideways by this part, and shrinks back
		float     spillReach = 2.2f;   // how far that gets, m
		bool      byPower = false;     // a lamp: as bright as the electricity it gets (ZNSim::CircuitRule),
		bool      lampShadows = false; // what is around it casts shadows in its light
		bool      shadow = true;              // false: objects with this look cast none, for things too thin to miss it
		                               // whatever touches it

		// With this, more changes the color instead of only the brightness: from the first to the last,
		// in between by `at`. Small amounts are spread out, or a lamp's wire would look like an idle one.
		struct Shade
		{
			float     at;      // part of the electricity it was made for
			ZNVector3 color;
		};
		std::vector<Shade> shades;
		ZNVector3 ShadeAt(float part) const;
	};

	// Shows a simulated world in a scene: one game object per world object and volume. Copies one way only,
	// world -> scene. Moving a scene object by hand does nothing to the world.
	class ZNWorldView
	{
	public:
		explicit ZNWorldView(ZNScene& scene);
		~ZNWorldView();
		ZNWorldView(const ZNWorldView&) = delete;
		ZNWorldView& operator=(const ZNWorldView&) = delete;

		// Which material a look name means. The caller keeps ownership. Volumes are drawn in the forward
		// pass, so theirs needs a blending shader; so do objects with a `seeThrough` look. For what is
		// already shown it counts from the next Build() on.
		void SetLook(const std::string& look, ZNMaterial* material, bool seeThrough = false);

		// Only objects that pass are shown. Set it before Build().
		void SetFilter(std::function<bool(const ZNSim::Object&)> passes) { filter = std::move(passes); }

		// Objects with this look react to touches. With an `led` material, rows of LEDs are set into the
		// top of each and the object keeps its look; without, the object itself is the LED. Set it before Build().
		void SetGlow(const std::string& look, const TouchGlow& glow, ZNMaterial* led = nullptr);

		// Pipes with this look (ZNSim::PipePart) show the water in them: beads that move as fast as it
		// does, larger where there is more of it. Pipes are not transparent, so the beads are thicker than
		// the pipe. Only while an object of the pipe passes the filter. Set it before Build().
		// With several materials they show how warm the water is, evenly from `low` to `high` (Celsius).
		void SetBeads(const std::string& look, const std::vector<ZNMaterial*>& materials, float low = 0.0f, float high = 0.0f) { beadLooks[look] = { materials, low, high }; }

		// Water out of taps and in basins (ZNSim::PipePart), and the drops of showers. Where the drain
		// has the name of an object, only while that passes the filter. Set it before Build().
		void SetFixtureWater(ZNMaterial* water, ZNMaterial* drops) { fixtureWater = water; showerDrops = drops; }

		// Draws the fixed meshes with the same look as one piece. Far fewer draws, but the scene then has one
		// object per look (and per brightness, for glows) instead of one each. Large meshes that are there
		// several times stay as they are: those are drawn instanced already. Set it before Build().
		void SetMerging(bool on) { merging = on; }

		// Like a floor plan: of fixed meshes with these looks only what is below `height` is shown, and where they
		// are cut they get the look `cap`. Needs SetMerging(). Set it before Build(); without a value nothing is cut.
		struct Cut
		{
			float                 height = 0.0f;   // in the world, m
			std::set<std::string> looks;
			std::string           cap;
		};
		void SetCut(std::optional<Cut> value) { cut = std::move(value); }

		// Lays a color on the floor of each room (ZNSim::Room) that gets a look; none for an empty name. Set it before Build().
		void SetRoomLooks(std::function<std::string(const ZNSim::Room&)> lookOf) { roomLook = std::move(lookOf); }

		// The looks, glows and filter of another view, to show a second world the same way.
		void CopyLooks(const ZNWorldView& other);

		// Shows the world this far from where it is. Set it before Build().
		void SetOffset(const ZNVector3& value) { offset = value; }

		// How many lights the LEDs may use. The lighting pass takes 8 for the whole scene. Set it before Build().
		void SetSpillLights(size_t count) { spillLights = count; }

		// Creates the scene objects, replacing the ones from an earlier Build(). Objects without a
		// look are invisible; a look that was never set is reported.
		void Build(const ZNSim::World& world);

		// Removes everything from the scene again.
		void Clear();

		// Every frame: move the scene objects to where the simulation is now.
		void Sync(const ZNSim::Simulation& simulation);

	private:
		ZNGameObject* Show(const std::string& name, const std::string& look, const ZNSim::Shape& shape, const ZNSim::Pose& pose);
		ZNMesh* MeshFor(const ZNSim::Shape& shape, const std::string& look, ZNMaterial* material);

		struct GlowLook
		{
			TouchGlow   glow;
			ZNMaterial* led;
		};
		struct Glowing
		{
			size_t          object;   // index into World::GetObjects()
			const GlowLook* look;
			std::string     name;     // of the look
			ZNVector3       middle;   // of what is seen, in the frame of the object
		};
		struct Led
		{
			size_t         glowing;   // index into glowing
			ZNSim::Shape   shape;
			ZNVector3      offset;    // from the middle of the object, in its frame
			ZNObjectHandle handle;
			int            level;     // of brightness, as shown now
		};
		struct BeadLook
		{
			std::vector<ZNMaterial*> materials;
			float low = 0.0f, high = 0.0f;
		};

		// The beads in one pipe.
		struct Stream
		{
			size_t                      pipe;     // index into World::GetPlumbing()
			std::vector<float>          reached;  // length of the path up to each of its points, m
			float                       from = 0.0f, to = 0.0f;   // beads are shown between these, m
			std::vector<ZNObjectHandle> beads;
			std::vector<ZNMesh*>        shades;   // one per material of the look
			bool                        shown = false;
		};
		// What is seen of the water at a washbasin, bathtub, shower or toilet.
		struct Fixture
		{
			int                         basin = -1;     // indices into World::GetPlumbing()
			std::vector<int>            taps;           // that share a spout
			int                         cistern = -1;
			std::unique_ptr<ZNMesh>     surface, jet;
			ZNObjectHandle              surfaceHandle, jetHandle;
			std::vector<ZNObjectHandle> drops;
			float                       ripples = 0.0f, swirl = 0.0f;   // as shown now, they come and go softly
			double                      time = 0.0;
			float                       depth = -1.0f;
		};
		// The moving top and the sides of a volume with waves.
		struct Water
		{
			size_t                  volume;       // index into World::GetVolumes()
			std::unique_ptr<ZNMesh> mesh;
		};
		// Fixed meshes with the same look, see SetMerging().
		struct Merged
		{
			struct Piece
			{
				std::unique_ptr<ZNMesh> mesh;
				ZNObjectHandle          handle;
			};
			std::string          look;
			const GlowLook*      glow = nullptr;
			std::pair<int, int> area;   // of the building, see kAreaSize
			std::vector<size_t>  objects;   // indices into World::GetObjects()
			std::vector<int>     levels;    // of brightness, as shown now. One per object; 0 without a glow
			std::map<int, Piece> pieces;    // by level
			std::vector<ZNVector3> more;    // triangles that belong to no object: where others are cut, floors of rooms
		};
		Merged& MergedFor(const std::string& look, std::pair<int, int> area);
		bool IsCut(const ZNSim::Object& object, float& lowest, float& highest) const;
		bool CanMerge(const ZNSim::Object& object) const;
		void ShowPiece(Merged& merged, int level, const std::vector<ZNSim::Object>& objects);
		void SyncMerged(const std::vector<ZNSim::Object>& objects);
		void AddLeds(size_t index, const ZNSim::Object& object);
		void ShowLevel(Led& led, int level);
		ZNMaterial* MaterialAt(const GlowLook& look, const std::string& name, int level);
		void SyncLeds(const ZNSim::Simulation& simulation);
		void RemoveLights();
		void AddBeads(const ZNSim::World& world);
		void SyncBeads(const ZNSim::Simulation& simulation);
		void AddFixtures(const ZNSim::World& world);
		void SyncFixtures(const ZNSim::Simulation& simulation);

		ZNScene&  scene;
		ZNVector3 offset;
		size_t    spillLights = 8;
		struct Look
		{
			ZNMaterial* material;
			bool        seeThrough;
		};
		std::unordered_map<std::string, Look> looks;
		std::function<bool(const ZNSim::Object&)> filter;
		std::optional<Cut> cut;
		std::function<std::string(const ZNSim::Room&)> roomLook;
		// Shared per (shape, look), so equal-looking objects are drawn instanced. Most shapes are
		// unit-sized and scaled; stretching would spoil a capsule's ends, so those are made to measure.
		// By look, measurements, triangles and material: a look can get another one.
		using MeshKey = std::tuple<std::string, std::vector<float>, std::shared_ptr<const std::vector<ZNVector3>>, const ZNMaterial*>;
		std::map<MeshKey, std::unique_ptr<ZNMesh>> meshes;
		std::vector<ZNObjectHandle> handles;   // same order as World::GetObjects()
		std::vector<bool> settled;             // same order: already put where it is. Only for what never moves
		std::vector<ZNObjectHandle> volumeHandles;   // same order as World::GetVolumes()
		std::unordered_map<std::string, GlowLook> glows;
		std::vector<Glowing> glowing;
		std::vector<Led>     leds;
		std::deque<Merged>   mergedLooks;
		bool                 merging = false;
		ZNObjectHandle       ledRoot;   // parent of the ones that are set into something
		// One material per brightness, shared by all LEDs of a look, so that they are drawn instanced.
		std::map<std::pair<std::string, int>, std::unique_ptr<ZNMaterial>> ledMaterials;
		std::vector<std::unique_ptr<ZNPointLight>> lights;   // what the LEDs spill
		std::vector<size_t> lightOf;   // for each light the object it stands for, or SIZE_MAX
		std::unordered_map<std::string, BeadLook> beadLooks;
		std::vector<Stream>  streams;
		ZNMaterial*          fixtureWater = nullptr;
		ZNMaterial*          showerDrops = nullptr;
		std::vector<Fixture> fixtures;
		ZNObjectHandle       beadRoot;   // parent of the beads and of the water at fixtures
		std::vector<Water>   waters;
		std::vector<Vertex>  waterVertices;
	};
}
