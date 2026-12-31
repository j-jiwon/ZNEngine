#include "WorldFile.h"
#include "ZNFramework/Math/ZNMath.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <functional>
#include <initializer_list>
#include <iterator>
#include <stdexcept>
#include <unordered_map>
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

	float ReadPositive(const json& j, const std::string& where)
	{
		const float value = ReadNumber(j, where);
		if (!(value > 0.0f))
			Fail(where + ": must be positive");
		return value;
	}

	std::string ReadAll(std::ifstream& file)
	{
		file.seekg(0, std::ios::end);
		std::string data(static_cast<size_t>((std::max)(std::streamoff(0), std::streamoff(file.tellg()))), '\0');
		file.seekg(0);
		file.read(data.data(), static_cast<std::streamsize>(data.size()));
		return data;
	}

	using Meshes = std::unordered_map<std::string, std::shared_ptr<const std::vector<ZNVector3>>>;

	// "ZNMESHES", how many, then for each: length of the name, name, corners, triangles, x y z of every
	// corner, three corner numbers of every triangle. Written by Tools/import_duplex.py.
	Meshes ReadMeshes(const std::filesystem::path& path, const std::string& name)
	{
		std::ifstream file(path, std::ios::binary);
		if (!file)
			Fail("meshes: cannot open '" + name + "'");
		const std::string data = ReadAll(file);
		size_t at = 0;
		const auto take = [&](uint64_t size) {
			if (size > data.size() - at)
				Fail("meshes: '" + name + "' is cut off");
			const char* found = data.data() + at;
			at += static_cast<size_t>(size);
			return found;
		};
		const auto number = [&] {
			uint32_t value;
			std::memcpy(&value, take(sizeof(value)), sizeof(value));
			return value;
		};
		if (data.compare(0, 8, "ZNMESHES") != 0)
			Fail("meshes: '" + name + "' is not a mesh file");
		at = 8;

		Meshes meshes;
		for (uint32_t left = number(); left > 0; --left)
		{
			const uint32_t length = number();
			const std::string own(take(length), length);
			const uint32_t cornerCount = number(), triangleCount = number();
			std::vector<ZNVector3> corners(cornerCount <= data.size() ? cornerCount : 0);
			const char* source = take(uint64_t(cornerCount) * 12);
			for (ZNVector3& corner : corners)
			{
				float xyz[3];
				std::memcpy(xyz, source, sizeof(xyz));
				source += sizeof(xyz);
				corner = ZNVector3(xyz[0], xyz[1], xyz[2]);
			}
			const char* indices = take(uint64_t(triangleCount) * 12);
			auto triangles = std::make_shared<std::vector<ZNVector3>>();
			triangles->reserve(size_t(triangleCount) * 3);
			for (size_t i = 0; i < size_t(triangleCount) * 3; ++i)
			{
				uint32_t index;
				std::memcpy(&index, indices + i * 4, sizeof(index));
				if (index >= cornerCount)
					Fail("meshes: '" + own + "' in '" + name + "' has a corner that does not exist");
				triangles->push_back(corners[index]);
			}
			if (!meshes.emplace(own, std::move(triangles)).second)
				Fail("meshes: '" + own + "' is in '" + name + "' twice");
		}
		return meshes;
	}

	Shape ReadShape(const json& j, const std::string& where, const Meshes& meshes = {})
	{
		CheckKeys(j, where, { "sphere", "box", "capsule", "cylinder", "mesh" });
		if (j.size() != 1)
			Fail(where + ": expected exactly one of 'sphere', 'box', 'capsule', 'cylinder' or 'mesh'");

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
		else if (j.contains("capsule"))
		{
			const json& c = j["capsule"];
			CheckKeys(c, where + ".capsule", { "radius", "length" });
			if (!c.contains("radius") || !c.contains("length"))
				Fail(where + ".capsule: expected 'radius' and 'length'");
			shape.type = Shape::Type::Capsule;
			shape.radius = ReadPositive(c["radius"], where + ".capsule.radius");
			shape.halfLength = 0.5f * ReadPositive(c["length"], where + ".capsule.length");
		}
		else if (j.contains("cylinder"))
		{
			const json& c = j["cylinder"];
			CheckKeys(c, where + ".cylinder", { "radius", "height" });
			if (!c.contains("radius") || !c.contains("height"))
				Fail(where + ".cylinder: expected 'radius' and 'height'");
			shape.type = Shape::Type::Cylinder;
			shape.radius = ReadPositive(c["radius"], where + ".cylinder.radius");
			shape.halfLength = 0.5f * ReadPositive(c["height"], where + ".cylinder.height");
		}
		else if (j.contains("mesh"))
		{
			const auto found = j["mesh"].is_string() ? meshes.find(j["mesh"].get<std::string>()) : meshes.end();
			if (found == meshes.end())
				Fail(where + ".mesh: expected a name from the file that 'meshes' gives");
			shape.type = Shape::Type::Mesh;
			shape.triangles = found->second;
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

	Drive ReadDrive(const json& j, const std::string& where)
	{
		CheckKeys(j, where, { "control", "pivot", "axis", "degrees", "slide", "press", "release" });
		if (!j.contains("control") || !j["control"].is_string() || j["control"].get<std::string>().empty())
			Fail(where + ": needs a 'control'");

		Drive d;
		d.control = j["control"].get<std::string>();
		if (j.contains("pivot"))   d.pivot          = ReadVector(j["pivot"], where + ".pivot");
		if (j.contains("axis"))    d.axis           = ReadVector(j["axis"], where + ".axis");
		if (j.contains("degrees")) d.degrees        = ReadNumber(j["degrees"], where + ".degrees");
		if (j.contains("slide"))   d.slide          = ReadVector(j["slide"], where + ".slide");
		if (j.contains("press"))   d.pressSeconds   = ReadPositive(j["press"], where + ".press");
		if (j.contains("release")) d.releaseSeconds = ReadPositive(j["release"], where + ".release");
		if (d.axis.LengthSq() == 0.0f)
			Fail(where + ".axis: must not be zero");
		return d;
	}

	Kick ReadKick(const json& j, const std::string& where)
	{
		CheckKeys(j, where, { "speed", "direction", "minHitSpeed", "rest" });
		if (!j.contains("speed"))
			Fail(where + ": needs a 'speed'");
		Kick k;
		k.speed = ReadPositive(j["speed"], where + ".speed");
		if (j.contains("direction"))
		{
			k.direction = ReadVector(j["direction"], where + ".direction");
			if (k.direction.LengthSq() == 0.0f)
				Fail(where + ".direction: must not be zero");
		}
		if (j.contains("minHitSpeed")) k.minHitSpeed = ReadNumber(j["minHitSpeed"], where + ".minHitSpeed");
		if (j.contains("rest"))        k.restSeconds = ReadNumber(j["rest"], where + ".rest");
		if (!(k.minHitSpeed >= 0.0f))  Fail(where + ".minHitSpeed: must not be negative");
		if (!(k.restSeconds >= 0.0f))  Fail(where + ".rest: must not be negative");
		return k;
	}

	Portal ReadPortal(const json& j, const std::string& where)
	{
		CheckKeys(j, where, { "to", "velocity", "hold" });
		if (!j.contains("to"))
			Fail(where + ": needs a place 'to' go");
		Portal p;
		p.to = ReadVector(j["to"], where + ".to");
		if (j.contains("velocity")) p.velocity    = ReadVector(j["velocity"], where + ".velocity");
		if (j.contains("hold"))     p.holdSeconds = ReadNumber(j["hold"], where + ".hold");
		if (!(p.holdSeconds >= 0.0f)) Fail(where + ".hold: must not be negative");
		return p;
	}

	Walk ReadWalk(const json& j, const std::string& where)
	{
		CheckKeys(j, where, { "speed", "run", "swim", "jump" });
		Walk w;
		if (j.contains("speed")) w.speed     = ReadPositive(j["speed"], where + ".speed");
		if (j.contains("run"))   w.runSpeed  = ReadPositive(j["run"], where + ".run");
		if (j.contains("swim"))  w.swimSpeed = ReadPositive(j["swim"], where + ".swim");
		if (j.contains("jump"))  w.jumpSpeed = ReadPositive(j["jump"], where + ".jump");
		return w;
	}

	void ReadSurface(const json& j, ObjectDesc& d, const std::string& where)
	{
		if (j.contains("kick"))     d.kick     = ReadKick(j["kick"], where + ".kick");
		if (j.contains("bounce"))   d.bounce   = ReadNumber(j["bounce"], where + ".bounce");
		if (j.contains("friction")) d.friction = ReadNumber(j["friction"], where + ".friction");
		if (!(d.bounce >= 0.0f && d.bounce <= 1.0f))   Fail(where + ".bounce: must be between 0 and 1");
		if (!(d.friction >= 0.0f))                     Fail(where + ".friction: must not be negative");
	}

	std::string ReadName(const json& j, const std::string& at)
	{
		if (!j.contains("name") || !j["name"].is_string() || j["name"].get<std::string>().empty())
			Fail(at + ": needs a 'name'");
		return j["name"].get<std::string>();
	}

	// A wall along a line of [x, z] points, standing on y = "base" (0 when left out): one box per
	// stretch, named "name/0", "name/1"... Curves are written as several short stretches.
	void ReadWall(const json& j, size_t index, std::vector<ObjectDesc>& out)
	{
		const std::string at = "walls[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "points", "height", "thickness", "base", "bounce", "friction", "look", "kick" });
		const std::string name = ReadName(j, at);
		const std::string where = "'" + name + "'";
		if (!j.contains("points") || !j["points"].is_array() || j["points"].size() < 2)
			Fail(where + ": needs at least two 'points'");
		if (!j.contains("height") || !j.contains("thickness"))
			Fail(where + ": needs 'height' and 'thickness'");

		ObjectDesc wall;
		wall.shape.type = Shape::Type::Box;
		wall.look = j.value("look", std::string());
		ReadSurface(j, wall, where);
		const float height = ReadPositive(j["height"], where + ".height");
		const float thickness = ReadPositive(j["thickness"], where + ".thickness");

		const float base = j.contains("base") ? ReadNumber(j["base"], where + ".base") : 0.0f;

		std::vector<ZNVector3> points;
		for (const json& p : j["points"])
		{
			if (!p.is_array() || p.size() != 2 || !p[0].is_number() || !p[1].is_number())
				Fail(where + ".points: expected [x, z]");
			points.push_back(ZNVector3(p[0].get<float>(), base + 0.5f * height, p[1].get<float>()));
			if (points.size() > 1 && points.back() == points[points.size() - 2])
				Fail(where + ".points: the same point twice in a row");
		}

		const size_t count = points.size() - 1;
		const auto direction = [&](size_t i) { return (points[i + 1] - points[i]) * (1.0f / (points[i + 1] - points[i]).Length()); };
		// Lengthen both boxes at a corner until their outer edges meet, leaving neither gap nor bump.
		const auto corner = [&](size_t i) {
			const float cosine = ZNVector3::Dot(direction(i), direction(i + 1));
			const float tangent = std::sqrt((std::max)(0.0f, 1.0f - cosine) / (std::max)(1e-6f, 1.0f + cosine));   // of half the turn
			return 0.5f * thickness * (std::min)(1.0f, tangent);
		};
		for (size_t i = 0; i < count; ++i)
		{
			const ZNVector3 along = direction(i);
			const ZNVector3 a = i > 0 ? points[i] - along * corner(i - 1) : points[i];
			const ZNVector3 b = i + 1 < count ? points[i + 1] + along * corner(i) : points[i + 1];
			ObjectDesc box = wall;
			box.name = name + "/" + std::to_string(i);
			box.shape.halfExtents = ZNVector3(0.5f * (b - a).Length(), 0.5f * height, 0.5f * thickness);
			box.pose.position = (a + b) * 0.5f;
			box.pose.rotation = ZNQuaternion::FromAxisAngle(ZNVector3(0.0f, 1.0f, 0.0f), std::atan2(-along.z, along.x));
			out.push_back(box);
		}
	}

	// A strip to roll along, one mesh following [x, y, z] or [x, y, z, width] points in the middle of
	// its surface. "rail" is the height of the edges. Where the space underneath is lower than
	// "closedBelow", it is filled down to y = 0, so that nothing gets wedged there.
	ObjectDesc ReadRamp(const json& j, size_t index)
	{
		const std::string at = "ramps[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "points", "width", "thickness", "rail", "closedBelow", "bounce", "friction", "look" });
		ObjectDesc d;
		d.name = ReadName(j, at);
		const std::string where = "'" + d.name + "'";
		if (!j.contains("points") || !j["points"].is_array() || j["points"].size() < 2)
			Fail(where + ": needs at least two 'points'");
		if (!j.contains("width") || !j.contains("thickness"))
			Fail(where + ": needs 'width' and 'thickness'");
		d.look = j.value("look", std::string());
		ReadSurface(j, d, where);
		const float width = ReadPositive(j["width"], where + ".width");
		const float thickness = ReadPositive(j["thickness"], where + ".thickness");
		const float rail = j.contains("rail") ? ReadPositive(j["rail"], where + ".rail") : 0.0f;
		const float closedBelow = j.contains("closedBelow") ? ReadNumber(j["closedBelow"], where + ".closedBelow") : 0.0f;

		std::vector<ZNVector3> points;
		std::vector<float> widths;
		for (const json& p : j["points"])
		{
			const bool numbers = p.is_array() && std::all_of(p.begin(), p.end(), [](const json& n) { return n.is_number(); });
			if (!numbers || (p.size() != 3 && p.size() != 4))
				Fail(where + ".points: expected [x, y, z] or [x, y, z, width]");
			points.push_back(ZNVector3(p[0].get<float>(), p[1].get<float>(), p[2].get<float>()));
			widths.push_back(p.size() == 4 ? ReadPositive(p[3], where + ".points: width") : width);
		}
		d.pose.position = points[0];

		// Seen from above: which way each stretch goes, and across it.
		const size_t count = points.size() - 1;
		std::vector<ZNVector3> across;
		for (size_t i = 0; i < count; ++i)
		{
			const ZNVector3 along(points[i + 1].x - points[i].x, 0.0f, points[i + 1].z - points[i].z);
			if (!(along.LengthSq() > 0.0f))
				Fail(where + ".points: must not go straight up or stay in place");
			across.push_back(ZNVector3(along.z, 0.0f, -along.x) * (1.0f / along.Length()));
		}

		// The outline across the strip: outside of one rail, over it, along the surface, over the other.
		using Section = std::array<ZNVector3, 8>;
		const auto section = [&](size_t i, float bottom) {
			ZNVector3 side = i == 0 ? across[0] : i == count ? across[count - 1] : across[i - 1] + across[i];
			const float length = side.Length();
			if (!(length > 0.5f))
				Fail(where + ".points: too sharp a turn");
			side = side * (i == 0 || i == count ? 1.0f : 2.0f / (length * length));   // mitred
			const ZNVector3 p = points[i] - points[0];
			const auto corner = [&](float sideways, float y) { return ZNVector3(p.x + side.x * sideways, y - points[0].y, p.z + side.z * sideways); };
			const float inner = 0.5f * widths[i], outer = inner + thickness, y = points[i].y;
			return Section{ corner(outer, bottom), corner(outer, y + rail), corner(inner, y + rail), corner(inner, y),
				corner(-inner, y), corner(-inner, y + rail), corner(-outer, y + rail), corner(-outer, bottom) };
		};
		const auto shared = std::make_shared<std::vector<ZNVector3>>();
		d.shape.triangles = shared;
		std::vector<ZNVector3>& triangles = *shared;
		const auto triangle = [&](const ZNVector3& a, const ZNVector3& b, const ZNVector3& c) {
			if (ZNVector3::Cross(b - a, c - a).LengthSq() > 1e-14f)
				triangles.insert(triangles.end(), { a, b, c });
		};
		const auto quad = [&](const ZNVector3& a, const ZNVector3& b, const ZNVector3& c, const ZNVector3& e) {
			triangle(a, b, c);
			triangle(a, c, e);
		};

		d.shape.type = Shape::Type::Mesh;
		Section last;
		bool lastClosed = false;
		for (size_t i = 0; i < count; ++i)
		{
			const float under[2] = { points[i].y - thickness, points[i + 1].y - thickness };
			const bool closed = (std::min)(under[0], under[1]) < closedBelow;
			const Section from = section(i, closed ? (std::min)(0.0f, under[0]) : under[0]);
			const Section to = section(i + 1, closed ? (std::min)(0.0f, under[1]) : under[1]);
			for (size_t k = 0; k < 8; ++k)
				if (!(ZNVector3::Dot(to[k] - from[k], ZNVector3(-across[i].z, 0.0f, across[i].x)) > 0.0f))
					Fail(where + ".points: turns too sharply for its width near point " + std::to_string(i + 1));
			for (size_t k = 0; k < 8; ++k)
				quad(from[k], from[(k + 1) % 8], to[(k + 1) % 8], to[k]);
			if (i == 0)
				for (const std::array<int, 4>& c : { std::array<int, 4>{ 3, 2, 1, 0 }, { 7, 4, 3, 0 }, { 7, 6, 5, 4 } })
					quad(from[c[0]], from[c[1]], from[c[2]], from[c[3]]);
			else if (lastClosed && !closed)
				quad(last[0], from[0], from[7], last[7]);
			else if (!lastClosed && closed)
				quad(from[7], last[7], last[0], from[0]);
			if (i + 1 == count)
				for (const std::array<int, 4>& c : { std::array<int, 4>{ 0, 1, 2, 3 }, { 0, 3, 4, 7 }, { 4, 5, 6, 7 } })
					quad(to[c[0]], to[c[1]], to[c[2]], to[c[3]]);
			last = to;
			lastClosed = closed;
		}
		return d;
	}

	ObjectDesc ReadObject(const json& j, size_t index, const Meshes& meshes)
	{
		const std::string at = "objects[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "shape", "moves", "drive", "position", "rotation", "velocity",
			"density", "bounce", "friction", "look", "group", "room", "kick", "oneWay", "portal", "solid", "walk" });

		ObjectDesc d;
		d.name = ReadName(j, at);
		const std::string where = "'" + d.name + "'";
		if (!j.contains("shape"))
			Fail(where + ": needs a 'shape'");

		d.shape = ReadShape(j["shape"], where + ".shape", meshes);
		d.moves = j.value("moves", false);
		if (d.shape.type == Shape::Type::Mesh && (d.moves || j.contains("drive")))
			Fail(where + ": a mesh cannot move");
		d.look  = j.value("look", std::string());
		d.group = j.value("group", std::string());
		d.room  = j.value("room", std::string());
		if (j.contains("drive"))
		{
			if (d.moves)
				Fail(where + ": cannot both move freely and have a 'drive'");
			d.drive = ReadDrive(j["drive"], where + ".drive");
		}
		if (j.contains("position")) d.pose.position = ReadVector(j["position"], where + ".position");
		if (j.contains("rotation")) d.pose.rotation = ReadRotation(j["rotation"], where + ".rotation");
		if (j.contains("velocity")) d.velocity      = ReadVector(j["velocity"], where + ".velocity");
		if (j.contains("density"))  d.density       = ReadPositive(j["density"], where + ".density");
		ReadSurface(j, d, where);
		if (j.contains("portal"))   d.portal        = ReadPortal(j["portal"], where + ".portal");
		if (j.contains("oneWay"))
		{
			d.oneWay = ReadVector(j["oneWay"], where + ".oneWay");
			if (d.oneWay->LengthSq() == 0.0f)
				Fail(where + ".oneWay: must not be zero");
		}
		d.solid = j.value("solid", true);
		if (!d.solid && (d.moves || d.drive))
			Fail(where + ".solid: something that moves has to be solid");
		if (j.contains("walk"))
		{
			if (d.moves || d.drive || !d.solid)
				Fail(where + ": what has a 'walk' cannot have 'moves', 'drive' or 'solid'");
			if (d.shape.type != Shape::Type::Cylinder || j.contains("rotation") || !(d.shape.halfLength > d.shape.radius))
				Fail(where + ".walk: needs an upright 'cylinder', higher than it is wide");
			d.walk = ReadWalk(j["walk"], where + ".walk");
		}
		return d;
	}

	Volume ReadVolume(const json& j, size_t index)
	{
		const std::string at = "volumes[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "shape", "position", "rotation", "gravity", "density", "viscosity", "look", "on", "waves" });
		Volume v;
		v.name = ReadName(j, at);
		const std::string where = "'" + v.name + "'";
		if (!j.contains("shape"))
			Fail(where + ": needs a 'shape'");
		v.shape = ReadShape(j["shape"], where + ".shape");
		v.look = j.value("look", std::string());
		if (j.contains("position"))  v.pose.position = ReadVector(j["position"], where + ".position");
		if (j.contains("rotation"))  v.pose.rotation = ReadRotation(j["rotation"], where + ".rotation");
		if (j.contains("gravity"))   v.gravity       = ReadVector(j["gravity"], where + ".gravity");
		if (j.contains("density"))   v.density       = ReadNumber(j["density"], where + ".density");
		if (j.contains("viscosity")) v.viscosity     = ReadNumber(j["viscosity"], where + ".viscosity");
		v.on = j.value("on", true);
		if (j.contains("waves"))
		{
			v.waves = ReadPositive(j["waves"], where + ".waves");
			if (v.shape.type != Shape::Type::Box || j.contains("rotation") || !v.density)
				Fail(where + ".waves: only for a box with a 'density' and no 'rotation'");
			if (v.shape.halfExtents.x * v.shape.halfExtents.z * 4.0f / (*v.waves * *v.waves) > 40000.0f)
				Fail(where + ".waves: too fine for this size");
		}
		if (v.density && !(*v.density >= 0.0f))     Fail(where + ".density: must not be negative");
		if (v.viscosity && !(*v.viscosity >= 0.0f)) Fail(where + ".viscosity: must not be negative");
		return v;
	}

	CircuitPart ReadCircuitPart(const json& j, size_t index)
	{
		const std::string at = "circuit[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "from", "to", "source", "switch", "load", "wire", "breaker" });
		CircuitPart part;
		part.name = ReadName(j, at);
		const std::string where = "'" + part.name + "'";
		const auto point = [&](const char* key) {
			if (!j.contains(key) || !j[key].is_string() || j[key].get<std::string>().empty())
				Fail(where + ": needs the points it is connected to, 'from' and 'to'");
			return j[key].get<std::string>();
		};
		part.from = point("from");
		part.to = point("to");
		if (part.from == part.to)
			Fail(where + ": both ends are at '" + part.from + "'");
		if (j.contains("source") + j.contains("switch") + j.contains("load") + j.contains("wire") + j.contains("breaker") != 1)
			Fail(where + ": expected exactly one of 'source', 'switch', 'load', 'wire' or 'breaker'");

		const auto positive = [&](const char* kind, const char* key) {
			if (!j[kind].contains(key))
				Fail(where + "." + kind + ": needs '" + key + "'");
			return ReadPositive(j[kind][key], where + "." + kind + "." + key);
		};
		if (j.contains("source"))
		{
			CheckKeys(j["source"], where + ".source", { "volts", "ohms" });
			part.type = CircuitPart::Type::Source;
			part.volts = positive("source", "volts");
			part.ohms = positive("source", "ohms");
		}
		else if (j.contains("load"))
		{
			CheckKeys(j["load"], where + ".load", { "volts", "watts" });
			part.type = CircuitPart::Type::Load;
			part.volts = positive("load", "volts");
			part.watts = positive("load", "watts");
		}
		else if (j.contains("wire"))
		{
			CheckKeys(j["wire"], where + ".wire", { "ohms", "amps" });
			part.type = CircuitPart::Type::Wire;
			part.ohms = positive("wire", "ohms");
			if (j["wire"].contains("amps"))
				part.amps = positive("wire", "amps");
		}
		else
		{
			const bool breaker = j.contains("breaker");
			const char* kind = breaker ? "breaker" : "switch";
			const json& s = j[kind];
			if (breaker)
				CheckKeys(s, where + ".breaker", { "control", "amps" });
			else
				CheckKeys(s, where + ".switch", { "control" });
			if (!s.contains("control") || !s["control"].is_string() || s["control"].get<std::string>().empty())
				Fail(where + "." + kind + ": needs a 'control'");
			part.type = breaker ? CircuitPart::Type::Breaker : CircuitPart::Type::Switch;
			part.control = s["control"].get<std::string>();
			if (breaker)
				part.amps = positive("breaker", "amps");
		}
		return part;
	}

	Room ReadRoom(const json& j, size_t index)
	{
		const std::string at = "rooms[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "group", "floor", "outline" });
		Room room;
		room.name = ReadName(j, at);
		if (j.contains("group"))
		{
			if (!j["group"].is_string())
				Fail(at + ".group: expected a name");
			room.group = j["group"].get<std::string>();
		}
		if (j.contains("floor"))
			room.floor = ReadNumber(j["floor"], at + ".floor");
		if (!j.contains("outline") || !j["outline"].is_array() || j["outline"].size() < 3)
			Fail(at + ": needs an 'outline' of three points or more");
		for (const json& point : j["outline"])
		{
			if (!point.is_array() || point.size() != 2 || !point[0].is_number() || !point[1].is_number())
				Fail(at + ".outline: expected [x, z]");
			room.outline.push_back(ZNVector3(point[0].get<float>(), room.floor, point[1].get<float>()));
		}
		return room;
	}

	Elevator ReadElevator(const json& j, size_t index)
	{
		const std::string at = "elevators[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "stops", "speed", "cab", "doors", "buttons", "pump", "supply" });
		Elevator e;
		e.name = ReadName(j, at);
		const std::string where = "'" + e.name + "'";
		const auto list = [&](const char* key) -> const json& {
			if (!j.contains(key) || !j[key].is_array() || j[key].empty())
				Fail(where + ": needs a list of '" + key + "'");
			return j[key];
		};
		const auto text = [&](const json& from, const char* key, const std::string& in) {
			if (!from.contains(key) || !from[key].is_string() || from[key].get<std::string>().empty())
				Fail(in + ": needs the name of an object as '" + key + "'");
			return from[key].get<std::string>();
		};
		for (const json& stop : list("stops"))
			e.stops.push_back(ReadNumber(stop, where + ".stops"));
		if (e.stops.size() < 2 || e.stops[0] != 0.0f || std::adjacent_find(e.stops.begin(), e.stops.end(), std::greater_equal<float>()) != e.stops.end())
			Fail(where + ".stops: expected heights that go up from 0");
		if (j.contains("speed"))
			e.speed = ReadPositive(j["speed"], where + ".speed");
		const auto stopIn = [&](const json& from, const std::string& in) {
			const int stop = from["stop"].is_number_integer() ? from["stop"].get<int>() : 0;
			if (stop < 1 || stop > static_cast<int>(e.stops.size()))
				Fail(in + ".stop: expected a number from 1 to " + std::to_string(e.stops.size()));
			return stop - 1;
		};
		for (const json& part : list("cab"))
		{
			if (!part.is_string())
				Fail(where + ".cab: expected names of objects");
			e.cab.push_back(part.get<std::string>());
		}
		for (const json& part : list("doors"))
		{
			const std::string in = where + ".doors";
			CheckKeys(part, in, { "object", "slide", "stop" });
			Elevator::Door door;
			door.object = text(part, "object", in);
			if (!part.contains("slide"))
				Fail(in + ": needs a 'slide'");
			door.slide = ReadVector(part["slide"], in + ".slide");
			if (part.contains("stop"))
				door.stop = stopIn(part, in);
			e.doors.push_back(door);
		}
		if (j.contains("buttons"))
			for (const json& part : list("buttons"))
			{
				const std::string in = where + ".buttons";
				CheckKeys(part, in, { "object", "stop" });
				if (!part.contains("stop"))
					Fail(in + ": needs a 'stop'");
				e.buttons.push_back({ text(part, "object", in), stopIn(part, in) });
			}
		if (j.contains("pump"))   e.pump = text(j, "pump", where);
		if (j.contains("supply")) e.supply = text(j, "supply", where);
		return e;
	}

	void CheckElevators(const WorldDesc& desc)
	{
		std::unordered_map<std::string, const ObjectDesc*> objects;
		for (const ObjectDesc& d : desc.objects)
			objects[d.name] = &d;
		std::unordered_set<std::string> loads, moved;
		for (const CircuitPart& part : desc.circuit)
			if (part.type == CircuitPart::Type::Load)
				loads.insert(part.name);
		for (const Elevator& e : desc.elevators)
		{
			const std::string where = "'" + e.name + "'";
			const auto known = [&](const std::string& name) {
				const auto found = objects.find(name);
				if (found == objects.end())
					Fail(where + ": there is no object '" + name + "'");
				return found->second;
			};
			const auto moves = [&](const std::string& name) {
				const ObjectDesc* d = known(name);
				if (d->moves || d->drive || d->walk || !moved.insert(name).second)
					Fail(where + ": '" + name + "' is already moved by something else");
			};
			for (const std::string& name : e.cab)
				moves(name);
			for (const Elevator::Door& door : e.doors)
				moves(door.object);
			for (const Elevator::Button& button : e.buttons)
				known(button.object);
			for (const std::string& name : { e.pump, e.supply })
				if (!name.empty() && (!known(name) || !loads.count(name)))
					Fail(where + ": '" + name + "' has to be an object that uses electricity");
		}
	}

	void CheckCircuit(const std::vector<CircuitPart>& circuit)
	{
		std::unordered_set<std::string> names;
		std::unordered_map<std::string, int> ends;
		for (const CircuitPart& part : circuit)
		{
			if (!names.insert(part.name).second)
				Fail("circuit: '" + part.name + "' is used twice");
			++ends[part.from];
			++ends[part.to];
		}
		// Nothing can flow through a loose end, so it is a typing mistake.
		for (const CircuitPart& part : circuit)
			for (const std::string& point : { part.from, part.to })
				if (ends[point] < 2)
					Fail("circuit: '" + part.name + "' is the only one at '" + point + "'");
	}

	PipePart ReadPipePart(const json& j, size_t index)
	{
		using Type = PipePart::Type;
		const std::string at = "plumbing[" + std::to_string(index) + "]";
		CheckKeys(j, at, { "name", "from", "to", "main", "heater", "pipe", "drain", "tap", "cistern", "basin", "sewer", "path", "position", "look", "objects" });
		PipePart part;
		part.name = ReadName(j, at);
		const std::string where = "'" + part.name + "'";
		if (j.contains("main") + j.contains("heater") + j.contains("pipe") + j.contains("drain") + j.contains("tap") + j.contains("cistern") + j.contains("basin") + j.contains("sewer") != 1)
			Fail(where + ": expected exactly one of 'main', 'heater', 'pipe', 'drain', 'tap', 'cistern', 'basin' or 'sewer'");
		part.drain = j.contains("drain");
		part.type = j.contains("main") ? Type::Main : j.contains("tap") ? Type::Tap : j.contains("cistern") ? Type::Cistern
			: j.contains("heater") ? Type::Heater : j.contains("basin") ? Type::Basin : j.contains("sewer") ? Type::Sewer : Type::Pipe;

		// A main only has the point where it comes in, and a sewer the one where it goes out.
		const auto point = [&](const char* key, bool needed) {
			if (j.contains(key) != needed || (needed && (!j[key].is_string() || j[key].get<std::string>().empty())))
				Fail(where + ": " + (needed ? "needs the point it is connected to, '" : "must not have '") + key + "'");
			return needed ? j[key].get<std::string>() : std::string();
		};
		part.from = point("from", part.type != Type::Main);
		part.to = point("to", part.type != Type::Sewer);
		if (part.from == part.to)
			Fail(where + ": both ends are at '" + part.from + "'");

		const auto positive = [&](const char* kind, const char* key) {
			if (!j[kind].contains(key))
				Fail(where + "." + kind + ": needs '" + key + "'");
			return ReadPositive(j[kind][key], where + "." + kind + "." + key);
		};
		const auto control = [&](const char* kind) {
			const json& k = j[kind];
			if (!k.contains("control") || !k["control"].is_string() || k["control"].get<std::string>().empty())
				Fail(where + "." + kind + ": needs a 'control'");
			return k["control"].get<std::string>();
		};
		const bool pipe = part.type == Type::Pipe, outlet = part.type == Type::Tap || part.type == Type::Cistern || part.type == Type::Basin;
		if (j.contains("path") != (pipe || part.type == Type::Heater) || (!pipe && (j.contains("look") || j.contains("objects"))))
			Fail(where + ": a pipe, drain or heater needs a 'path', and only pipes and drains have 'look' and 'objects'");
		if (j.contains("position") != outlet)
			Fail(where + ": a tap, cistern or basin needs a 'position', and only those have one");
		if (outlet)
			part.position = ReadVector(j["position"], where + ".position");
		const auto degrees = [&](const char* kind, float otherwise) {
			if (!j[kind].contains("degrees"))
				return otherwise;
			const float value = ReadPositive(j[kind]["degrees"], where + "." + kind + ".degrees");
			if (value >= 100.0f)
				Fail(where + "." + kind + ".degrees: water boils at 100");
			return value;
		};
		const auto readPath = [&](const char* kind) {
			part.radius = positive(kind, "radius");
			if (j[kind].contains("bends"))
			{
				if (!j[kind]["bends"].is_number_unsigned() || j[kind]["bends"].get<uint64_t>() > 1000)
					Fail(where + "." + kind + ".bends: expected how many there are");
				part.bends = j[kind]["bends"].get<int>();
			}
			if (!j["path"].is_array() || j["path"].size() < 2)
				Fail(where + ".path: expected a list of two or more points");
			for (const json& p : j["path"])
				part.path.push_back(ReadVector(p, where + ".path"));
			for (size_t i = 1; i < part.path.size(); ++i)
				if (!((part.path[i] - part.path[i - 1]).Length() > 1e-5f))
					Fail(where + ".path: the same point twice in a row");
		};

		switch (part.type)
		{
		case Type::Main:
			CheckKeys(j["main"], where + ".main", { "bar", "degrees" });
			part.bar = positive("main", "bar");
			part.degrees = degrees("main", part.degrees);
			break;
		case Type::Heater:
			CheckKeys(j["heater"], where + ".heater", { "control", "watts", "degrees", "liters", "radius", "bends", "runs", "keeps" });
			part.control = control("heater");
			part.watts = positive("heater", "watts");
			part.degrees = degrees("heater", 50.0f);
			part.liters = positive("heater", "liters");
			part.keeps = j["heater"].value("keeps", false);
			readPath("heater");
			if (j["heater"].contains("runs"))
				part.runs = j["heater"]["runs"].get<std::vector<std::string>>();
			break;
		case Type::Sewer:
			CheckKeys(j["sewer"], where + ".sewer", {});
			break;
		case Type::Tap:
			CheckKeys(j["tap"], where + ".tap", { "control", "flow", "spray" });
			part.sprays = j["tap"].contains("spray");
			if (part.sprays)
				part.landing = ReadVector(j["tap"]["spray"], where + ".tap.spray");
			if (part.sprays && !(part.landing.y < part.position.y))
				Fail(where + ".tap.spray: has to land below the shower");
			part.control = control("tap");
			part.flow = positive("tap", "flow");
			break;
		case Type::Cistern:
			CheckKeys(j["cistern"], where + ".cistern", { "control", "fill", "liters" });
			part.control = control("cistern");
			part.flow = positive("cistern", "fill");
			part.liters = positive("cistern", "liters");
			break;
		case Type::Basin:
		{
			CheckKeys(j["basin"], where + ".basin", { "control", "outlet", "overflow", "trap", "rings" });
			if (!j["basin"].contains("rings") || !j["basin"]["rings"].is_array() || j["basin"]["rings"].empty())
				Fail(where + ".basin: needs a list of 'rings'");
			for (const json& r : j["basin"]["rings"])
			{
				CheckKeys(r, where + ".basin.rings", { "height", "radii" });
				if (!r.contains("height") || !r.contains("radii") || !r["radii"].is_array() || r["radii"].empty())
					Fail(where + ".basin.rings: each needs a 'height' and a list of 'radii'");
				PipePart::Ring ring;
				ring.height = ReadPositive(r["height"], where + ".basin.rings.height");
				if (!part.rings.empty() && ring.height <= part.rings.back().height)
					Fail(where + ".basin.rings: have to go from the bottom up");
				for (const json& radius : r["radii"])
					ring.radii.push_back(ReadPositive(radius, where + ".basin.rings.radii"));
				if (ring.radii.size() == 2)
					Fail(where + ".basin.rings.radii: one for a circle, or at least three");
				part.rings.push_back(std::move(ring));
			}
			if (j["basin"].contains("trap") == j["basin"].contains("outlet"))
				Fail(where + ".basin: needs either an 'outlet' or, for a toilet, a 'trap'");
			const float rim = part.rings.back().height;
			if (j["basin"].contains("trap"))
			{
				part.trap = positive("basin", "trap");
				if (j["basin"].contains("overflow") || j["basin"].contains("control"))
					Fail(where + ".basin: with a 'trap' there is no plug and no 'overflow'");
				if (part.trap + 0.03f >= rim)
					Fail(where + ".basin.trap: has to be more than 3 cm below the rim");
				break;
			}
			part.outlet = positive("basin", "outlet");
			part.control = control("basin");
			if (j["basin"].contains("overflow"))
				part.overflow = positive("basin", "overflow");
			if (part.overflow >= rim)
				Fail(where + ".basin.overflow: has to be below the rim");
			break;
		}
		case Type::Pipe:
		{
			const char* kind = part.drain ? "drain" : "pipe";
			CheckKeys(j[kind], where + "." + kind, { "radius", "bends" });
			readPath(kind);
			part.look = j.value("look", std::string());
			if (j.contains("objects"))
				part.objects = j["objects"].get<std::vector<std::string>>();
			break;
		}
		}
		return part;
	}

	// Water has to come from a main and end in a sewer.
	void CheckPlumbing(const std::vector<PipePart>& plumbing)
	{
		using Type = PipePart::Type;
		std::unordered_set<std::string> names, pressed, drained;   // the points that a main and a sewer reach
		std::unordered_set<std::string> basins;
		std::unordered_map<std::string, int> ends;
		std::unordered_map<std::string, ZNVector3> places;
		for (const PipePart& part : plumbing)
		{
			if (!names.insert(part.name).second)
				Fail("plumbing: '" + part.name + "' is used twice");
			for (const std::string& point : { part.from, part.to })
				++ends[point];
			if (part.type == Type::Main && !pressed.insert(part.to).second)
				Fail("plumbing: '" + part.name + "' is not the only main at '" + part.to + "'");
			if (part.type == Type::Sewer)
				drained.insert(part.from);
			if (part.type == Type::Basin && !basins.insert(part.from).second)
				Fail("plumbing: '" + part.name + "' is not the only basin at '" + part.from + "'");
			if (part.type == Type::Pipe || part.type == Type::Heater)
				for (const bool last : { false, true })
				{
					const ZNVector3 place = last ? part.path.back() : part.path.front();
					const auto [known, added] = places.emplace(last ? part.to : part.from, place);
					if (!added && (known->second - place).Length() > 0.05f)
						Fail("plumbing: '" + part.name + "' does not end where the others at '" + known->first + "' do");
				}
		}
		for (bool more = true; more;)
		{
			more = false;
			for (const PipePart& part : plumbing)
				if (part.type == Type::Pipe || part.type == Type::Heater)
				{
					std::unordered_set<std::string>& reached = part.drain ? drained : pressed;
					if (reached.count(part.from) != reached.count(part.to))
					{
						reached.insert(part.from);
						reached.insert(part.to);
						more = true;
					}
				}
		}
		for (const PipePart& part : plumbing)
		{
			if (part.type == Type::Basin && !drained.count(part.to))
				Fail("plumbing: from '" + part.name + "' no water gets away: no sewer behind '" + part.to + "'");
			if (part.drain && (basins.count(part.from) || basins.count(part.to)))
				Fail("plumbing: '" + part.name + "' goes around a basin");
		}
		for (const PipePart& part : plumbing)
		{
			const bool outlet = part.type == Type::Tap || part.type == Type::Cistern;
			const bool pipe = part.type == Type::Heater || (part.type == Type::Pipe && !part.drain);   // with pressure
			if (pipe || part.drain || part.type == Type::Basin || outlet)
				for (const std::string& point : { part.from, part.to })
					if (ends[point] < 2)
						Fail("plumbing: '" + part.name + "' is the only one at '" + point + "'");
			if ((outlet || pipe) && !pressed.count(part.from))
				Fail("plumbing: '" + part.name + "' gets no water: no main leads to '" + part.from + "'");
			if ((outlet || part.drain) && !drained.count(part.to) && !basins.count(part.to))
				Fail("plumbing: from '" + part.name + "' no water gets away: no sewer behind '" + part.to + "'");
			if (pipe && basins.count(part.to))
				Fail("plumbing: '" + part.name + "' needs a tap in front of the basin");
			if (part.type != Type::Sewer && !part.to.empty() && !outlet && pressed.count(part.to) && drained.count(part.to))
				Fail("plumbing: at '" + part.to + "' a pipe meets a drain without a tap between them");
		}
	}
}

bool ZNSim::ParseWorld(const std::string& text, WorldDesc& out, std::string& error, const std::filesystem::path& folder)
{
	try
	{
		const json root = json::parse(text);
		CheckKeys(root, "world", { "gravity", "air", "meshes", "objects", "walls", "ramps", "volumes", "circuit", "plumbing", "elevators", "rooms" });

		WorldDesc desc;
		Meshes meshes;
		if (root.contains("meshes"))
		{
			if (!root["meshes"].is_string())
				Fail("meshes: expected the name of a file");
			const std::string name = root["meshes"].get<std::string>();
			meshes = ReadMeshes(folder / std::filesystem::path(name).filename(), name);   // next to the world file, nowhere else
		}
		if (root.contains("gravity"))
			desc.environment.gravity = ReadVector(root["gravity"], "gravity");
		if (root.contains("air"))
			desc.environment.air = ReadPositive(root["air"], "air");

		if (root.contains("objects"))
		{
			if (!root["objects"].is_array())
				Fail("objects: expected a list");
			for (const json& j : root["objects"])
				desc.objects.push_back(ReadObject(j, desc.objects.size(), meshes));
		}
		if (root.contains("walls"))
		{
			if (!root["walls"].is_array())
				Fail("walls: expected a list");
			size_t index = 0;
			for (const json& j : root["walls"])
				ReadWall(j, index++, desc.objects);
		}
		if (root.contains("ramps"))
		{
			if (!root["ramps"].is_array())
				Fail("ramps: expected a list");
			size_t index = 0;
			for (const json& j : root["ramps"])
				desc.objects.push_back(ReadRamp(j, index++));
		}

		if (root.contains("volumes"))
		{
			if (!root["volumes"].is_array())
				Fail("volumes: expected a list");
			for (const json& j : root["volumes"])
				desc.volumes.push_back(ReadVolume(j, desc.volumes.size()));
		}

		if (root.contains("circuit"))
		{
			if (!root["circuit"].is_array())
				Fail("circuit: expected a list");
			for (const json& j : root["circuit"])
				desc.circuit.push_back(ReadCircuitPart(j, desc.circuit.size()));
			CheckCircuit(desc.circuit);
		}
		if (root.contains("plumbing"))
		{
			if (!root["plumbing"].is_array())
				Fail("plumbing: expected a list");
			for (const json& j : root["plumbing"])
				desc.plumbing.push_back(ReadPipePart(j, desc.plumbing.size()));
			CheckPlumbing(desc.plumbing);
		}

		if (root.contains("elevators"))
		{
			if (!root["elevators"].is_array())
				Fail("elevators: expected a list");
			for (const json& j : root["elevators"])
				desc.elevators.push_back(ReadElevator(j, desc.elevators.size()));
			CheckElevators(desc);
		}

		if (root.contains("rooms"))
		{
			if (!root["rooms"].is_array())
				Fail("rooms: expected a list");
			for (const json& j : root["rooms"])
				desc.rooms.push_back(ReadRoom(j, desc.rooms.size()));
		}

		std::unordered_set<std::string> names;
		for (const ObjectDesc& d : desc.objects)
			if (!names.insert(d.name).second)
				Fail("'" + d.name + "': name is used twice");
		for (const Volume& v : desc.volumes)
			if (!names.insert(v.name).second)
				Fail("'" + v.name + "': name is used twice");
		for (const PipePart& part : desc.plumbing)
			for (const std::string& name : part.runs)
				if (std::none_of(desc.objects.begin(), desc.objects.end(), [&](const ObjectDesc& d) { return d.name == name; })
					|| std::none_of(desc.circuit.begin(), desc.circuit.end(), [&](const CircuitPart& c) { return c.type == CircuitPart::Type::Load && c.name == name; }))
					Fail("'" + part.name + "'.heater.runs: '" + name + "' has to be an object that uses electricity");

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
	const std::string text = ReadAll(file);
	return ParseWorld(text, out, error, path.parent_path());
}
