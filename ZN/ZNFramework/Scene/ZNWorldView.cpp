#include "ZNWorldView.h"
#include "../../ZNFramework.h"
#include "ZNSim/Simulation.h"
#include <algorithm>

using namespace ZNFramework;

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
		switch (shape.type)
		{
		case ZNSim::Shape::Type::Sphere:  mesh.reset(ZNMeshFactory::CreateSphere(1.0f, 32, 32)); break;
		case ZNSim::Shape::Type::Box:     mesh.reset(ZNMeshFactory::CreateCube(1.0f)); break;
		case ZNSim::Shape::Type::Cylinder: mesh.reset(ZNMeshFactory::CreateCylinder(1.0f, 1.0f)); break;
		case ZNSim::Shape::Type::Capsule: mesh.reset(ZNMeshFactory::CreateCapsule(shape.radius, shape.halfLength)); break;
		case ZNSim::Shape::Type::Mesh:    mesh.reset(ZNMeshFactory::CreateFlatShaded(shape.triangles)); break;
		}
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
	if (shape.type == ZNSim::Shape::Type::Sphere)
		shown->GetTransform().scale = ZNVector3(1.0f, 1.0f, 1.0f) * shape.radius;
	else if (shape.type == ZNSim::Shape::Type::Box)
		shown->GetTransform().scale = shape.halfExtents;
	else if (shape.type == ZNSim::Shape::Type::Cylinder)
		shown->GetTransform().scale = ZNVector3(shape.radius, shape.halfLength, shape.radius);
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

	for (const ZNSim::Object& object : world.GetObjects())
	{
		ZNGameObject* shown = Show(object.name, object.look, object.shape, object.pose);
		handles.push_back(shown ? scene.AddGameObject(shown) : ZNObjectHandle{});
	}
	for (const ZNSim::Volume& volume : world.GetVolumes())
		if (ZNGameObject* shown = Show(volume.name, volume.look, volume.shape, volume.pose))
			volumeHandles.push_back(scene.AddForwardGameObject(shown));
}

void ZNWorldView::Sync(const ZNSim::Simulation& simulation)
{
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
