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

ZNMesh* ZNWorldView::MeshFor(const ZNSim::Object& object, ZNMaterial* material)
{
	const ZNSim::Shape& shape = object.shape;
	std::vector<float> measurements = { static_cast<float>(shape.type) };
	if (shape.type == ZNSim::Shape::Type::Capsule)
		measurements.insert(measurements.end(), { shape.radius, shape.halfLength });
	for (const ZNVector3& corner : shape.triangles)
		measurements.insert(measurements.end(), { corner.x, corner.y, corner.z });
	std::unique_ptr<ZNMesh>& mesh = meshes[{ object.look, measurements }];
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

void ZNWorldView::Build(const ZNSim::World& world)
{
	// Backwards, because the scene reuses the last freed slot first: this keeps the objects in file order.
	for (size_t i = handles.size(); i-- > 0;)
		scene.Destroy(handles[i]);
	handles.clear();

	for (const ZNSim::Object& object : world.GetObjects())
	{
		const auto look = looks.find(object.look);
		if (look == looks.end())
		{
			if (!object.look.empty())
				ZNLOG_WARN(LogChannel::Scene, "ZNWorldView: '%s' has unknown look '%s', not drawn",
				           object.name.c_str(), object.look.c_str());
			handles.push_back({});
			continue;
		}

		ZNGameObject* shown = new ZNGameObject();
		shown->SetName(object.name);
		shown->SetMesh(MeshFor(object, look->second));
		shown->SetMaterial(look->second);
		if (object.shape.type == ZNSim::Shape::Type::Sphere)
			shown->GetTransform().scale = ZNVector3(1.0f, 1.0f, 1.0f) * object.shape.radius;
		else if (object.shape.type == ZNSim::Shape::Type::Box)
			shown->GetTransform().scale = object.shape.halfExtents;
		else if (object.shape.type == ZNSim::Shape::Type::Cylinder)
			shown->GetTransform().scale = ZNVector3(object.shape.radius, object.shape.halfLength, object.shape.radius);
		shown->GetTransform().position = object.pose.position;
		shown->GetTransform().rotation = object.pose.rotation.ToEulerDegrees();
		handles.push_back(scene.AddGameObject(shown));
	}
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
