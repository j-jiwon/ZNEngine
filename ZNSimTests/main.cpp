// Headless checks for ZNSim. Links ZNSim only: if this builds, the world needs no renderer.
//   ZNSimTests.exe [Resources folder]
#include "ZNSim/PhysicsRule.h"
#include "ZNSim/Simulation.h"
#include "ZNSim/WorldFile.h"
#include "ZNFramework/ZNTransform.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>

using namespace ZNSim;

namespace
{
	int checks = 0;
	int failures = 0;

	void Check(bool ok, const char* what, int line)
	{
		++checks;
		if (ok) return;
		++failures;
		std::printf("FAIL main.cpp:%d  %s\n", line, what);
	}
	#define CHECK(condition) Check((condition), #condition, __LINE__)

	bool Near(float a, float b, float tolerance) { return std::fabs(a - b) <= tolerance; }
	bool Near(const ZNVector3& a, const ZNVector3& b, float tolerance) { return (a - b).Length() <= tolerance; }

	// Bit-for-bit, not "close enough".
	bool Same(const Object& a, const Object& b)
	{
		return std::memcmp(&a.pose, &b.pose, sizeof(Pose)) == 0
			&& std::memcmp(&a.previousPose, &b.previousPose, sizeof(Pose)) == 0
			&& std::memcmp(&a.velocity, &b.velocity, sizeof(ZNVector3)) == 0
			&& std::memcmp(&a.spin, &b.spin, sizeof(ZNVector3)) == 0;
	}

	WorldDesc BallAt(float height)
	{
		WorldDesc desc;
		ObjectDesc ball;
		ball.name = "ball";
		ball.moves = true;
		ball.pose.position = ZNVector3(0.0f, height, 0.0f);
		ball.velocity = ZNVector3(1.0f, 0.0f, 0.0f);
		ObjectDesc fixed;
		fixed.name = "fixed";
		fixed.pose.position = ZNVector3(50.0f, 0.0f, 0.0f);   // out of the way
		desc.objects = { ball, fixed };
		return desc;
	}

	void AddPhysics(Simulation& sim) { sim.AddRule(std::make_unique<PhysicsRule>()); }

	ObjectDesc Box(const char* name, ZNVector3 position, ZNVector3 size)
	{
		ObjectDesc box;
		box.name = name;
		box.shape.type = Shape::Type::Box;
		box.shape.halfExtents = size * 0.5f;
		box.pose.position = position;
		return box;
	}

	ObjectDesc Ball(ZNVector3 position, float radius)
	{
		ObjectDesc ball;
		ball.name = "ball";
		ball.moves = true;
		ball.shape.radius = radius;
		ball.pose.position = position;
		return ball;
	}

	void TestFreeFall()
	{
		Simulation sim(BallAt(10.0f));
		AddPhysics(sim);
		sim.Step(240);

		const Object* ball = sim.GetWorld().Find("ball");
		CHECK(sim.GetTime() == 1.0);
		CHECK(Near(ball->pose.position, ZNVector3(1.0f, 10.0f - 0.5f * 9.81f, 0.0f), 0.03f));
		CHECK(Near(ball->velocity.y, -9.81f, 0.001f));
		CHECK(sim.GetWorld().Find("fixed")->pose.position == ZNVector3(50.0f, 0.0f, 0.0f));
		CHECK(sim.GetWorld().Find("nobody") == nullptr);
	}

	// The frame rate must not change the outcome: same number of steps, identical state.
	void TestFrameRateIndependent()
	{
		const double frames[][3] = { { 1.0 / 60, 1.0 / 60, 1.0 / 60 }, { 1.0 / 1000, 1.0 / 37, 0.09 }, { 0.0, 0.0001, 0.05 } };
		for (const auto& frame : frames)
		{
			Simulation windowed(BallAt(10.0f));
			AddPhysics(windowed);
			for (int i = 0; i < 300; ++i)
				windowed.Advance(frame[i % 3]);

			Simulation headless(BallAt(10.0f));
			AddPhysics(headless);
			headless.Step(static_cast<int>(windowed.GetStepCount()));

			CHECK(windowed.GetStepCount() > 100);
			CHECK(Same(*windowed.GetWorld().Find("ball"), *headless.GetWorld().Find("ball")));
		}
	}

	void TestClock()
	{
		Simulation sim(BallAt(10.0f));
		AddPhysics(sim);

		sim.Pause();
		sim.Advance(0.05);
		CHECK(sim.GetStepCount() == 0);

		// By hand, while paused: exactly one step, and that step is what gets drawn.
		sim.Step();
		const Object* ball = sim.GetWorld().Find("ball");
		CHECK(sim.GetStepCount() == 1);
		CHECK(sim.GetBlendedPose(*ball).position == ball->pose.position);

		// Resuming does not jump backwards.
		const float shown = sim.GetBlendedPose(*ball).position.y;
		sim.Play();
		sim.Advance(0.0001);
		CHECK(sim.GetBlendedPose(*ball).position.y <= shown);

		sim.Reset();
		sim.SetSpeed(0.25);
		for (int i = 0; i < 100; ++i) sim.Advance(0.0401);
		CHECK(sim.GetStepCount() == 240);      // 4.01 s of real time at quarter speed

		sim.Reset();
		sim.SetSpeed(1.0);
		sim.Advance(60.0);                     // a long hitch is dropped, not caught up on
		CHECK(sim.GetStepCount() <= 25);

		sim.Reset();
		sim.Advance(-1.0);
		CHECK(sim.GetStepCount() == 0);
	}

	void TestBlend()
	{
		Simulation sim(BallAt(10.0f));
		AddPhysics(sim);
		sim.Advance(Simulation::kStepSeconds * 1.5);
		const Object* ball = sim.GetWorld().Find("ball");
		CHECK(sim.GetStepCount() == 1);
		CHECK(Near(sim.GetBlend(), 0.5f, 0.001f));
		CHECK(Near(sim.GetBlendedPose(*ball).position, (ball->previousPose.position + ball->pose.position) * 0.5f, 1e-5f));
	}

	void TestReset()
	{
		Simulation sim(BallAt(10.0f));
		AddPhysics(sim);
		sim.Step(100);
		const Object first = *sim.GetWorld().Find("ball");

		sim.Reset();
		CHECK(sim.GetStepCount() == 0);
		CHECK(sim.GetWorld().Find("ball")->pose.position == ZNVector3(0.0f, 10.0f, 0.0f));
		sim.Step(100);
		CHECK(Same(first, *sim.GetWorld().Find("ball")));

		// Same start, one condition changed.
		sim.GetInitial().environment.gravity = ZNVector3(0.0f, -1.62f, 0.0f);
		sim.Reset();
		sim.Step(240);
		CHECK(Near(sim.GetWorld().Find("ball")->pose.position.y, 10.0f - 0.5f * 1.62f, 0.03f));
	}

	void TestBounce()
	{
		// Dropped 4 m onto the floor, a ball rises back to bounce^2 of that.
		for (const float bounce : { 0.0f, 0.5f, 0.8f })
		{
			WorldDesc desc;
			desc.objects = { Ball(ZNVector3(0, 4.25f, 0), 0.25f), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(20, 1, 20)) };
			desc.objects[0].bounce = bounce;
			desc.objects[1].bounce = 0.0f;
			Simulation sim(desc);
			AddPhysics(sim);
			const Object* ball = sim.GetWorld().Find("ball");

			int guard = 0;
			while (ball->velocity.y <= 0.0f && ball->pose.position.y > 0.26f && ++guard < 1000) sim.Step();
			sim.Step(2);
			float top = 0.0f;
			for (int i = 0; i < 480; ++i)
			{
				if (ball->velocity.y < 0.0f && i > 0) break;
				sim.Step();
				top = std::fmax(top, ball->pose.position.y - 0.25f);
			}
			CHECK(Near(top, 4.0f * bounce * bounce, 0.12f));

			sim.Step(240 * 20);
			CHECK(Near(ball->pose.position.y, 0.25f, 0.01f));   // ends up resting on the floor, not in it
			CHECK(ball->velocity.Length() < 0.05f);
		}
	}

	// A ball crosses many times the wall's thickness per step and still has to hit it.
	void TestFastBallHitsThinWall()
	{
		for (const float speed : { 10.0f, 50.0f, 150.0f, 400.0f })
			for (int i = 0; i < 20; ++i)
			{
				WorldDesc desc;
				desc.environment.gravity = ZNVector3(0, 0, 0);
				// Shifted a little each time, so the steps land differently around the wall.
				desc.objects = { Ball(ZNVector3(-5.0f + 0.083f * i, 0, 0), 0.1f), Box("wall", ZNVector3(0, 0, 0), ZNVector3(0.02f, 4, 4)) };
				desc.objects[0].velocity = ZNVector3(speed, 0, 0);
				Simulation sim(desc);
				AddPhysics(sim);
				sim.Step(240);
				CHECK(sim.GetWorld().Find("ball")->pose.position.x < 0.0f);
			}
	}

	void TestRolling()
	{
		// Pushed along a floor without spin, a ball slides at first; friction turns that into rolling.
		// A solid sphere ends at 5/7 of the starting speed, and then speed = spin * radius.
		WorldDesc desc;
		desc.objects = { Ball(ZNVector3(0, 0.25f, 0), 0.25f), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(200, 1, 20)) };
		desc.objects[0].velocity = ZNVector3(7, 0, 0);
		desc.objects[0].bounce = desc.objects[1].bounce = 0.0f;
		Simulation sim(desc);
		AddPhysics(sim);
		sim.Step(480);

		const Object* ball = sim.GetWorld().Find("ball");
		CHECK(Near(ball->velocity.x, 5.0f, 0.1f));
		CHECK(Near(ball->spin.z, -ball->velocity.x / 0.25f, 0.2f));   // clockwise when moving toward +x

		// The pose must turn along with the spin.
		const ZNQuaternion before = ball->pose.rotation;
		const float x = ball->pose.position.x;
		sim.Step(24);
		const float angle = (ball->pose.position.x - x) / 0.25f;
		const ZNQuaternion turned = ZNQuaternion::FromAxisAngle(ZNVector3(0, 0, -1), angle) * before;
		CHECK(Near(ball->pose.rotation.Rotate(ZNVector3(1, 0, 0)), turned.Rotate(ZNVector3(1, 0, 0)), 0.03f));

		// Without friction it just slides.
		desc.objects[0].friction = 0.0f;
		Simulation ice(desc);
		AddPhysics(ice);
		ice.Step(480);
		CHECK(Near(ice.GetWorld().Find("ball")->velocity.x, 7.0f, 0.01f));
		CHECK(ice.GetWorld().Find("ball")->spin.Length() < 0.01f);
	}

	// Two balls, a ramp and a pile of boxes: enough contacts for any difference to show.
	WorldDesc BusyWorld()
	{
		WorldDesc desc;
		desc.objects = { Ball(ZNVector3(-3, 6, 0.05f), 0.3f), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(40, 1, 40)),
			Box("ramp", ZNVector3(-2, 1, 0), ZNVector3(6, 0.2f, 3)) };
		desc.objects[2].pose.rotation = ZNQuaternion::FromAxisAngle(ZNVector3(0, 0, 1), -0.4f);
		static const char* names[] = { "b0", "b1", "b2", "b3", "b4", "b5" };
		for (int i = 0; i < 6; ++i)
		{
			desc.objects.push_back(Box(names[i], ZNVector3(3.0f + 0.05f * i, 0.5f + 0.7f * i, 0.03f * i), ZNVector3(0.6f, 0.6f, 0.6f)));
			desc.objects.back().moves = true;
		}
		return desc;
	}

	void TestSameStartSameResult()
	{
		Simulation a(BusyWorld()), b(BusyWorld());
		AddPhysics(a);
		AddPhysics(b);
		a.Step(1200);
		for (int i = 0; i < 1200; ++i) b.Step();
		const std::vector<Object> first = a.GetWorld().GetObjects();
		for (size_t i = 0; i < first.size(); ++i)
			CHECK(Same(first[i], b.GetWorld().GetObjects()[i]));

		a.Reset();
		a.Step(1200);
		for (size_t i = 0; i < first.size(); ++i)
			CHECK(Same(first[i], a.GetWorld().GetObjects()[i]));

		// Printed so that builds and platforms can be compared: the number must be the same everywhere.
		uint64_t hash = 14695981039346656037ull;
		for (const Object& object : first)
		{
			const float values[] = { object.pose.position.x, object.pose.position.y, object.pose.position.z,
				object.pose.rotation.x, object.pose.rotation.y, object.pose.rotation.z, object.pose.rotation.w,
				object.velocity.x, object.velocity.y, object.velocity.z };
			unsigned char bytes[sizeof(values)];
			std::memcpy(bytes, values, sizeof(values));
			for (unsigned char byte : bytes)
				hash = (hash ^ byte) * 1099511628211ull;
		}
		std::printf("busy world after 1200 steps: %016llx\n", static_cast<unsigned long long>(hash));
	}

	// Physics must accept changes made by other rules or by hand.
	void TestOthersMayChangeTheWorld()
	{
		struct Wind : Rule
		{
			void Step(World& world, float dt) override { world.Find("ball")->velocity.x += 2.0f * dt; }
		};
		Simulation sim(BallAt(10.0f));
		sim.GetInitial().objects[0].velocity = ZNVector3(0, 0, 0);
		sim.Reset();
		sim.AddRule(std::make_unique<Wind>());
		AddPhysics(sim);
		sim.Step(240);
		CHECK(Near(sim.GetWorld().Find("ball")->velocity.x, 2.0f, 0.001f));
		CHECK(Near(sim.GetWorld().Find("ball")->pose.position.x, 1.0f, 0.01f));

		sim.GetWorld().Find("ball")->pose.position = ZNVector3(0, 100, 0);
		sim.Step();
		CHECK(sim.GetWorld().Find("ball")->pose.position.y > 99.0f);

		// Gravity changed while running, on an object that has come to rest.
		WorldDesc desc;
		desc.objects = { Ball(ZNVector3(0, 0.25f, 0), 0.25f), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(20, 1, 20)) };
		Simulation rest(desc);
		AddPhysics(rest);
		rest.Step(1200);
		rest.GetWorld().GetEnvironment().gravity.y = 5.0f;
		rest.Step(240);
		CHECK(rest.GetWorld().Find("ball")->pose.position.y > 2.0f);
	}

	void TestRulesRunInOrder()
	{
		struct Recorder : Rule
		{
			Recorder(std::string& log, char id) : log(log), id(id) {}
			void Begin(World&) override       { log += 'B'; log += id; }
			void Step(World&, float) override { log += id; }
			std::string& log;
			char id;
		};
		std::string log;
		Simulation sim(BallAt(1.0f));
		sim.AddRule(std::make_unique<Recorder>(log, '1'));
		sim.AddRule(std::make_unique<Recorder>(log, '2'));
		sim.Step(2);
		sim.Reset();
		CHECK(log == "B1B21212B1B2");
	}

	void TestWorldFile(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "falling_ball.json", desc, error));
		if (!error.empty()) std::printf("  %s\n", error.c_str());
		CHECK(!desc.objects.empty() && desc.objects[0].name == "ball" && desc.objects[0].moves);

		CHECK(ParseWorld(R"({"objects":[{"name":"b","shape":{"box":[2,4,6]},"velocity":[1,2,3],"density":7800,"bounce":0.9,"friction":0.1,
			"rotation":{"axis":[0,0,2],"degrees":90}}]})", desc, error));
		CHECK(desc.objects[0].shape.halfExtents == ZNVector3(1.0f, 2.0f, 3.0f));
		CHECK(desc.objects[0].velocity == ZNVector3(1.0f, 2.0f, 3.0f));
		CHECK(!desc.objects[0].moves);
		CHECK(desc.objects[0].density == 7800.0f && desc.objects[0].bounce == 0.9f && desc.objects[0].friction == 0.1f);
		CHECK(Near(desc.objects[0].pose.rotation.Rotate(ZNVector3(1, 0, 0)), ZNVector3(0, 1, 0), 1e-5f));

		// Mistakes are reported and leave the previous world alone.
		const char* bad[] = {
			"{",
			"[]",
			R"({"gravty":[0,0,0]})",
			R"({"gravity":[0,0]})",
			R"({"objects":[{"shape":{"sphere":1}}]})",
			R"({"objects":[{"name":"a"}]})",
			R"({"objects":[{"name":"a","shape":{"cone":1}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":-1}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"moves":"yes"}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"density":0}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"bounce":1.5}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"friction":-1}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1}},{"name":"a","shape":{"sphere":1}}]})",
		};
		for (const char* text : bad)
		{
			error.clear();
			CHECK(!ParseWorld(text, desc, error));
			CHECK(!error.empty());
			CHECK(desc.objects.size() == 1 && desc.objects[0].name == "b");
		}
		CHECK(!LoadWorld(resources / "Worlds" / "missing.json", desc, error));
	}

	// What the renderer shows (Transform's Euler angles) must match the simulated rotation.
	void TestQuaternion()
	{
		const ZNVector3 axes[] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 }, { 1, 2, 3 }, { -1, 0.5f, 0.2f } };
		const ZNVector3 v(0.3f, -1.2f, 2.0f);
		for (const ZNVector3& axis : axes)
			for (int degrees = -360; degrees <= 360; degrees += 15)
			{
				const ZNQuaternion q = ZNQuaternion::FromAxisAngle(axis, ConvertDegreesToRadians((float)degrees));
				const ZNVector3 expected = q.Rotate(v);
				CHECK(Near(v * q.ToMatrix(), expected, 1e-4f));

				ZNFramework::Transform t;
				t.rotation = q.ToEulerDegrees();
				const ZNFramework::ZNMatrix4 m = t.GetWorldMatrix();
				const ZNVector3 drawn(
					v.x * m._11 + v.y * m._21 + v.z * m._31,
					v.x * m._12 + v.y * m._22 + v.z * m._32,
					v.x * m._13 + v.y * m._23 + v.z * m._33);
				CHECK(Near(drawn, expected, 0.02f));
			}

		const ZNQuaternion a = ZNQuaternion::FromAxisAngle({ 0, 1, 0 }, 0.0f);
		const ZNQuaternion b = ZNQuaternion::FromAxisAngle({ 0, 1, 0 }, 1.0f);
		const ZNQuaternion half = ZNQuaternion::FromAxisAngle({ 0, 1, 0 }, 0.5f);
		CHECK(Near(ZNQuaternion::Slerp(a, b, 0.5f).Rotate(v), half.Rotate(v), 1e-5f));
		CHECK(Near((half * half).Rotate(v), b.Rotate(v), 1e-5f));
		const ZNQuaternion negated(-b.x, -b.y, -b.z, -b.w);
		CHECK(Near(ZNQuaternion::Slerp(a, negated, 0.5f).Rotate(v), half.Rotate(v), 1e-5f));
	}
}

int main(int argc, char** argv)
{
	TestFreeFall();
	TestFrameRateIndependent();
	TestClock();
	TestBlend();
	TestReset();
	TestBounce();
	TestFastBallHitsThinWall();
	TestRolling();
	TestSameStartSameResult();
	TestOthersMayChangeTheWorld();
	TestRulesRunInOrder();
	TestWorldFile(argc > 1 ? argv[1] : "Resources");
	TestQuaternion();

	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
