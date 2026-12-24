#include "ZNWorldView.h"
#include "WaterMesh.h"
#include "../../ZNFramework.h"
#include "ZNSim/Simulation.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	ZNMesh* CreateMeshFor(const ZNSim::Shape& shape)
	{
		switch (shape.type)
		{
		case ZNSim::Shape::Type::Box:      return ZNMeshFactory::CreateCube(1.0f);
		case ZNSim::Shape::Type::Cylinder: return ZNMeshFactory::CreateCylinder(1.0f, 1.0f);
		case ZNSim::Shape::Type::Capsule:  return ZNMeshFactory::CreateCapsule(shape.radius, shape.halfLength);
		case ZNSim::Shape::Type::Mesh:     return ZNMeshFactory::CreateFlatShaded(shape.triangles);
		default:                           return ZNMeshFactory::CreateSphere(1.0f, 32, 32);
		}
	}

	// For the unit-sized meshes above.
	ZNVector3 ScaleFor(const ZNSim::Shape& shape)
	{
		switch (shape.type)
		{
		case ZNSim::Shape::Type::Sphere:   return ZNVector3(1.0f, 1.0f, 1.0f) * shape.radius;
		case ZNSim::Shape::Type::Box:      return shape.halfExtents;
		case ZNSim::Shape::Type::Cylinder: return ZNVector3(shape.radius, shape.halfLength, shape.radius);
		default:                           return ZNVector3(1.0f, 1.0f, 1.0f);
		}
	}
}

ZNWorldView::ZNWorldView(ZNScene& scene)
	: scene(scene)
{
}

ZNWorldView::~ZNWorldView() = default;

void ZNWorldView::SetLook(const std::string& look, ZNMaterial* material)
{
	looks[look] = material;
}

ZNMesh* ZNWorldView::MeshFor(const ZNSim::Shape& shape, const std::string& look, ZNMaterial* material)
{
	std::vector<float> measurements = { static_cast<float>(shape.type) };
	if (shape.type == ZNSim::Shape::Type::Capsule)
		measurements.insert(measurements.end(), { shape.radius, shape.halfLength });
	for (const ZNVector3& corner : shape.triangles)
		measurements.insert(measurements.end(), { corner.x, corner.y, corner.z });
	std::unique_ptr<ZNMesh>& mesh = meshes[{ look, measurements }];
	if (!mesh)
	{
		mesh.reset(CreateMeshFor(shape));
		mesh->SetMaterial(material);
	}
	return mesh.get();
}

// Null when the look is empty or unknown.
ZNGameObject* ZNWorldView::Show(const std::string& name, const std::string& look, const ZNSim::Shape& shape, const ZNSim::Pose& pose)
{
	const auto found = looks.find(look);
	if (found == looks.end())
	{
		if (!look.empty())
			ZNLOG_WARN(LogChannel::Scene, "ZNWorldView: '%s' has unknown look '%s', not drawn", name.c_str(), look.c_str());
		return nullptr;
	}

	ZNGameObject* shown = new ZNGameObject();
	shown->SetName(name);
	shown->SetMesh(MeshFor(shape, look, found->second));
	shown->SetMaterial(found->second);
	shown->GetTransform().scale = ScaleFor(shape);
	shown->GetTransform().position = pose.position;
	shown->GetTransform().rotation = pose.rotation.ToEulerDegrees();
	return shown;
}

void ZNWorldView::Build(const ZNSim::World& world)
{
	// Backwards, because the scene reuses the last freed slot first: this keeps the objects in file order.
	for (size_t i = volumeHandles.size(); i-- > 0;)
		scene.Destroy(volumeHandles[i]);
	for (size_t i = handles.size(); i-- > 0;)
		scene.Destroy(handles[i]);
	volumeHandles.clear();
	handles.clear();
	waters.clear();

	for (const ZNSim::Object& object : world.GetObjects())
	{
		ZNGameObject* shown = Show(object.name, object.look, object.shape, object.pose);
		handles.push_back(shown ? scene.AddGameObject(shown) : ZNObjectHandle{});
	}
	for (const ZNSim::Volume& volume : world.GetVolumes())
	{
		ZNGameObject* shown = Show(volume.name, volume.look, volume.shape, volume.pose);
		const ZNSim::Surface& surface = world.GetSurfaces()[volumeHandles.size()];
		if (shown && !surface.height.empty())
		{
			Water water{ volumeHandles.size(), std::unique_ptr<ZNMesh>(Platform::CreateMesh()) };
			BuildWaterVertices(volume, surface, 1.0f, waterVertices);
			water.mesh->Init(waterVertices, BuildWaterIndices(surface));
			water.mesh->SetMaterial(shown->GetMaterial());
			shown->SetMesh(water.mesh.get());
			shown->GetTransform().scale = ZNVector3(1.0f, 1.0f, 1.0f);
			waters.push_back(std::move(water));
		}
		volumeHandles.push_back(shown ? scene.AddForwardGameObject(shown) : ZNObjectHandle{});
	}
}

void ZNWorldView::Sync(const ZNSim::Simulation& simulation)
{
	const auto& volumes = simulation.GetWorld().GetVolumes();
	for (size_t i = 0; i < (std::min)(volumes.size(), volumeHandles.size()); ++i)
		if (ZNGameObject* shown = scene.Resolve(volumeHandles[i]))
			shown->SetVisible(volumes[i].on);
	for (Water& water : waters)
		if (volumes[water.volume].on)
		{
			BuildWaterVertices(volumes[water.volume], simulation.GetWorld().GetSurfaces()[water.volume], simulation.GetBlend(), waterVertices);
			water.mesh->UpdateVertices(waterVertices);
		}

	const auto& objects = simulation.GetWorld().GetObjects();
	for (size_t i = 0; i < (std::min)(objects.size(), handles.size()); ++i)
	{
		ZNGameObject* shown = scene.Resolve(handles[i]);
		if (!shown)
			continue;
		shown->SetVisible(!objects[i].hidden);
		const ZNSim::Pose pose = simulation.GetBlendedPose(objects[i]);
		shown->GetTransform().position = pose.position;
		shown->GetTransform().rotation = pose.rotation.ToEulerDegrees();
	}
}
