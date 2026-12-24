#include "WorldFile.h"
#include "ZNFramework/Math/ZNMath.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <unordered_set>

using nlohmann::json;
using namespace ZNSim;

namespace
{
	[[noreturn]] void Fail(const std::string& message) { throw std::runtime_error(message); }

	void CheckKeys(const json& j, const std::string& where, std::initializer_list<const char*> allowed)
	{
		if (!j.is_object())
			Fail(where + ": expected an object");
		for (const auto& item : j.items())
		{
			bool known = false;
			for (const char* key : allowed)
				known = known || item.key() == key;
			if (!known)
				Fail(where + ": unknown key '" + item.key() + "'");
		}
	}

	ZNVector3 ReadVector(const json& j, const std::string& where)
	{
		if (!j.is_array() || j.size() != 3 || !j[0].is_number() || !j[1].is_number() || !j[2].is_number())
			Fail(where + ": expected [x, y, z]");
		return ZNVector3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
	}

	float ReadNumber(const json& j, const std::string& where)
	{
		if (!j.is_number())
			Fail(where + ": expected a number");
		return j.get<float>();
	}

	Shape ReadShape(const json& j, const std::string& where)
	{
		CheckKeys(j, where, { "sphere", "box" });
		if (j.size() != 1)
			Fail(where + ": expected exactly one of 'sphere' or 'box'");

		Shape shape;
		if (j.contains("sphere"))
		{
			if (!j["sphere"].is_number())
				Fail(where + ".sphere: expected a radius");
			shape.type = Shape::Type::Sphere;
			shape.radius = j["sphere"].get<float>();
			if (!(shape.radius > 0.0f))
				Fail(where + ".sphere: radius must be positive");
		}
		else
		{
			// The file gives full sizes, which are easier to read than half extents.
			const ZNVector3 size = ReadVector(j["box"], where + ".box");
			if (!(size.x > 0.0f && size.y > 0.0f && size.z > 0.0f))
				Fail(where + ".box: sizes must be positive");
			shape.type = Shape::Type::Box;
			shape.halfExtents = size * 0.5f;
		}
		return shape;
	}

	ZNQuaternion ReadRotation(const json& j, const std::string& where)
	{
		CheckKeys(j, where, { "axis", "degrees" });
		if (!j.contains("axis") || !j.contains("degrees") || !j["degrees"].is_number())
			Fail(where + ": expected 'axis' and 'degrees'");
		const ZNVector3 axis = ReadVector(j["axis"], where + ".axis");
		if (axis.LengthSq() == 0.0f)
			Fail(where + ".axis: must not be zero");
		return ZNQuaternion::FromAxisAngle(axis, ConvertDegreesToRadians(j["degrees"].get<float>()));
	}

	ObjectDesc ReadObject(const json& j, size_t index)
	{
		const std::string at = "objects[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "shape", "moves", "position", "rotation", "velocity",
			"density", "bounce", "friction", "look" });
		if (!j.contains("name") || !j["name"].is_string() || j["name"].get<std::string>().empty())
			Fail(at + ": needs a 'name'");

		ObjectDesc d;
		d.name = j["name"].get<std::string>();
		const std::string where = "'" + d.name + "'";
		if (!j.contains("shape"))
			Fail(where + ": needs a 'shape'");

		d.shape = ReadShape(j["shape"], where + ".shape");
		d.moves = j.value("moves", false);
		d.look  = j.value("look", std::string());
		if (j.contains("position")) d.pose.position = ReadVector(j["position"], where + ".position");
		if (j.contains("rotation")) d.pose.rotation = ReadRotation(j["rotation"], where + ".rotation");
		if (j.contains("velocity")) d.velocity      = ReadVector(j["velocity"], where + ".velocity");
		if (j.contains("density"))  d.density       = ReadNumber(j["density"], where + ".density");
		if (j.contains("bounce"))   d.bounce        = ReadNumber(j["bounce"], where + ".bounce");
		if (j.contains("friction")) d.friction      = ReadNumber(j["friction"], where + ".friction");
		if (!(d.density > 0.0f))                       Fail(where + ".density: must be positive");
		if (!(d.bounce >= 0.0f && d.bounce <= 1.0f))   Fail(where + ".bounce: must be between 0 and 1");
		if (!(d.friction >= 0.0f))                     Fail(where + ".friction: must not be negative");
		return d;
	}
}

bool ZNSim::ParseWorld(const std::string& text, WorldDesc& out, std::string& error)
{
	try
	{
		const json root = json::parse(text);
		CheckKeys(root, "world", { "gravity", "objects" });

		WorldDesc desc;
		if (root.contains("gravity"))
			desc.environment.gravity = ReadVector(root["gravity"], "gravity");

		if (root.contains("objects"))
		{
			if (!root["objects"].is_array())
				Fail("objects: expected a list");
			std::unordered_set<std::string> names;
			for (const json& j : root["objects"])
			{
				desc.objects.push_back(ReadObject(j, desc.objects.size()));
				if (!names.insert(desc.objects.back().name).second)
					Fail("'" + desc.objects.back().name + "': name is used twice");
			}
		}

		out = std::move(desc);
		error.clear();
		return true;
	}
	catch (const std::exception& e)
	{
		error = e.what();
		return false;
	}
}

bool ZNSim::LoadWorld(const std::filesystem::path& path, WorldDesc& out, std::string& error)
{
	std::ifstream file(path, std::ios::binary);
	if (!file)
	{
		error = "cannot open the world file";
		return false;
	}
	const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
	return ParseWorld(text, out, error);
}
