// Headless checks for ZNSim. Links ZNSim only: if this builds, the world needs no renderer.
//   Tests.exe [Resources folder]
#include "ZNFramework/Audio/SoundMixer.h"   // only a header
#include "ZNFramework/Simulation/Rules/CircuitRule.h"
#include "ZNFramework/Simulation/Rules/HeatRule.h"
#include "ZNFramework/Simulation/Rules/PlumbingRule.h"
#include "ZNFramework/Simulation/Rules/DriveRule.h"
#include "ZNFramework/Simulation/Rules/ElevatorRule.h"
#include "ZNFramework/Simulation/Rules/KickRule.h"
#include "ZNFramework/Simulation/Rules/PhysicsRule.h"
#include "ZNFramework/Simulation/Rules/PortalRule.h"
#include "ZNFramework/Simulation/Rules/ReturnFallenRule.h"
#include "ZNFramework/Simulation/ShapeMath.h"
#include "ZNFramework/Simulation/Simulation.h"
#include "ZNFramework/Simulation/Rules/RecordRule.h"
#include "ZNFramework/Simulation/Rules/TouchRule.h"
#include "ZNFramework/Simulation/Rules/VolumeRule.h"
#include "ZNFramework/Simulation/Rules/HitRule.h"
#include "ZNFramework/Simulation/Rules/WalkRule.h"
#include "ZNFramework/Simulation/Rules/WaveRule.h"
#include "ZNFramework/Simulation/WorldFile.h"
#include "ZNFramework/Globe/Climate.h"
#include "ZNFramework/Globe/GlobePatches.h"
#include "ZNFramework/Globe/TileSource.h"
#include "ZNFramework/Globe/SpaceView.h"
#include "ZNFramework/Globe/WeatherAhead.h"
#include "ZNFramework/Globe/WindLines.h"
#include "ZNFramework/Graphics/StyleDoors.h"   // only a header
#include "ZNFramework/Math/ZNMeshCut.h"
#include "ZNFramework/Math/ZNTransform.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <functional>
#include <future>
#include <fstream>
#include <map>
#include <string>
#include <random>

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

	// A flipper with its pivot at the origin, pointing along +x, that swings toward +z.
	ObjectDesc Flipper()
	{
		ObjectDesc flipper;
		flipper.name = "flipper";
		flipper.shape.type = Shape::Type::Capsule;
		flipper.shape.radius = 0.09f;
		flipper.shape.halfLength = 0.3f;
		flipper.pose.position = ZNVector3(0.3f, 0, 0);
		flipper.drive = Drive{ "flip" };
		flipper.drive->degrees = -62.0f;
		flipper.drive->pressSeconds = 0.03f;
		return flipper;
	}

	void TestDrive()
	{
		WorldDesc desc;
		desc.objects = { Flipper(), Box("plunger", ZNVector3(5, 0, 0), ZNVector3(1, 1, 1)) };
		desc.objects[1].drive = Drive{ "pull" };
		desc.objects[1].drive->slide = ZNVector3(0, 0, -2);
		desc.objects[1].drive->pressSeconds = 1.0f;
		desc.objects[1].drive->releaseSeconds = 0.5f;
		Simulation sim(desc);
		sim.AddRule(std::make_unique<DriveRule>());
		AddPhysics(sim);
		const Object* flipper = sim.GetWorld().Find("flipper");
		const Object* plunger = sim.GetWorld().Find("plunger");

		sim.Step(10);
		CHECK(Near(flipper->pose.position, ZNVector3(0.3f, 0, 0), 1e-6f));

		sim.GetWorld().SetControl("flip", true);
		sim.GetWorld().SetControl("pull", true);
		sim.Step(120);
		const float up = 62.0f * 3.14159265f / 180.0f;
		CHECK(Near(flipper->pose.position, ZNVector3(0.3f * std::cos(up), 0, 0.3f * std::sin(up)), 1e-4f));
		CHECK(Near(plunger->pose.position.z, -1.0f, 1e-4f));

		// Half pulled: back in the same time as a full pull, so at half the speed.
		sim.GetWorld().SetControl("pull", false);
		sim.Step(60);
		CHECK(Near(plunger->pose.position.z, -0.5f, 1e-3f));
		sim.Step(61);
		CHECK(Near(plunger->pose.position.z, 0.0f, 1e-4f));

		// Back to the start with every control off.
		sim.Reset();
		CHECK(!sim.GetWorld().IsControlOn("flip"));
		sim.Step(5);
		CHECK(Near(sim.GetWorld().Find("flipper")->pose.position, ZNVector3(0.3f, 0, 0), 1e-6f));
	}

	// True if the ball got through the flipper instead of around its ends.
	bool PassesThrough(Simulation& sim, int steps)
	{
		const Object* ball = sim.GetWorld().Find("ball");
		const Object* flipper = sim.GetWorld().Find("flipper");
		bool wasInFront = true;
		for (int i = 0; i < steps; ++i)
		{
			sim.Step();
			const ZNVector3 along = flipper->pose.rotation.Rotate(ZNVector3(1, 0, 0));
			const ZNVector3 front(-along.z, 0, along.x);
			const ZNVector3 offset = ball->pose.position - flipper->pose.position;
			const bool beside = std::fabs(ZNVector3::Dot(offset, along)) < 0.3f;
			const bool inFront = ZNVector3::Dot(offset, front) > 0.0f;
			if (beside && wasInFront && !inFront)
				return true;
			if (!beside && !inFront)
				return false;   // went around
			wasInFront = inFront;
		}
		return false;
	}

	void TestFlipper()
	{
		// A resting ball leaves at least as fast as the spot that hit it.
		for (const float x : { 0.15f, 0.3f, 0.45f, 0.58f })
		{
			WorldDesc desc;
			desc.environment.gravity = ZNVector3(0, 0, 0);
			desc.objects = { Ball(ZNVector3(x, 0, 0.192f), 0.1f), Flipper() };
			desc.objects[0].bounce = desc.objects[1].bounce = 0.0f;
			Simulation sim(desc);
			sim.AddRule(std::make_unique<DriveRule>());
			AddPhysics(sim);
			sim.GetWorld().SetControl("flip", true);
			CHECK(!PassesThrough(sim, 60));
			const float spot = x * 62.0f * 3.14159265f / 180.0f / 0.03f;
			CHECK(sim.GetWorld().Find("ball")->velocity.Length() > 0.9f * spot);
			CHECK(sim.GetWorld().Find("ball")->velocity.Length() < 1.3f * spot / x * 0.7f);   // nor much faster than the tip
		}

		// Balls of every speed, arriving at every moment of the swing.
		int through = 0;
		for (const float speed : { 2.0f, 10.0f, 25.0f, 50.0f })
			for (const float x : { 0.1f, 0.25f, 0.4f, 0.55f })
				for (int wait = 0; wait < 12; ++wait)
				{
					WorldDesc desc;
					desc.environment.gravity = ZNVector3(0, 0, 0);
					desc.objects = { Ball(ZNVector3(x, 0, 0.2f + speed * wait / 240.0f), 0.1f), Flipper() };
					desc.objects[0].velocity = ZNVector3(0, 0, -speed);
					Simulation sim(desc);
					sim.AddRule(std::make_unique<DriveRule>());
					AddPhysics(sim);
					sim.GetWorld().SetControl("flip", true);
					through += PassesThrough(sim, 120);
				}
		CHECK(through == 0);
		if (through) std::printf("  %d of 192 balls went through\n", through);
	}

	void TestReturnFallen()
	{
		Simulation sim(BallAt(1.0f));
		AddPhysics(sim);
		sim.AddRule(std::make_unique<ReturnFallenRule>(-1.0f));
		float lowest = 0.0f;
		int returns = 0;
		for (int i = 0; i < 480; ++i)
		{
			const float before = sim.GetWorld().Find("ball")->pose.position.y;
			sim.Step();
			const Object* ball = sim.GetWorld().Find("ball");
			lowest = std::fmin(lowest, ball->pose.position.y);
			if (ball->pose.position.y > before + 1.0f)
			{
				++returns;
				CHECK(ball->pose.position == ZNVector3(0, 1.0f, 0));
				CHECK(ball->velocity == ZNVector3(0, 0, 0));
			}
		}
		CHECK(returns == 3);
		CHECK(lowest >= -1.0f);
	}

	void TestContacts()
	{
		// Every bounce is told once, with its speed; lying still is not told again.
		WorldDesc desc;
		desc.objects = { Ball(ZNVector3(0, 1.1f, 0), 0.1f), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(4, 1, 4)) };
		desc.objects[0].bounce = 0.5f;
		desc.objects[1].bounce = 0.0f;
		Simulation sim(desc);
		AddPhysics(sim);
		std::vector<float> speeds;
		for (int i = 0; i < 240 * 4; ++i)
		{
			sim.Step();
			for (const Contact& contact : sim.GetWorld().GetContacts())
			{
				speeds.push_back(contact.speed);
				CHECK(contact.a != contact.b && contact.a < 2 && contact.b < 2);
				CHECK(Near(contact.normal.y, contact.a == 0 ? -1.0f : 1.0f, 1e-3f));
				CHECK(Near(contact.point, ZNVector3(0, 0, 0), 0.03f));
			}
		}
		CHECK(speeds.size() >= 3 && speeds.size() < 12);
		if (speeds.size() >= 2)
		{
			CHECK(Near(speeds[0], std::sqrt(2 * 9.81f), 0.1f));
			CHECK(Near(speeds[1], 0.5f * speeds[0], 0.1f));
		}
		sim.Reset();
		CHECK(sim.GetWorld().GetContacts().empty());

		// Flying past 1 cm away is not touching, slow or fast.
		for (const float speed : { 2.0f, 40.0f })
		{
			WorldDesc past;
			past.environment.gravity = ZNVector3(0, 0, 0);
			past.objects = { Ball(ZNVector3(-1, 0.61f, 0), 0.1f), Box("box", ZNVector3(0, 0, 0), ZNVector3(1, 1, 1)) };
			past.objects[0].velocity = ZNVector3(speed, 0, 0);
			Simulation flight(past);
			AddPhysics(flight);
			size_t count = 0;
			for (int i = 0; i < 300; ++i)
			{
				flight.Step();
				count += flight.GetWorld().GetContacts().size();
			}
			CHECK(count == 0);
			CHECK(flight.GetWorld().Find("ball")->velocity == ZNVector3(speed, 0, 0));
			CHECK(flight.GetWorld().Find("ball")->pose.position.x > 1.0f);
		}
	}

	void TestKick()
	{
		const auto throwAt = [](float speed, float side, const Kick& kick) {
			WorldDesc desc;
			desc.environment.gravity = ZNVector3(0, 0, 0);
			ObjectDesc bumper;
			bumper.name = "bumper";
			bumper.shape.type = Shape::Type::Cylinder;
			bumper.shape.radius = 0.25f;
			bumper.shape.halfLength = 0.14f;
			bumper.kick = kick;
			bumper.friction = 0.0f;
			desc.objects = { Ball(ZNVector3(-1, 0, side), 0.1f), bumper };
			desc.objects[0].velocity = ZNVector3(speed, 0, 0);
			return desc;
		};

		// Slow or fast, the ball leaves at the kick's speed, straight away from where it hit.
		for (const float speed : { 0.5f, 3.0f, 30.0f })
			for (const float side : { 0.0f, 0.2f })
			{
				Kick kick;
				kick.speed = 9.0f;
				Simulation sim(throwAt(speed, side, kick));
				AddPhysics(sim);
				sim.AddRule(std::make_unique<KickRule>());
				bool hit = false;
				for (int i = 0; i < 800 && !hit; ++i)
				{
					sim.Step();
					hit = !sim.GetWorld().GetContacts().empty();
				}
				CHECK(hit);
				const Object* ball = sim.GetWorld().Find("ball");
				const float angle = std::asin(side / 0.35f);
				const ZNVector3 away(-std::cos(angle), 0, std::sin(angle));
				CHECK(ZNVector3::Dot(ball->velocity, away) > 8.8f);
			}

		// A fixed direction, a minimum hit and a rest between kicks.
		Kick kick;
		kick.speed = 9.0f;
		kick.direction = ZNVector3(0, 0, 2);
		kick.minHitSpeed = 2.0f;
		kick.restSeconds = 1.0f;
		for (const float speed : { 1.0f, 4.0f })
		{
			Simulation sim(throwAt(speed, 0, kick));
			AddPhysics(sim);
			sim.AddRule(std::make_unique<KickRule>());
			sim.Step(300);
			const Object* ball = sim.GetWorld().Find("ball");
			CHECK(speed > 2.0f ? Near(ball->velocity.z, 9.0f, 0.1f) : std::fabs(ball->velocity.z) < 0.1f);

			// Thrown again: too early at first, then ready.
			for (const bool ready : { false, true })
			{
				Object* again = sim.GetWorld().Find("ball");
				if (ready) { again->pose.position = ZNVector3(-3, 0, 0); again->velocity = ZNVector3(0, 0, 0); sim.Step(260); }
				again->pose.position = ZNVector3(-0.5f, 0, 0);
				again->velocity = ZNVector3(4, 0, 0);
				if (!ready) { sim.Reset(); again = sim.GetWorld().Find("ball"); again->pose.position = ZNVector3(-0.5f, 0, 0); again->velocity = ZNVector3(4, 0, 0);
					sim.Step(30); CHECK(Near(again->velocity.z, 9.0f, 0.1f));
					again->pose.position = ZNVector3(-0.5f, 0, 0); again->velocity = ZNVector3(4, 0, 0); }
				sim.Step(30);
				CHECK(Near(again->velocity.z, ready ? 9.0f : 0.0f, 0.1f));
			}
		}
	}

	void TestOneWay()
	{
		for (const float speed : { 0.3f, 2.0f, 10.0f, 25.0f, 60.0f })
			for (int offset = 0; offset < 8; ++offset)
				for (const float way : { 1.0f, -1.0f })
				{
					WorldDesc desc;
					desc.environment.gravity = ZNVector3(0, 0, 0);
					desc.objects = { Ball(ZNVector3(-way * (0.3f + speed * offset / 1920.0f), 0, 0), 0.1f), Box("gate", ZNVector3(0, 0, 0), ZNVector3(0.03f, 0.5f, 0.5f)) };
					desc.objects[0].velocity = ZNVector3(way * speed, 0, 0);
					desc.objects[1].oneWay = ZNVector3(1, 0, 0);
					Simulation sim(desc);
					AddPhysics(sim);
					sim.Step(480);
					const Object* ball = sim.GetWorld().Find("ball");
					if (way > 0.0f)
						CHECK(ball->pose.position.x > 0.2f && Near(ball->velocity.x, speed, 1e-3f));
					else
						CHECK(ball->pose.position.x > 0.1f);
				}
	}

	void TestRamp()
	{
		// Up 0.5 m, around a corner on a bridge, closed underneath while the space is low.
		const char* text = R"({"gravity":[0,-9.81,0],
			"objects":[{"name":"ball","shape":{"sphere":0.1},"moves":true,"position":[-1,0.1,0],"bounce":0,"friction":0.3},
				{"name":"floor","shape":{"box":[20,0.2,20]},"position":[0,-0.1,0],"bounce":0}],
			"ramps":[{"name":"ramp","width":0.5,"thickness":0.05,"rail":0.2,"closedBelow":0.3,"friction":0.1,"bounce":0.1,
				"points":[[0,0,0],[1,0.25,0],[2,0.5,0],[2.6,0.5,0.2],[2.9,0.5,0.8],[2.9,0.5,2]]}]})";
		WorldDesc desc;
		std::string error;
		CHECK(ParseWorld(text, desc, error));
		CHECK(desc.objects.size() == 3 && desc.objects[2].shape.type == Shape::Type::Mesh);
		if (desc.objects.size() != 3) return;

		// The mesh is closed and faces outward: its volume adds up.
		float volume = 0.0f;
		const std::vector<ZNVector3>& corners = *desc.objects[2].shape.triangles;
		for (size_t i = 0; i + 2 < corners.size(); i += 3)
			volume += ZNVector3::Dot(corners[i], ZNVector3::Cross(corners[i + 1], corners[i + 2])) / 6.0f;
		CHECK(volume > 0.3f && volume < 0.7f);

		const auto roll = [&](ZNVector3 from, ZNVector3 velocity, int steps, float& highest) {
			WorldDesc copy = desc;
			copy.objects[0].pose.position = from;
			copy.objects[0].velocity = velocity;
			Simulation sim(copy);
			AddPhysics(sim);
			highest = 0.0f;
			for (int i = 0; i < steps; ++i)
			{
				sim.Step();
				highest = std::fmax(highest, sim.GetWorld().Find("ball")->pose.position.y);
			}
			return sim.GetWorld().Find("ball")->pose.position;
		};
		float highest;
		ZNVector3 end = roll(ZNVector3(-1, 0.1f, 0), ZNVector3(5.5f, 0, 0), 960, highest);
		CHECK(end.z > 2.0f && highest > 0.59f && highest < 0.75f);       // over it and off the far end
		end = roll(ZNVector3(-1, 0.1f, 0), ZNVector3(2, 0, 0), 600, highest);
		CHECK(end.x < 0.0f && highest < 0.5f);                           // too slow: back down
		end = roll(ZNVector3(0.6f, 0.1f, 1.5f), ZNVector3(0, 0, -3), 240, highest);
		CHECK(end.z > 0.3f && highest < 0.11f);                          // stopped where it is closed
		end = roll(ZNVector3(2.35f, 0.1f, 1.5f), ZNVector3(0, 0, -3), 240, highest);
		CHECK(end.z < -0.5f && highest < 0.11f);                         // under the bridge
	}

	void TestPortal()
	{
		WorldDesc desc;
		desc.environment.gravity = ZNVector3(0, 0, 0);
		desc.objects = { Ball(ZNVector3(-1, 0, 0), 0.1f), Box("hole", ZNVector3(0, 0, 0), ZNVector3(0.1f, 1, 1)) };
		desc.objects[0].velocity = ZNVector3(10, 0, 0);
		desc.objects[1].portal = Portal{ ZNVector3(5, 0, 3), ZNVector3(0, 0, 2), 0.5f };
		Simulation sim(desc);
		AddPhysics(sim);
		sim.AddRule(std::make_unique<PortalRule>());
		const Object* ball = sim.GetWorld().Find("ball");
		for (int run = 0; run < 2; ++run)   // the second time after a reset in the middle of a trip
		{
			sim.Step(60);
			CHECK(Near(ball->pose.position, ZNVector3(-0.15f, 0, 0), 0.06f));   // held at the entrance
			CHECK(ball->velocity == ZNVector3(0, 0, 0));
			CHECK(ball->hidden);
			if (run == 0) sim.Reset();
			ball = sim.GetWorld().Find("ball");
			CHECK(ball->hidden == (run == 1));
		}
		sim.Step(120);
		CHECK(!ball->hidden);
		CHECK(Near(ball->velocity, ZNVector3(0, 0, 2), 1e-3f));
		CHECK(Near(ball->pose.position.x, 5.0f, 1e-3f) && ball->pose.position.z > 3.0f && ball->pose.position.z < 3.8f);
		CHECK((ball->pose.position - ball->previousPose.position).Length() < 0.02f);
	}

	Volume Region(ZNVector3 position, ZNVector3 size)
	{
		Volume v;
		v.name = "region";
		v.shape.type = Shape::Type::Box;
		v.shape.halfExtents = size * 0.5f;
		v.pose.position = position;
		return v;
	}

	void AddVolumesAndPhysics(Simulation& sim)
	{
		sim.AddRule(std::make_unique<VolumeRule>());
		AddPhysics(sim);
	}

	void TestVolumeGravity()
	{
		// Sideways gravity inside; outside nothing changes.
		WorldDesc desc;
		desc.objects = { Ball(ZNVector3(0, 0, 0), 0.1f), Ball(ZNVector3(20, 0, 0), 0.1f), Ball(ZNVector3(40, 0, 0), 0.1f) };
		desc.objects[1].name = "outside";
		desc.objects[2].name = "overlap";
		desc.volumes = { Region(ZNVector3(0, 0, 0), ZNVector3(10, 10, 10)), Region(ZNVector3(40, 0, 0), ZNVector3(10, 10, 10)),
			Region(ZNVector3(40, 0, 0), ZNVector3(10, 10, 10)) };
		desc.volumes[0].gravity = ZNVector3(2, 0, 0);
		desc.volumes[1].gravity = ZNVector3(2, 0, 0);
		desc.volumes[2].gravity = ZNVector3(0, 0, 3);
		Simulation sim(desc);
		AddVolumesAndPhysics(sim);
		sim.Step(240);
		CHECK(Near(sim.GetWorld().Find("ball")->velocity, ZNVector3(2, 0, 0), 1e-3f));
		CHECK(Near(sim.GetWorld().Find("outside")->velocity, ZNVector3(0, -9.81f, 0), 1e-3f));
		CHECK(Near(sim.GetWorld().Find("overlap")->velocity, ZNVector3(0, 0, 3), 1e-3f));   // the later one counts
		CHECK(sim.GetWorld().Find("ball")->spin.Length() < 1e-3f);

		// Switched off, it is as if it were not there.
		desc.volumes[0].on = false;
		Simulation off(desc);
		AddVolumesAndPhysics(off);
		off.Step(240);
		CHECK(Near(off.GetWorld().Find("ball")->velocity, ZNVector3(0, -9.81f, 0), 1e-3f));

		// Changing it while running works at once; Reset() goes back to the file.
		sim.GetWorld().GetVolumes()[0].gravity = ZNVector3(-2, 0, 0);
		sim.Step(240);
		CHECK(Near(sim.GetWorld().Find("ball")->velocity, ZNVector3(0, 0, 0), 1e-3f));
		sim.Reset();
		sim.Step(240);
		CHECK(Near(sim.GetWorld().Find("ball")->velocity, ZNVector3(2, 0, 0), 1e-3f));

		// Upside down, a ball bounces on the ceiling and comes to rest there.
		WorldDesc up;
		up.objects = { Ball(ZNVector3(0, 0, 0), 0.25f), Box("ceiling", ZNVector3(0, 3.1f, 0), ZNVector3(4, 0.2f, 4)) };
		up.objects[0].bounce = 0.5f;
		up.objects[1].bounce = 0.0f;
		up.volumes = { Region(ZNVector3(0, 0, 0), ZNVector3(4, 6, 4)) };
		up.volumes[0].gravity = ZNVector3(0, 98.1f, 0);
		Simulation flipped(up);
		AddVolumesAndPhysics(flipped);
		flipped.Step(1200);
		const Object* ball = flipped.GetWorld().Find("ball");
		CHECK(Near(ball->pose.position.y, 2.75f, 0.01f));
		float fastest = 0.0f;
		for (int i = 0; i < 240; ++i)
		{
			flipped.Step();
			fastest = std::fmax(fastest, ball->velocity.Length());
		}
		CHECK(fastest < 0.01f);
	}

	void TestBuoyancy()
	{
		// Water up to y = 0, thick enough for everything to settle.
		WorldDesc desc;
		Volume water = Region(ZNVector3(0, -10, 0), ZNVector3(200, 20, 200));
		water.density = 1000.0f;
		water.viscosity = 300.0f;
		desc.volumes = { water };
		ObjectDesc half = Ball(ZNVector3(0, 0.3f, 0), 0.5f);
		half.density = 500;
		ObjectDesc level = Ball(ZNVector3(10, -5, 0), 0.5f);
		level.name = "level";
		level.density = 1000;
		ObjectDesc crate = Box("crate", ZNVector3(20, 0, 0), ZNVector3(1, 1, 1));
		crate.moves = true;
		crate.density = 700;
		ObjectDesc raft = Box("raft", ZNVector3(30, 0, 0), ZNVector3(2, 0.4f, 2));
		raft.moves = true;
		raft.density = 400;
		raft.pose.rotation = ZNQuaternion::FromAxisAngle(ZNVector3(0, 0, 1), 0.4f);
		ObjectDesc log = Box("log", ZNVector3(40, 0, 0), ZNVector3(1, 1, 1));
		log.shape = {};
		log.shape.type = Shape::Type::Cylinder;
		log.shape.radius = 0.5f;
		log.shape.halfLength = 0.2f;
		log.moves = true;
		log.density = 250;
		desc.objects = { half, level, crate, raft, log };
		Simulation sim(desc);
		AddVolumesAndPhysics(sim);
		sim.Step(240 * 20);
		const World& world = sim.GetWorld();
		CHECK(Near(world.Find("ball")->pose.position.y, 0.0f, 0.01f));             // half under
		CHECK(Near(world.Find("level")->pose.position, ZNVector3(10, -5, 0), 1e-3f));
		CHECK(Near(world.Find("crate")->pose.position.y, -0.2f, 0.01f));           // 70% under
		CHECK(Near(world.Find("raft")->pose.position.y, 0.04f, 0.01f));            // 40% under, and level again
		CHECK(Near(world.Find("raft")->pose.rotation.Rotate(ZNVector3(0, 1, 0)), ZNVector3(0, 1, 0), 0.01f));
		CHECK(Near(world.Find("log")->pose.position.y, 0.1f, 0.01f));
		for (const Object& object : world.GetObjects())
			CHECK(object.velocity.Length() < 1e-3f && object.spin.Length() < 1e-3f);

		// The first step in clear water: weight minus the weight of the water.
		WorldDesc iron;
		iron.objects = { Ball(ZNVector3(0, -5, 0), 0.5f) };
		iron.objects[0].density = 4000;
		iron.volumes = { water };
		iron.volumes[0].viscosity.reset();
		Simulation sinking(iron);
		AddVolumesAndPhysics(sinking);
		sinking.Step();
		CHECK(Near(sinking.GetWorld().Find("ball")->velocity.y, -9.81f * 0.75f / 240.0f, 1e-5f));

		// Buoyancy goes against the gravity of its own region.
		iron.objects[0].density = 500;
		iron.volumes[0].gravity = ZNVector3(4, 0, 0);
		Simulation sideways(iron);
		AddVolumesAndPhysics(sideways);
		sideways.Step();
		CHECK(Near(sideways.GetWorld().Find("ball")->velocity, ZNVector3(-4.0f / 240.0f, 0, 0), 1e-5f));
	}

	void TestDrag()
	{
		const auto fall = [](float density, float viscosity, float ballDensity, ZNVector3 velocity, int steps) {
			WorldDesc desc;
			desc.objects = { Ball(ZNVector3(0, 0, 0), 0.25f) };
			desc.objects[0].density = ballDensity;
			desc.objects[0].velocity = velocity;
			desc.volumes = { Region(ZNVector3(0, 0, 0), ZNVector3(2000, 2000, 2000)) };
			desc.volumes[0].density = density;
			desc.volumes[0].viscosity = viscosity;
			Simulation sim(desc);
			AddVolumesAndPhysics(sim);
			sim.Step(steps);
			return sim.GetWorld().Find("ball")->velocity;
		};
		// The speed where drag balances weight, from the textbook: with the square, then Stokes' law.
		const float water = std::sqrt(8.0f / 3.0f * 0.25f * 9.81f * 1.0f / 0.47f);
		CHECK(Near(fall(1000, 0, 2000, ZNVector3(0, 0, 0), 2400).y, -water, 0.01f * water));
		const float sticky = 2.0f / 9.0f * 0.25f * 0.25f * 9.81f * 2000.0f / 500.0f;
		CHECK(Near(fall(0, 500, 2000, ZNVector3(0, 0, 0), 2400).y, -sticky, 0.01f * sticky));
		// Extreme drag stops things, it never throws them back.
		const ZNVector3 stopped = fall(0, 1e6f, 10, ZNVector3(50, 0, 0), 1);
		CHECK(stopped.x >= 0.0f && stopped.x < 0.1f);

		// Turning slows down too.
		WorldDesc desc;
		desc.environment.gravity = ZNVector3(0, 0, 0);
		desc.objects = { Ball(ZNVector3(0, 0, 0), 0.25f), Ball(ZNVector3(100, 0, 0), 0.25f) };
		desc.objects[1].name = "free";
		desc.volumes = { Region(ZNVector3(0, 0, 0), ZNVector3(10, 10, 10)) };
		desc.volumes[0].viscosity = 10.0f;
		Simulation sim(desc);
		AddVolumesAndPhysics(sim);
		for (Object& object : sim.GetWorld().GetObjects())
			object.spin = ZNVector3(0, 10, 0);
		sim.Step(24);
		const float rate = 15.0f * 10.0f / (1000.0f * 0.0625f);   // 8 pi mu r^3 / (2/5 m r^2)
		CHECK(Near(sim.GetWorld().Find("ball")->spin.y, 10.0f * std::exp(-rate * 0.1f), 0.05f));
		CHECK(Near(sim.GetWorld().Find("free")->spin.y, 10.0f, 1e-4f));
	}

	// The world that shows all of it: the same ball dropped in five places.
	void TestTouch()
	{
		// A lamp in the way does not slow the ball, but notices it. What stands aside notices nothing.
		WorldDesc desc = BallAt(0.0f);
		desc.objects.resize(1);
		desc.environment.gravity = ZNVector3(0, 0, 0);
		desc.objects[0].velocity = ZNVector3(4, 0, 0);
		ObjectDesc lamp = Box("lamp", ZNVector3(4, 0, 0), ZNVector3(0.2f, 2, 2));
		lamp.solid = false;
		desc.objects.push_back(lamp);
		lamp.name = "aside";
		lamp.pose.position.z = 5;
		desc.objects.push_back(lamp);
		Simulation sim(desc);
		AddPhysics(sim);
		sim.AddRule(std::make_unique<TouchRule>());
		const float radius = desc.objects[0].shape.radius;
		int noticed = 0;
		for (int i = 0; i < 480; ++i)
		{
			sim.Step();
			if (sim.GetWorld().Find("lamp")->sinceTouch == 0.0f)
			{
				++noticed;
				CHECK(Near(sim.GetWorld().Find("ball")->pose.position.x, 3.9f - radius, 0.05f));
			}
		}
		CHECK(noticed == 1);
		CHECK(Near(sim.GetWorld().Find("ball")->pose.position, ZNVector3(8, 0, 0), 1e-3f));
		CHECK(Near(sim.GetWorld().Find("lamp")->sinceTouch, 2.0f - (3.9f - radius) / 4.0f, 0.02f));
		CHECK(Near(sim.GetWorld().Find("lamp")->touchPoint, ZNVector3(3.9f, 0, 0), 0.05f));
		CHECK(sim.GetWorld().Find("aside")->sinceTouch > 1e5f);
	}

	// Two worlds side by side: kept in step, and apart only because of what was changed.
	void TestComparison()
	{
		WorldDesc desc = BallAt(5.0f);
		Volume pond;
		pond.name = "pond";
		pond.density = 1000.0f;
		pond.on = false;
		desc.volumes = { pond };
		WorldDesc heavy = desc, bouncy = desc;
		heavy.environment.gravity = ZNVector3(0, -19.62f, 0);
		bouncy.objects[0].bounce = 0.9f;
		bouncy.volumes[0].on = true;
		bouncy.volumes[0].density = 500.0f;

		CHECK(DifferentConditions(desc, desc).empty());
		CHECK(DifferentConditions(desc, heavy).size() == 1);
		CHECK(DifferentConditions(desc, bouncy).size() == 3);

		std::vector<std::unique_ptr<Simulation>> worlds;
		std::vector<const RecordRule*> records;
		for (const WorldDesc* from : { &desc, &desc, &heavy })
		{
			worlds.push_back(std::make_unique<Simulation>(*from));
			AddPhysics(*worlds.back());
			auto record = std::make_unique<RecordRule>();
			records.push_back(record.get());
			worlds.back()->AddRule(std::move(record));
		}
		for (int run = 0; run < 2; ++run)
		{
			// Uneven frames, a pause and a single step, as with a window.
			for (int frame = 0; frame < 300; ++frame)
				for (const auto& world : worlds)
				{
					frame == 100 ? world->Pause() : frame == 110 ? world->Play() : void();
					world->Advance(0.004 + 0.007 * (frame % 5));
					if (frame == 105)
						world->Step();
				}
			CHECK(worlds[0]->GetStepCount() > 1000);
			for (const auto& world : worlds)
				CHECK(world->GetStepCount() == worlds[0]->GetStepCount());
			const auto& tracks = records[0]->GetTracks();
			CHECK(tracks.size() == 1 && tracks[0].object == desc.objects[0].name);
			CHECK(tracks[0].samples.size() == worlds[0]->GetStepCount() / RecordRule::kSampleSteps + 1);
			CHECK(Near(tracks[0].samples[0].position, desc.objects[0].pose.position, 0.0f + 1e-6f));
			CHECK(!FirstApart(tracks[0], records[1]->GetTracks()[0], 0.0f));
			// 9.81 m/s2 more is 1 cm after 0.045 s.
			const auto parted = FirstApart(tracks[0], records[2]->GetTracks()[0], 0.01f);
			CHECK(parted && RecordRule::SecondsAt(*parted) > 0.03 && RecordRule::SecondsAt(*parted) < 0.07);
			for (const auto& world : worlds)
				world->Reset();
			CHECK(records[0]->GetTracks()[0].samples.size() == 1);
		}
	}

	// Highest and lowest point of the surface, over its resting level.
	std::pair<float, float> Heights(const Surface& surface)
	{
		const auto ends = std::minmax_element(surface.height.begin(), surface.height.end());
		return { *ends.second, *ends.first };
	}

	void TestWaves()
	{
		// A 6 x 6 m pool, 2 m deep, its surface at y = 0.
		WorldDesc pool;
		Volume water;
		water.name = "water";
		water.shape.type = Shape::Type::Box;
		water.shape.halfExtents = ZNVector3(3, 1, 3);
		water.pose.position = ZNVector3(0, -1, 0);
		water.density = 1000.0f;
		water.viscosity = 0.001f;
		water.waves = 0.1f;
		pool.volumes = { water };
		const auto start = [](Simulation& sim) {
			sim.AddRule(std::make_unique<WaveRule>());
			AddVolumesAndPhysics(sim);
		};
		const auto surfaceOf = [](const Simulation& sim) -> const Surface& { return sim.GetWorld().GetSurfaces()[0]; };

		// Left alone, water lies still.
		Simulation still(pool);
		start(still);
		still.Step(240);
		CHECK(surfaceOf(still).countX == 61 && surfaceOf(still).countZ == 61);
		CHECK(Heights(surfaceOf(still)) == std::make_pair(0.0f, 0.0f));

		// A ball falls in: a splash, then rings that reach the edge, then calm again.
		WorldDesc desc = pool;
		ObjectDesc ball = BallAt(2.0f).objects[0];
		ball.velocity = ZNVector3();
		ball.shape.radius = 0.3f;
		ball.density = 400.0f;
		desc.objects = { ball, Box("floor", ZNVector3(0, -2.5f, 0), ZNVector3(8, 1, 8)) };
		Simulation sim(desc), same(desc);
		start(sim);
		start(same);
		const ZNVector3 half = water.shape.halfExtents;
		double reached = 0.0;
		float splash = 0.0f, uneven = 0.0f, volumeError = 0.0f;
		for (int i = 0; i < 240 * 40; ++i)
		{
			sim.Step();
			if (i < 1200)
				same.Step();
			const Surface& surface = surfaceOf(sim);
			const auto [high, low] = Heights(surface);
			if (i < 960)
				splash = (std::max)(splash, high - low);
			if (reached == 0.0 && std::fabs(surface.At(2.9f, 0, half)) > 0.004f)
				reached = sim.GetTime();
			// The ball lands in the middle, so the waves are the same on all sides.
			uneven = (std::max)(uneven, std::fabs(surface.At(1.5f, 0, half) - surface.At(0, -1.5f, half)));
			if (i > 240 * 2)
			{
				const float under = std::clamp(0.3f - sim.GetWorld().Find("ball")->pose.position.y, 0.0f, 0.6f);
				const float displaced = 3.14159f * under * under * (0.3f - under / 3.0f);
				float mean = 0.0f;
				for (const float h : surface.height) mean += h / surface.height.size();
				volumeError = (std::max)(volumeError, std::fabs(mean - displaced / 36.0f));
			}
			if (i == 1199)
				CHECK(surface.height == surfaceOf(same).height);
		}
		const double fell = std::sqrt(2.0 * 1.7 / 9.81);
		std::printf("waves: splash %.2f m, at the edge after %.2f s, uneven %.4f, level off by %.5f m\n", splash, reached - fell, uneven, volumeError);
		CHECK(splash > 0.15f && splash < 1.0f);
		CHECK(reached - fell > 0.4 && reached - fell < 1.8);
		CHECK(uneven < 0.01f);
		CHECK(volumeError < 0.002f);
		std::printf("waves: at the end %.4f m, ball %.3f %.3f %.3f at %.3f m/s\n", Heights(surfaceOf(sim)).first - Heights(surfaceOf(sim)).second,
			sim.GetWorld().Find("ball")->pose.position.x, sim.GetWorld().Find("ball")->pose.position.y, sim.GetWorld().Find("ball")->pose.position.z, sim.GetWorld().Find("ball")->velocity.Length());
		CHECK(Heights(surfaceOf(sim)).first - Heights(surfaceOf(sim)).second < 0.004f);
		const Object& floating = *sim.GetWorld().Find("ball");
		CHECK(floating.velocity.Length() < 0.02f);
		CHECK(Near(floating.pose.position.y, 0.04f, 0.03f));   // 40 % under water
		CHECK(std::fabs(floating.pose.position.x) < 0.05f && std::fabs(floating.pose.position.z) < 0.05f);

		// Back at the start it is flat, and so it is while the volume is off.
		sim.Reset();
		CHECK(Heights(surfaceOf(sim)) == std::make_pair(0.0f, 0.0f));
		sim.Step(240);
		CHECK(Heights(surfaceOf(sim)).first > 0.01f);
		sim.GetWorld().GetVolumes()[0].on = false;
		sim.Step(2);
		CHECK(Heights(surfaceOf(sim)) == std::make_pair(0.0f, 0.0f));

		// Switching water on around something does not make a splash.
		WorldDesc later = pool;
		later.volumes[0].on = false;
		later.objects = { Box("block", ZNVector3(0, -0.5f, 0), ZNVector3(1, 1, 1)) };
		later.objects[0].drive = Drive{ "push" };
		later.objects[0].drive->slide = ZNVector3(1, 0, 0);
		later.objects[0].drive->pressSeconds = 0.5f;
		Simulation switched(later);
		switched.AddRule(std::make_unique<DriveRule>());
		start(switched);
		switched.Step(10);
		switched.GetWorld().GetVolumes()[0].on = true;
		switched.Step(10);
		CHECK(Heights(surfaceOf(switched)).first - Heights(surfaceOf(switched)).second < 0.001f);
		// Something driven through the water piles it up in front and leaves a hollow behind.
		switched.GetWorld().SetControl("push", true);
		switched.Step(80);
		std::printf("waves: %.3f m in front of a pushed block, %.3f m behind\n", surfaceOf(switched).At(1.3f, 0, half), surfaceOf(switched).At(0.4f, 0, half));
		CHECK(surfaceOf(switched).At(1.3f, 0, half) > 0.03f);
		CHECK(surfaceOf(switched).At(0.4f, 0, half) < -0.1f);

		// A wall across the pool keeps the other half calm.
		WorldDesc walled = desc;
		walled.objects.push_back(Box("wall", ZNVector3(1.5f, 0, 0), ZNVector3(0.05f, 3, 6)));
		Simulation divided(walled);
		start(divided);
		divided.Step(480);
		CHECK(std::fabs(surfaceOf(divided).At(1.2f, 0, half) - surfaceOf(divided).At(1.2f, 1, half)) > 1e-4f);
		CHECK(std::fabs(surfaceOf(divided).At(2.5f, 0, half) - surfaceOf(divided).At(2.5f, 1, half)) < 1e-6f);

		// Whatever is asked of it, it stays within bounds.
		for (const float viscosity : { 0.0f, 5000.0f })
			for (const float gravity : { 1.0f, 200.0f })
			{
				WorldDesc wild = desc;
				wild.environment.gravity = ZNVector3(0, -gravity, 0);
				wild.volumes[0].viscosity = viscosity;
				wild.objects[0].velocity = ZNVector3(5, -60, 3);
				Simulation storm(wild);
				start(storm);
				bool sane = true;
				for (int i = 0; i < 1200; ++i)
				{
					storm.Step();
					const auto [high, low] = Heights(surfaceOf(storm));
					sane = sane && high < 2.0f && low > -2.0f;   // false for NaN as well
				}
				CHECK(sane);
			}
	}

	void TestVolumeWorld(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "volumes.json", desc, error));
		if (!error.empty()) std::printf("  %s\n", error.c_str());
		CHECK(desc.volumes.size() == 4);
		Simulation sim(desc);
		sim.AddRule(std::make_unique<WaveRule>());
		AddVolumesAndPhysics(sim);

		std::map<std::string, double> landed;
		float highestAfterTurning = 0.0f, lowest = 10.0f;
		for (int i = 0; i < 240 * 30; ++i)
		{
			sim.Step();
			for (const char* name : { "ball_plain", "ball_moon", "ball_water", "ball_slime" })
				if (!landed.count(name) && sim.GetWorld().Find(name)->pose.position.y < 0.26f)
					landed[name] = sim.GetTime();
			const float y = sim.GetWorld().Find("ball_up")->pose.position.y;
			lowest = std::fmin(lowest, y);
			if (lowest < 3.0f) highestAfterTurning = std::fmax(highestAfterTurning, y);
		}
		std::printf("volumes: landed after %.2f plain, %.2f moon, %.2f water, %.2f slime s\n", landed["ball_plain"], landed["ball_moon"],
			landed["ball_water"], landed["ball_slime"]);
		CHECK(landed.size() == 4 && landed["ball_plain"] < landed["ball_moon"] && landed["ball_plain"] < landed["ball_water"]
			&& landed["ball_water"] < landed["ball_slime"]);
		CHECK(lowest > 0.3f && highestAfterTurning > 6.0f);   // falls up again before it reaches the floor
		for (const char* name : { "crate_light", "crate_heavy", "crate_slime", "crate_iron" })
		{
			const Object* crate = sim.GetWorld().Find(name);
			std::printf("volumes: %s at %.2f %.2f %.2f, %.3f m/s\n", name, crate->pose.position.x, crate->pose.position.y, crate->pose.position.z, crate->velocity.Length());
			CHECK(std::string(name) == "crate_iron" ? crate->pose.position.y < 0.6f : crate->pose.position.y > 3.0f && crate->pose.position.y < 4.0f);
		}
	}

	void TestPinball(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "pinball.json", desc, error));
		if (!error.empty()) { std::printf("  %s\n", error.c_str()); return; }
		const auto start = [&](Simulation& sim) {
			sim.AddRule(std::make_unique<DriveRule>());
			sim.AddRule(std::make_unique<WaveRule>());
			AddVolumesAndPhysics(sim);
			sim.AddRule(std::make_unique<TouchRule>());
			sim.AddRule(std::make_unique<KickRule>());
			sim.AddRule(std::make_unique<PortalRule>());
			sim.AddRule(std::make_unique<ReturnFallenRule>(-2.0f));
		};
		const auto launch = [](Simulation& sim, int pullSteps) {
			sim.Step(120);
			sim.GetWorld().SetControl("plunger", true);
			sim.Step(pullSteps);
			sim.GetWorld().SetControl("plunger", false);
		};

		{	// Left alone, the ball waits on the plunger.
			Simulation sim(desc);
			start(sim);
			const ZNVector3 before = sim.GetWorld().Find("ball")->pose.position;
			sim.Step(480);
			CHECK(Near(sim.GetWorld().Find("ball")->pose.position, before, 0.1f));
		}

		// A longer pull shoots further, and a full one gets out of the lane at the top.
		float reached[3] = { -9.0f, -9.0f, -9.0f };
		const int pulls[3] = { 40, 90, 240 };
		for (int i = 0; i < 3; ++i)
		{
			Simulation sim(desc);
			start(sim);
			launch(sim, pulls[i]);
			bool left = false;
			for (int k = 0; k < 480; ++k)
			{
				sim.Step();
				const ZNVector3 p = sim.GetWorld().Find("ball")->pose.position;
				reached[i] = std::fmax(reached[i], p.z);
				left = left || p.x < 0.0f;
			}
			if (i == 2) CHECK(left);
		}
		CHECK(reached[0] < reached[1] && reached[1] <= reached[2] + 0.05f);
		std::printf("pinball: pulls reach z = %.2f, %.2f, %.2f\n", reached[0], reached[1], reached[2]);

		// Balls sent back along the top are stopped at the gate.
		int returned = 0;
		for (int i = 0; i < 20; ++i)
		{
			Simulation sim(desc);
			start(sim);
			Object* ball = sim.GetWorld().Find("ball");
			ball->pose.position = ball->previousPose.position = ZNVector3(0.7f, 0.1f, 3.35f + 0.015f * i);
			ball->velocity = ZNVector3(3.0f + i, 0, 0);
			for (int k = 0; k < 480; ++k)
			{
				sim.Step();
				if (ball->pose.position.y > 0.0f && ball->pose.position.x > 1.6f && ball->pose.position.z > 2.5f)
				{
					++returned;
					break;
				}
			}
		}
		CHECK(returned == 0);

		// Follows one ball sent from a place on the board. `seen` is asked after every step.
		const auto send = [&](ZNVector3 from, ZNVector3 velocity, int steps, auto seen) {
			Simulation sim(desc);
			start(sim);
			Object* ball = sim.GetWorld().Find("ball");
			ball->pose.position = ball->previousPose.position = from;
			ball->velocity = velocity;
			for (int i = 0; i < steps; ++i)
			{
				sim.Step();
				if (seen(ball->pose.position))
					return true;
			}
			return false;
		};

		// Up the ramp, through the upper level and down to the left flipper.
		int climbed = 0, wentUnder = 0;
		for (int i = 0; i < 10; ++i)
		{
			int stage = 0;
			climbed += send(ZNVector3(-0.52f + 0.02f * i, 0.1f, -0.9f), ZNVector3(-7.6f, 0, 18.4f), 240 * 15, [&](const ZNVector3& p) {
				if (stage == 0 && p.y > 0.4f && p.x < -1.9f) stage = 1;                       // upstairs
				if (stage == 1 && p.y < 0.2f && p.x > -1.95f && p.z < -2.2f) stage = 2;       // down in the inside lane
				return stage == 2 && p.x > -0.9f && p.z < -3.2f;
			});
			// The left passage leads under it.
			bool under = false;
			wentUnder += send(ZNVector3(-2.15f + 0.01f * i, 0.1f, 1.6f), ZNVector3(0, 0, -1.0f - i), 240 * 4, [&](const ZNVector3& p) {
				under = under || (p.y < 0.2f && p.x < -1.3f && p.z < 0.5f && p.z > 0.2f);
				return under && p.x > -1.3f && p.z < -0.6f;
			});
		}
		CHECK(climbed == 10);
		CHECK(wentUnder == 10);

		// A ball that has run out of speed upstairs still finds its way down: no seam, corner or rail
		// holds it. Put down in a grid; a few of them land on a rail or a bumper and do not count.
		int putDown = 0, stayed = 0;
		for (float x = -2.32f; x < -1.5f; x += 0.06f)
			for (float z = -2.0f; z < 0.6f; z += 0.09f)
			{
				Simulation sim(desc);
				start(sim);
				Object* ball = sim.GetWorld().Find("ball");
				ball->pose.position = ball->previousPose.position = ZNVector3(x, 0.45f, z);
				sim.Step(24);
				const ZNVector3 p = ball->pose.position;
				if (p.y < 0.41f || p.y > 0.47f || (p.x > -1.75f && p.z > -0.1f && p.z < 0.4f))
					continue;
				++putDown;
				for (int i = 0; i < 10 && ball->pose.position.y > 0.35f; ++i)
					sim.Step(240);
				if (ball->pose.position.y > 0.35f)
				{
					++stayed;
					std::printf("  stays upstairs at %.3f %.3f\n", ball->pose.position.x, ball->pose.position.z);
				}
			}
		std::printf("pinball: %d balls put down upstairs\n", putDown);
		CHECK(putDown > 150);
		CHECK(stayed == 0);

		// The lamps in the floor notice the ball and do not change its way: a launch passes six of them.
		{
			WorldDesc dark = desc;
			std::erase_if(dark.objects, [](const ObjectDesc& d) { return !d.solid; });
			CHECK(dark.objects.size() + 20 < desc.objects.size());
			Simulation lit(desc), unlit(dark);
			float apart = 0.0f;
			for (Simulation* sim : { &lit, &unlit })
			{
				start(*sim);
				sim->GetWorld().SetControl("plunger", true);
				sim->Step(240);
				sim->GetWorld().SetControl("plunger", false);
			}
			for (int i = 0; i < 120; ++i)
			{
				lit.Step();
				unlit.Step();
				apart = (std::max)(apart, (lit.GetWorld().Find("ball")->pose.position - unlit.GetWorld().Find("ball")->pose.position).Length());
			}
			std::printf("pinball: lamps move the ball by %.5f m\n", apart);
			CHECK(apart < 0.001f);
			for (int i = 1; i <= 6; ++i)
				CHECK(lit.GetWorld().Find("lamp_launch_" + std::to_string(i))->sinceTouch < 0.5f);
			CHECK(lit.GetWorld().Find("lamp_fan_1")->sinceTouch > 1.0f);
		}

		// Three regions: a light left side, a heavy right side, shallow water at the bottom.
		CHECK(desc.volumes.size() == 3);
		const auto change = [&](ZNVector3 from, ZNVector3 velocity, bool on) {
			WorldDesc copy = desc;
			for (Volume& volume : copy.volumes)
				volume.on = on;
			Simulation sim(copy);
			start(sim);
			Object* ball = sim.GetWorld().Find("ball");
			ball->pose.position = ball->previousPose.position = from;
			ball->velocity = velocity;
			sim.Step(24);
			return ball->velocity.z - velocity.z;
		};
		const ZNVector3 left(-0.6f, 0.1f, 2.3f), right(1.4f, 0.1f, 0.5f), low(0.0f, 0.1f, -2.5f);
		const float plain = change(right, ZNVector3(0, 0, 0), false);
		CHECK(change(left, ZNVector3(0, 0, 0), true) > 0.7f * plain);
		CHECK(change(right, ZNVector3(0, 0, 0), true) < 1.3f * plain);
		CHECK(change(low, ZNVector3(0, 0, 15), true) < change(low, ZNVector3(0, 0, 15), false) - 1.0f);

		// The wormholes: left to right, right and middle to left.
		const auto comesOutAt = [&](const char* hole, ZNVector3 exit) {
			const auto found = std::find_if(desc.objects.begin(), desc.objects.end(), [&](const ObjectDesc& d) { return d.name == hole; });
			if (found == desc.objects.end()) return false;
			ZNVector3 front = found->pose.rotation.Rotate(ZNVector3(0, 0, 1));
			if (front.x > 0.0f) front = front * -1.0f;   // all three face left
			return send(found->pose.position + front * 0.3f + ZNVector3(0, 0.1f - found->pose.position.y, 0), front * -6.0f, 240,
				[&](const ZNVector3& p) { return Near(p, exit, 0.05f); });
		};
		CHECK(comesOutAt("wormhole_left", ZNVector3(0.62f, 0.1f, 2.2f)));
		CHECK(comesOutAt("wormhole_right", ZNVector3(-1.35f, 0.1f, 2.58f)));
		CHECK(comesOutAt("wormhole_middle", ZNVector3(-1.35f, 0.1f, 2.58f)));

		// The left outlane throws the ball back into play, most of the time.
		int saved = 0;
		for (int i = 0; i < 40; ++i)
		{
			Simulation sim(desc);
			start(sim);
			Object* ball = sim.GetWorld().Find("ball");
			ball->pose.position = ball->previousPose.position = ZNVector3(-2.18f + 0.025f * (i % 8), 0.1f, -2.45f);
			ball->velocity = ZNVector3((i % 5 - 2) * 0.8f, 0, -1.0f - (i % 7));
			bool back = false;
			for (int k = 0; k < 720 && !back; ++k)
			{
				sim.Step();
				back = ball->pose.position.x > -1.75f && ball->pose.position.x < 1.0f && ball->pose.position.z > -2.75f;
			}
			saved += back;
		}
		CHECK(saved >= 28 && saved <= 40);
		std::printf("pinball: %d of 40 balls saved by the left outlane\n", saved);

		// Five minutes of play in several games: the ball stays on the board or drains, and never gets stuck.
		int drains = 0, hits = 0, backInLane = 0;
		std::map<std::string, int> kicks;
		for (int game = 0; game < 10; ++game)
		{
			Simulation sim(desc);
			start(sim);
			const Object* ball = sim.GetWorld().Find("ball");
			int still = 0;
			bool inside = true, stuck = false, launched = false;
			float fastest = 0.0f;
			for (int i = 0; i < 240 * 60; ++i)
			{
				const ZNVector3 p = ball->pose.position;
				const bool waiting = p.x > 2.0f && p.z < -2.5f;
				sim.GetWorld().SetControl("plunger", waiting && i % 480 < 110 + game % 5 * 25);
				const bool near = p.z < -2.9f && p.z > -4.0f && std::fabs(p.x) < 0.8f;
				const bool flip = near && (i / (7 + game)) % 3 == 0;
				hits += near && flip;
				sim.GetWorld().SetControl("left_flipper", flip);
				sim.GetWorld().SetControl("right_flipper", flip);
				sim.Step();
				const ZNVector3 q = ball->pose.position;
				for (const Contact& contact : sim.GetWorld().GetContacts())
					for (const size_t index : { contact.a, contact.b })
						if (sim.GetWorld().GetObjects()[index].kick)
							++kicks[sim.GetWorld().GetObjects()[index].name];
				// Past the gate once, the ball only comes back to the lane by draining.
				if (q.y > p.y + 0.5f) launched = false;
				launched = launched || q.x < 1.0f;
				if (launched && q.y > 0.0f && q.x > 1.98f && q.z < 1.9f) { ++backInLane; launched = false; }
				if (q.y > p.y + 0.5f) ++drains;
				inside = inside && std::fabs(q.x) < 2.5f && q.z < 4.2f && q.y < 0.65f && (q.y > 0.0f || q.z < -4.2f);
				fastest = std::fmax(fastest, ball->velocity.Length());
				still = !waiting && (q - p).Length() < 0.0002f ? still + 1 : 0;
				if (still == 480) { stuck = true; std::printf("  game %d: stuck at x %.2f z %.2f\n", game, q.x, q.z); }
			}
			CHECK(inside);
			CHECK(!stuck);
			std::printf("pinball: game %d fastest %.1f m/s\n", game, fastest);
		}
		CHECK(drains > 5 && hits > 0);
		CHECK(backInLane == 0);
		for (const auto& [name, count] : kicks)
			std::printf("pinball: %s hit %d times\n", name.c_str(), count);
		CHECK(kicks.size() >= 6);
		std::printf("pinball: %d drains\n", drains);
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

		// A wall becomes one box per stretch, and the outer edges meet at the corner.
		WorldDesc walls;
		CHECK(ParseWorld(R"({"walls":[{"name":"w","points":[[0,0],[2,0],[2,3]],"height":1,"thickness":0.2,"bounce":0.5}]})", walls, error));
		CHECK(walls.objects.size() == 2 && walls.objects[1].name == "w/1");
		if (walls.objects.size() == 2)
		{
			const auto end = [](const ObjectDesc& box, float x, float z) {
				return box.pose.position + box.pose.rotation.Rotate(ZNVector3(x * box.shape.halfExtents.x, 0, z * box.shape.halfExtents.z));
			};
			CHECK(Near(end(walls.objects[0], 1, -1), ZNVector3(2.1f, 0.5f, -0.1f), 1e-4f));
			CHECK(Near(end(walls.objects[1], -1, -1), ZNVector3(2.1f, 0.5f, -0.1f), 1e-4f));
			CHECK(Near(end(walls.objects[1], 1, 0), ZNVector3(2.0f, 0.5f, 3.0f), 1e-4f));
			CHECK(walls.objects[0].bounce == 0.5f);
		}
		CHECK(ParseWorld(R"({"objects":[{"name":"f","shape":{"capsule":{"radius":0.1,"length":2}},
			"drive":{"control":"go","pivot":[1,0,0],"degrees":30,"press":0.5}}]})", walls, error));
		CHECK(walls.objects[0].shape.halfLength == 1.0f && walls.objects[0].drive && walls.objects[0].drive->control == "go"
			&& walls.objects[0].drive->pressSeconds == 0.5f);

		CHECK(ParseWorld(R"({"objects":[{"name":"b","shape":{"cylinder":{"radius":0.5,"height":2}},"kick":{"speed":9,"rest":3},"oneWay":[1,0,0]}],
			"walls":[{"name":"w","points":[[0,0],[2,0]],"height":1,"thickness":0.2,"kick":{"speed":4}}]})", walls, error));
		CHECK(walls.objects[0].shape.halfLength == 1.0f && walls.objects[0].kick && walls.objects[0].kick->restSeconds == 3.0f && walls.objects[0].oneWay);
		CHECK(walls.objects[1].kick && walls.objects[1].kick->speed == 4.0f);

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
			R"({"objects":[{"name":"a","shape":{"capsule":{"radius":1}}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"drive":{}}]})",
			R"({"objects":[{"name":"a","shape":{"cylinder":{"radius":1}}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"kick":{}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"kick":{"speed":1,"rest":-1}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"oneWay":[0,0,0]}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"drive":{"control":"c","press":0}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"moves":true,"drive":{"control":"c"}}]})",
			R"({"objects":[{"name":"a","shape":{"sphere":1},"portal":{"hold":1}}]})",
			R"({"ramps":[{"name":"r","width":1,"thickness":0.1,"points":[[0,0,0]]}]})",
			R"({"ramps":[{"name":"r","width":1,"thickness":0.1,"points":[[0,0,0],[0,1,0]]}]})",
			R"({"ramps":[{"name":"r","width":1,"thickness":0.1,"points":[[0,0,0],[1,0,0],[0,0,0]]}]})",
			R"({"ramps":[{"name":"r","width":4,"thickness":0.1,"points":[[0,0,0],[1,0,0],[1.5,0,0.5],[1.5,0,2]]}]})",
			R"({"ramps":[{"name":"r","thickness":0.1,"points":[[0,0,0],[1,0,0]]}]})",
			R"({"volumes":{}})",
			R"({"volumes":[{"name":"v"}]})",
			R"({"volumes":[{"shape":{"sphere":1}}]})",
			R"({"volumes":[{"name":"v","shape":{"sphere":1},"density":-1}]})",
			R"({"volumes":[{"name":"v","shape":{"sphere":1},"viscosity":-1}]})",
			R"({"volumes":[{"name":"v","shape":{"sphere":1},"gravity":5}]})",
			R"({"volumes":[{"name":"v","shape":{"sphere":1},"drag":5}]})",
			R"({"volumes":[{"name":"v","shape":{"sphere":1},"density":1000,"waves":0.1}]})",
			R"({"volumes":[{"name":"v","shape":{"box":[1,1,1]},"waves":0.1}]})",
			R"({"volumes":[{"name":"v","shape":{"box":[1,1,1]},"density":1000,"waves":0}]})",
			R"({"volumes":[{"name":"v","shape":{"box":[1,1,1]},"density":1000,"waves":0.001}]})",
			R"({"objects":[{"name":"o","shape":{"sphere":1},"moves":true,"solid":false}]})",
			R"({"objects":[{"name":"v","shape":{"sphere":1}}],"volumes":[{"name":"v","shape":{"sphere":1}}]})",
			R"({"circuit":{}})",
			R"({"circuit":[{"name":"w","wire":{"ohms":1},"from":"a"}]})",
			R"({"circuit":[{"name":"w","wire":{"ohms":1},"from":"a","to":"a"}]})",
			R"({"circuit":[{"name":"w","from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"w","wire":{"ohms":1,"amps":0},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"w","wire":{"ohms":1},"load":{"volts":1,"watts":1},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":0},"from":"a","to":"b"},{"name":"w","wire":{"ohms":1},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"l","load":{"volts":9},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"s","switch":{},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"s","breaker":{"amps":16},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"s","breaker":{"control":"off"},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"s","breaker":{"control":"off","amps":0},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"b","wire":{"ohms":1},"from":"a","to":"b"}]})",
			R"({"circuit":[{"name":"b","source":{"volts":9,"ohms":1},"from":"a","to":"b"},{"name":"w","wire":{"ohms":1},"from":"a","to":"B"}]})",
			R"({"walls":[{"name":"w","points":[[0,0]],"height":1,"thickness":1}]})",
			R"({"walls":[{"name":"w","points":[[0,0],[0,0]],"height":1,"thickness":1}]})",
			R"({"walls":[{"name":"w","points":[[0,0],[1,0]],"thickness":1}]})",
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

	CircuitPart Part(const char* name, CircuitPart::Type type, const char* from, const char* to, float ohms = 0, float volts = 0, float watts = 0)
	{
		CircuitPart part;
		part.name = name;
		part.type = type;
		part.from = from;
		part.to = to;
		part.ohms = ohms;
		part.volts = volts;
		part.watts = watts;
		part.control = name;
		return part;
	}

	// As much current leaves every point as flows into it.
	bool Balanced(const World& world)
	{
		std::map<std::string, double> sum;   // of hundreds at some points
		for (size_t i = 0; i < world.GetCircuit().size(); ++i)
		{
			sum[world.GetCircuit()[i].from] -= world.GetFlows()[i].amps;
			sum[world.GetCircuit()[i].to] += world.GetFlows()[i].amps;
		}
		return std::all_of(sum.begin(), sum.end(), [](const auto& point) { return std::fabs(point.second) < 1e-3; });
	}

	// Shapes from a second file, next to the world file.
	void TestMeshFile(const std::filesystem::path& resources)
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / ("ZNTests_" + std::to_string(std::random_device{}()));
		std::filesystem::create_directories(folder);
		const auto write = [&](uint32_t lastCorner, size_t cut) {
			const float corners[] = { 0, 0, 0, 1, 0, 0, 0, 0, 1 };
			const uint32_t counts[] = { 3, 1 }, triangle[] = { 0, 2, lastCorner }, one = 1, length = 5;
			std::string data = "ZNMESHES";
			const auto add = [&](const void* from, size_t size) { data.append(static_cast<const char*>(from), size); };
			add(&one, 4), add(&length, 4), add("plate", 5), add(counts, 8), add(corners, 36), add(triangle, 12);
			std::ofstream(folder / "a.meshes", std::ios::binary).write(data.data(), static_cast<std::streamsize>(data.size() - cut));
		};
		const auto world = [](const char* object) {
			return std::string(R"({"meshes":"a.meshes","objects":[{"name":"a","shape":{"mesh":"plate"},"group":"up"},{"name":"b",)") + object + "}]}";
		};
		const std::string good = world(R"("shape":{"mesh":"plate"},"position":[5,0,0])");
		WorldDesc desc;
		std::string error;
		write(1, 0);
		CHECK(ParseWorld(good, desc, error, folder) && desc.objects.size() == 2);
		if (desc.objects.size() != 2) return;
		CHECK(desc.objects[0].shape.type == Shape::Type::Mesh && desc.objects[0].shape.triangles->size() == 3);
		CHECK((*desc.objects[0].shape.triangles)[1].z == 1.0f && (*desc.objects[0].shape.triangles)[2].x == 1.0f);
		CHECK(desc.objects[0].shape.triangles == desc.objects[1].shape.triangles);   // not copied
		CHECK(World(desc).GetObjects()[0].group == "up" && World(desc).GetObjects()[1].group.empty());

		CHECK(!ParseWorld(good, desc, error, folder / "elsewhere"));
		CHECK(!ParseWorld(world(R"("shape":{"mesh":"plates"})"), desc, error, folder));
		CHECK(!ParseWorld(world(R"("shape":{"mesh":"plate"},"moves":true)"), desc, error, folder));
		CHECK(!ParseWorld(world(R"("shape":{"mesh":"plate"},"drive":{"control":"c","press":{"axis":[1,0,0],"degrees":9}})"), desc, error, folder));
		write(3, 0);
		CHECK(!ParseWorld(good, desc, error, folder));
		for (size_t cut = 1; cut < 60; cut += 7)
		{
			write(1, cut);
			CHECK(!ParseWorld(good, desc, error, folder));
		}
		CHECK(desc.objects.size() == 2);
		std::filesystem::remove(folder / "a.meshes");
		std::filesystem::remove(folder);

		// The house.
		CHECK(LoadWorld(resources / "Worlds" / "duplex.json", desc, error));
		std::map<std::string, int> looks;
		int misplaced = 0;
		for (const ObjectDesc& d : desc.objects)
		{
			++looks[d.look];
			const ZNVector3 p = d.pose.position;
			misplaced += std::fabs(p.x) > 6.0f || std::fabs(p.z) > 14.0f || p.y < -2.0f || p.y > 8.0f;
		}
		CHECK(misplaced == 0);
		// Everything that has a switch or a tap is in a room. What stands in a wall is in the one it opens to.
		std::map<std::string, std::string> rooms;
		for (const ObjectDesc& d : desc.objects)
			rooms[d.name] = d.room;
		const World house(desc);
		int homeless = 0;
		for (const Object& o : house.GetObjects())
			homeless += (o.look == "outlet" || o.look == "lamp" || o.look == "switch") && o.room.empty();
		CHECK(homeless == 0);
		CHECK(rooms["sink_1"] == "Kitchen" && rooms["bathtub_2"] == "Bathroom 2" && rooms["shower_1"] == "Bathroom 1");
		CHECK(rooms["outlet_2"] == "Living room" && rooms["outlet_5"] == "Foyer" && rooms["boiler_1"] == "Utility" && rooms["wall_1"].empty());
		CHECK(looks["pipe_cold"] > 100 && looks["pipe_hot"] > 100 && looks["pipe_drain"] > 100 && looks["outlet"] == 47 && looks["panel"] == 2);
	}

	void TestCircuit()
	{
		using Type = CircuitPart::Type;
		const auto run = [](std::vector<CircuitPart> parts, std::initializer_list<const char*> on = {}) {
			WorldDesc desc;
			desc.circuit = std::move(parts);
			for (const char* name : { "lamp", "lamp_2" })
				desc.objects.push_back(Box(name, ZNVector3(), ZNVector3(1, 1, 1)));
			auto sim = std::make_unique<Simulation>(desc);
			sim->AddRule(std::make_unique<CircuitRule>());
			for (const char* control : on)
				sim->GetWorld().SetControl(control, true);
			sim->Step();
			CHECK(Balanced(sim->GetWorld()));
			return sim;
		};
		const CircuitPart mains = Part("mains", Type::Source, "n", "l", 0.4f, 220.0f);
		const CircuitPart lamp = Part("lamp", Type::Load, "s", "n", 0, 220.0f, 60.0f);

		// One lamp and its switch.
		{
			const auto sim = run({ mains, Part("sw", Type::Switch, "l", "s"), lamp });
			World& world = sim->GetWorld();
			CHECK(Near(world.GetFlows()[0].amps, 0.0f, 1e-6f) && Near(world.GetFlows()[2].amps, 0.0f, 1e-6f) && Near(world.Find("lamp")->power, 0.0f, 1e-6f));
			CHECK(Near(world.GetFlows()[1].volts, 220.0f, 1e-3f));   // all of it waits at the open switch
			world.SetControl("sw", true);
			sim->Step();
			const float ohms = 220.0f * 220.0f / 60.0f, amps = 220.0f / (ohms + 0.41f);
			CHECK(Near(world.GetFlows()[2].amps, amps, 1e-5f) && Near(world.GetFlows()[2].volts, amps * ohms, 1e-3f));
			CHECK(Near(world.Find("lamp")->power, amps * amps * ohms / 60.0f, 1e-5f) && world.Find("lamp_2")->power == 0.0f);
			world.GetCircuit()[0].volts = 110.0f;   // half the volts: half the current, a quarter of the light
			sim->Step();
			CHECK(Near(world.GetFlows()[2].amps, 0.5f * amps, 1e-5f) && Near(world.Find("lamp")->power, 0.25f, 1e-3f));
			sim->Reset();
			CHECK(Near(world.Find("lamp")->power, 0.0f, 1e-6f) && Near(world.GetFlows()[2].amps, 0.0f, 1e-6f));
		}
		// A second user takes some of the volts from the first.
		{
			const CircuitPart heater = Part("lamp_2", Type::Load, "h", "n", 0, 220.0f, 2000.0f);
			const auto sim = run({ mains, Part("sw", Type::Switch, "l", "s"), lamp, Part("sw_2", Type::Switch, "l", "h"), heater }, { "sw" });
			World& world = sim->GetWorld();
			const float alone = world.Find("lamp")->power;
			world.SetControl("sw_2", true);
			sim->Step();
			CHECK(world.Find("lamp")->power < alone - 0.02f && world.Find("lamp_2")->power > 0.9f);
			CHECK(Near(world.GetFlows()[0].amps, world.GetFlows()[2].amps + world.GetFlows()[4].amps, 1e-4f));
		}
		// Not only side by side or one after another: a bridge. By hand: 40/7 V and 30/7 V.
		{
			const auto sim = run({ Part("b", Type::Source, "g", "t", 1e-6f, 10.0f), Part("r1", Type::Wire, "t", "x", 1), Part("r2", Type::Wire, "t", "y", 2),
				Part("r3", Type::Wire, "x", "g", 2), Part("r4", Type::Wire, "y", "g", 1), Part("r5", Type::Wire, "x", "y", 1) });
			const auto& flows = sim->GetWorld().GetFlows();
			CHECK(Near(flows[3].volts, 40.0f / 7.0f, 1e-3f) && Near(flows[4].volts, 30.0f / 7.0f, 1e-3f) && Near(flows[5].amps, 10.0f / 7.0f, 1e-3f));
		}
		// A short circuit is only held back by the source itself, and two circuits do not mind each other.
		{
			const auto sim = run({ mains, Part("short", Type::Wire, "l", "n", 0.01f),
				Part("b", Type::Source, "p", "q", 1.0f, 12.0f), Part("r", Type::Wire, "q", "p", 5.0f) });
			CHECK(Near(sim->GetWorld().GetFlows()[1].amps, 220.0f / 0.41f, 1e-2f) && Near(sim->GetWorld().GetFlows()[3].amps, 2.0f, 1e-4f));
		}
		// Wires tell the objects they are made of how full they are, whichever way it flows. Others with a
		// similar name are left alone.
		{
			WorldDesc desc;
			for (const char* name : { "wire", "wire_1", "wire_23", "wire_a", "wire_1a", "wire_", "wires", "bare", "bare_1" })
				desc.objects.push_back(Box(name, ZNVector3(), ZNVector3(1, 1, 1)));
			desc.circuit = { Part("b", Type::Source, "p", "q", 1.0f, 12.0f), Part("wire", Type::Wire, "p", "x", 1.0f), Part("bare", Type::Wire, "x", "q", 4.0f) };
			desc.circuit[1].amps = 8.0f;   // carries 2 A
			Simulation sim(desc);
			sim.AddRule(std::make_unique<CircuitRule>());
			sim.Step();
			for (size_t i = 0; i < desc.objects.size(); ++i)
				CHECK(Near(sim.GetWorld().GetObjects()[i].power, i < 3 ? 0.25f : 0.0f, 1e-5f));
		}
		run({});
	}

	void TestBreaker()
	{
		using Type = CircuitPart::Type;
		// Seconds until a 10 A breaker lets go with this much through it, or `most`.
		const auto holds = [](Simulation& sim, float most) {
			int steps = 0;
			while (steps < most * 240 && !sim.GetWorld().IsControlOn("off"))
				sim.Step(), ++steps;
			return steps / 240.0f;
		};
		const auto create = [](float amps) {
			WorldDesc desc;
			desc.circuit = { Part("mains", Type::Source, "n", "l", 0.01f, 100.0f), Part("breaker", Type::Breaker, "l", "p"),
				Part("user", Type::Wire, "p", "n", 100.0f / amps - 0.02f) };
			desc.circuit[1].control = "off";
			desc.circuit[1].amps = 10.0f;
			auto sim = std::make_unique<Simulation>(desc);
			sim->AddRule(std::make_unique<CircuitRule>());
			return sim;
		};
		CHECK(holds(*create(10.0f), 100) == 100 && holds(*create(11.5f), 100) == 100);
		// By hand: 10 s * ln(r2 / (r2 - 1)), where r2 = (amps / 12)^2.
		CHECK(Near(holds(*create(14.5f), 100), 11.55f, 0.05f) && Near(holds(*create(25.5f), 100), 2.50f, 0.03f));
		CHECK(holds(*create(60.0f), 100) < 0.01f);   // a short circuit: at once

		{
			const auto broken = create(60.0f);
			broken->GetWorld().GetCircuit()[1].trips = false;
			CHECK(holds(*broken, 30) == 30 && broken->GetWorld().GetFlows()[1].heat > 1.0f);
			broken->GetWorld().SetControl("off", true);   // still a switch
			broken->Step();
			CHECK(Near(broken->GetWorld().GetFlows()[1].amps, 0.0f, 1e-6f));
		}
		const auto sim = create(20.0f);
		World& world = sim->GetWorld();
		const float cold = holds(*sim, 100);
		CHECK(Near(cold, 4.46f, 0.05f) && world.GetFlows()[1].amps > 19.0f);
		sim->Step();
		CHECK(Near(world.GetFlows()[1].amps, 0.0f, 1e-6f) && Balanced(world));
		sim->Step(240);
		CHECK(world.GetFlows()[1].heat < 0.95f && world.IsControlOn("off"));   // cools, but stays off by itself
		world.SetControl("off", false);
		const float warm = holds(*sim, 100);
		CHECK(warm > 0.1f && warm < 0.5f * cold);   // still warm, so it lets go sooner
		sim->Reset();
		CHECK(!world.IsControlOn("off") && world.GetFlows()[1].heat == 0.0f);
	}

	void TestRay()
	{
		WorldDesc desc;
		desc.objects = { Box("far", ZNVector3(0, 0, 10), ZNVector3(4, 4, 1)), Box("near", ZNVector3(0, 0, 5), ZNVector3(1, 1, 1)),
			Box("glass", ZNVector3(0, 0, 2), ZNVector3(9, 9, 0.1f)) };
		desc.objects[0].look = desc.objects[1].look = "seen";
		desc.objects[1].pose.rotation = ZNQuaternion::FromAxisAngle({ 0, 1, 0 }, ConvertDegreesToRadians(45.0f));
		const World world(desc);
		const auto at = [&](float x) { return CastRay(world, ZNVector3(x, 0, 0), ZNVector3(0, 0, 3), 100.0f); };
		CHECK(at(0.0f) && at(0.0f)->object == 1 && Near(at(0.0f)->distance, 5.0f - std::sqrt(0.5f), 1e-3f));
		CHECK(at(0.6f) && at(0.6f)->object == 1);   // only because it is turned
		CHECK(at(1.0f) && at(1.0f)->object == 0 && Near(at(1.0f)->distance, 9.5f, 1e-3f));
		CHECK(!at(3.0f) && !CastRay(world, ZNVector3(), ZNVector3(0, 0, 1), 3.0f));
	}

	void TestElectricRoom(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "electric_room.json", desc, error));
		Simulation sim(desc);
		sim.AddRule(std::make_unique<DriveRule>());
		sim.AddRule(std::make_unique<CircuitRule>());
		sim.Step(60);
		CHECK(sim.GetWorld().Find("lamp") && Near(sim.GetWorld().Find("lamp")->power, 0.0f, 1e-6f));
		sim.GetWorld().SetControl("light", true);
		sim.Step(60);
		CHECK(sim.GetWorld().Find("lamp") && Near(sim.GetWorld().Find("lamp")->power, 1.0f, 0.01f));
		sim.GetWorld().SetControl("light", false);
		sim.Step();
		CHECK(sim.GetWorld().Find("lamp") && Near(sim.GetWorld().Find("lamp")->power, 0.0f, 1e-6f));

		// Two of the big ones are fine. A third is too much: the breaker lets go and even the lamp goes out,
		// until one is switched off and the breaker is turned on again.
		World& world = sim.GetWorld();
		const auto power = [&](const char* name) { return world.Find(name) ? world.Find(name)->power : -1.0f; };
		for (const char* control : { "light", "heater", "kettle" })
			world.SetControl(control, true);
		sim.Step(60 * 240);
		CHECK(!world.IsControlOn("breaker_off") && power("heater") > 0.9f && power("kettle") > 0.9f && power("lamp") > 0.9f);
		CHECK(Near(power("toaster"), 0.0f, 1e-6f));
		world.SetControl("toaster", true);
		sim.Step(20 * 240);
		CHECK(world.IsControlOn("breaker_off"));
		for (const char* name : { "lamp", "heater", "kettle", "toaster" })
			CHECK(Near(power(name), 0.0f, 1e-6f));
		world.SetControl("kettle", false);
		world.SetControl("breaker_off", false);
		sim.Step(60 * 240);
		CHECK(!world.IsControlOn("breaker_off") && power("lamp") > 0.9f && power("toaster") > 0.9f);

		// Along the wall there is less in every next piece, and all of a cable shows the same.
		CHECK(power("cable_kettle_1") == power("cable_kettle_2") && power("cable_kettle_1") > 0.7f);
		CHECK(power("cable_heater_1") == power("cable_heater_2") && power("cable_heater_1") < power("cable_toaster") - 0.2f);
		CHECK(Near(power("kettle_cord"), 0.0f, 1e-6f) && power("cable_lamp_3") > 0.01f && power("cable_lamp_3") < 0.02f);
		for (const ObjectDesc& object : desc.objects)   // every wire that can be seen belongs to the circuit
			if (object.look == "cable")
				CHECK(object.name == "kettle_cord" || power(object.name.c_str()) > 0.01f);

		WorldDesc other = desc;
		other.circuit[1].trips = false;
		CHECK(DifferentConditions(desc, other).size() == 1);
		other = desc;
		other.circuit[0].volts = 110.0f;
		CHECK(DifferentConditions(desc, desc).empty() && DifferentConditions(desc, other).size() == 1);
	}

	size_t PipeIndex(const World& world, const std::string& name)
	{
		for (size_t i = 0; i < world.GetPlumbing().size(); ++i)
			if (world.GetPlumbing()[i].name == name)
				return i;
		CHECK(!"no such pipe");
		return 0;
	}

	const PipeFlow& FlowOf(const World& world, const std::string& name)
	{
		return world.GetPipeFlows()[PipeIndex(world, name)];
	}

	// As much water leaves every point as flows into it. A cistern keeps some for a while.
	bool WaterBalanced(const World& world, bool drains)
	{
		std::map<std::string, float> sum;
		std::vector<std::string> kept;
		for (size_t i = 0; i < world.GetPlumbing().size(); ++i)
		{
			const PipePart& part = world.GetPlumbing()[i];
			const float liters = world.GetPipeFlows()[i].liters;
			if (part.type == PipePart::Type::Sewer)
				continue;
			if (part.type == PipePart::Type::Basin)   // keeps some of what falls in
			{
				if (drains)
					sum[part.to] += liters;
				kept.push_back(part.from);
				continue;
			}
			if (part.type != PipePart::Type::Main && !part.drain)
				sum[part.from] -= liters;
			if (part.type == PipePart::Type::Pipe && part.drain && drains)
				sum[part.from] -= liters;
			if (!part.drain && part.type != PipePart::Type::Tap && part.type != PipePart::Type::Cistern)
				sum[part.to] += liters;
			else if (drains)
				sum[part.to] += liters;
		}
		for (const PipePart& part : world.GetPlumbing())
			if (part.type == PipePart::Type::Sewer)
				sum.erase(part.from);
		for (const std::string& point : kept)
			sum.erase(point);
		return std::all_of(sum.begin(), sum.end(), [](const auto& point) { return Near(point.second, 0.0f, 1e-3f); });
	}

	void TestPlumbing()
	{
		// A main at the bottom, a tap low and one 10 m up, a toilet, and drains drawn against the flow.
		const auto world = [](const char* change = "", const char* with = "") {
			std::string text = R"({"plumbing":[
				{"name":"street","main":{"bar":3},"to":"in"},
				{"name":"feed","pipe":{"radius":0.01,"bends":2},"from":"in","to":"split","path":[[0,0,0],[10,0,0]],"look":"cold","objects":["a","b"]},
				{"name":"up","pipe":{"radius":0.01},"from":"high","to":"split","path":[[10,10,0],[10,0,0]]},
				{"name":"low_tap","tap":{"control":"low","flow":0.2},"from":"split","to":"basin","position":[10,0,0]},
				{"name":"high_tap","tap":{"control":"high","flow":0.2},"from":"high","to":"basin","position":[10,10,0]},
				{"name":"toilet","cistern":{"control":"flush","fill":0.15,"liters":6},"from":"split","to":"bowl","position":[10,0,0]},
				{"name":"waste","drain":{"radius":0.05},"from":"out","to":"basin","path":[[0,-2,0],[10,-1,0]]},
				{"name":"soil","drain":{"radius":0.05},"from":"bowl","to":"basin","path":[[10,-1,1],[10,-1,0]]},
				{"name":"canal","sewer":{},"from":"out"}]})";
			if (*change)
			{
				const size_t at = text.find(change);
				CHECK(at != std::string::npos);
				if (at != std::string::npos)
					text.replace(at, std::strlen(change), with);
			}
			return text;
		};
		WorldDesc desc;
		std::string error;
		CHECK(ParseWorld(world(), desc, error));
		if (desc.plumbing.size() != 9) return;
		CHECK(desc.plumbing[1].bends == 2 && desc.plumbing[1].objects.size() == 2 && desc.plumbing[1].look == "cold" && desc.plumbing[6].drain);

		const auto start = [&](float bar = 3.0f) {
			WorldDesc changed = desc;
			changed.plumbing[0].bar = bar;
			auto sim = std::make_unique<Simulation>(changed);
			sim->AddRule(std::make_unique<PlumbingRule>());
			return sim;
		};
		const auto flow = [](const Simulation& sim, const char* name) { return FlowOf(sim.GetWorld(), name).liters; };

		// Nothing open: nothing flows, and ten metres of water weigh about a bar.
		auto sim = start();
		sim->Step(10);
		for (const PipeFlow& f : sim->GetWorld().GetPipeFlows())
			CHECK(f.liters == 0.0f && f.speed == 0.0f && f.total == 0.0);
		CHECK(Near(FlowOf(sim->GetWorld(), "low_tap").bar, 3.0f, 1e-3f) && Near(FlowOf(sim->GetWorld(), "high_tap").bar, 3.0f - 0.981f, 1e-3f));

		// One tap. What the pipe uses up and what the tap uses up together are what the street gives.
		sim->GetWorld().SetControl("low", true);
		sim->Step(240);
		const float alone = flow(*sim, "low_tap"), left = FlowOf(sim->GetWorld(), "low_tap").bar;
		CHECK(alone > 0.15f && alone < 0.2f && Near(left, 3.0f * (alone / 0.2f) * (alone / 0.2f), 0.01f));
		const double speed = alone * 1e-3 / (3.14159265 * 1e-4), worth = 0.5 * 1000.0 * speed * speed;
		const double friction = worth * (10.0 / 0.02 * 0.316 / std::pow(speed * 0.02 / 1e-6, 0.25) + 2 * 0.9);
		CHECK(Near(left, static_cast<float>(3.0 - friction / 1e5), 0.005f));
		CHECK(Near(FlowOf(sim->GetWorld(), "feed").speed, static_cast<float>(speed), 1e-3f));
		CHECK(Near(static_cast<float>(FlowOf(sim->GetWorld(), "feed").run), static_cast<float>(speed), 0.02f));
		CHECK(Near(static_cast<float>(FlowOf(sim->GetWorld(), "street").total), alone, 1e-3f));
		CHECK(Near(flow(*sim, "waste"), -alone, 1e-5f) && flow(*sim, "soil") == 0.0f && FlowOf(sim->GetWorld(), "waste").run < 0.0);
		CHECK(WaterBalanced(sim->GetWorld(), true));

		// The one upstairs gets less, and both get less when both are open.
		sim->GetWorld().SetControl("low", false);
		sim->GetWorld().SetControl("high", true);
		sim->Step();
		const float upstairs = flow(*sim, "high_tap");
		CHECK(upstairs > 0.05f && upstairs < 0.9f * alone && Near(flow(*sim, "up"), -upstairs, 1e-4f) && flow(*sim, "low_tap") == 0.0f);
		sim->GetWorld().SetControl("low", true);
		sim->Step();
		CHECK(flow(*sim, "low_tap") < alone - 0.001f && flow(*sim, "high_tap") < upstairs - 0.001f);
		CHECK(Near(flow(*sim, "feed"), flow(*sim, "low_tap") + flow(*sim, "high_tap"), 1e-4f) && WaterBalanced(sim->GetWorld(), true));

		// Too little pressure for ten metres: nothing upstairs, and no air sucked in either.
		auto weak = start(0.8f);
		weak->GetWorld().SetControl("high", true);
		weak->GetWorld().SetControl("low", true);
		weak->Step(10);
		CHECK(flow(*weak, "high_tap") == 0.0f && flow(*weak, "low_tap") > 0.05f && FlowOf(weak->GetWorld(), "high_tap").bar < 0.0f);
		// Turning the pressure up while it runs works at once. Without weight, height does not matter.
		weak->GetWorld().GetPlumbing()[0].bar = 3.0f;
		weak->Step();
		CHECK(Near(flow(*weak, "low_tap"), flow(*sim, "low_tap"), 1e-4f) && Near(flow(*weak, "high_tap"), flow(*sim, "high_tap"), 1e-4f));
		weak->GetWorld().SetControl("low", false);
		weak->GetWorld().SetControl("high", false);
		weak->GetWorld().GetEnvironment().gravity = ZNVector3();
		weak->Step();
		CHECK(Near(FlowOf(weak->GetWorld(), "high_tap").bar, 3.0f, 1e-3f));

		// A flush: 6 l out within seconds, then back in, closing by itself.
		auto flush = start();
		flush->GetWorld().SetControl("flush", true);
		flush->Step(240);
		CHECK(flow(*flush, "soil") > 1.0f && flow(*flush, "waste") < -1.0f && FlowOf(flush->GetWorld(), "toilet").level < 0.9f);
		flush->Step(5 * 240);
		CHECK(!flush->GetWorld().IsControlOn("flush") && flow(*flush, "soil") == 0.0f && flow(*flush, "toilet") > 0.1f);
		CHECK(FlowOf(flush->GetWorld(), "toilet").level < 0.3f && WaterBalanced(flush->GetWorld(), false));
		flush->Step(120 * 240);
		CHECK(FlowOf(flush->GetWorld(), "toilet").level == 1.0f && flow(*flush, "toilet") == 0.0f && flow(*flush, "street") == 0.0f);
		const double in = FlowOf(flush->GetWorld(), "street").total, out = FlowOf(flush->GetWorld(), "waste").total;
		CHECK(in > 5.9 && in < 7.5 && Near(static_cast<float>(in), static_cast<float>(out), 0.02f));
		flush->Reset();
		CHECK(FlowOf(flush->GetWorld(), "street").total == 0.0 && FlowOf(flush->GetWorld(), "toilet").level == 1.0f);

		// Mistakes in the file.
		const char* const mistakes[][2] = {
			{ R"("main":{"bar":3},)", "" }, { R"("bar":3)", R"("bar":0)" }, { R"({"bar":3})", R"({"bar":3,"volts":1})" },
			{ R"("radius":0.01,"bends":2)", R"("bends":2)" }, { R"("bends":2)", R"("bends":-1)" }, { R"("bends":2)", R"("bends":1.5)" },
			{ R"([[0,0,0],[10,0,0]])", R"([[0,0,0]])" }, { R"([[0,0,0],[10,0,0]])", R"([[0,0,0],[0,0,0],[10,0,0]])" },
			{ R"([[0,0,0],[10,0,0]])", R"([[0,0,0],[11,0,0]])" }, { R"("to":"in"})", R"("to":"inn"})" }, { R"("to":"in"})", R"("from":"x","to":"in"})" },
			{ R"("from":"high","to":"split")", R"("from":"split","to":"split")" }, { R"("control":"low",)", "" }, { R"("flow":0.2)", R"("flow":-1)" },
			{ R"(,"position":[10,0,0])", "" }, { R"("from":"out"})", R"("from":"outt"})" }, { R"("name":"soil")", R"("name":"waste")" },
			{ R"("from":"bowl")", R"("from":"bowll")" }, { R"("sewer":{})", R"("sewer":{},"tap":{})" }, { R"("liters":6)", R"("liters":0)" },
			{ R"("name":"canal")", R"("name":"canal","look":"x")" }, { R"("from":"bowl","to":"basin","path":[[10,-1,1],[10,-1,0]])", R"("from":"bowl","to":"split","path":[[10,-1,1],[10,0,0]])" },
		};
		for (const auto& mistake : mistakes)
		{
			const bool accepted = ParseWorld(world(mistake[0], mistake[1]), desc, error);
			CHECK(!accepted && !error.empty());
			if (accepted)
				std::printf("  accepted: %s\n", mistake[1]);
		}
		CHECK(desc.plumbing.size() == 9);
	}

	void TestBasins()
	{
		// A round tub of 0.1 m2 with straight walls, a cone-like sink, and a toilet with a trap.
		const auto world = [](const char* change = "", const char* with = "") {
			std::string text = R"({"plumbing":[
				{"name":"street","main":{"bar":3},"to":"in"},
				{"name":"feed","pipe":{"radius":0.03},"from":"in","to":"split","path":[[0,0,0],[1,0,0]]},
				{"name":"tap","tap":{"control":"tap","flow":0.5},"from":"split","to":"tub_in","position":[1,0.6,0]},
				{"name":"tub","basin":{"control":"plug","outlet":0.02,"overflow":0.3,"rings":[{"height":0.4,"radii":[0.178412]}]},"from":"tub_in","to":"out","position":[1,0,0]},
				{"name":"cistern","cistern":{"control":"flush","fill":0.15,"liters":4.5},"from":"split","to":"bowl_in","position":[1,1,0]},
				{"name":"bowl","basin":{"trap":0.1,"rings":[{"height":0.01,"radii":[0.05]},{"height":0.2,"radii":[0.15]}]},"from":"bowl_in","to":"out","position":[1,0,1]},
				{"name":"waste","drain":{"radius":0.05},"from":"out","to":"end","path":[[1,-1,0],[0,-1,0]]},
				{"name":"canal","sewer":{},"from":"end"}]})";
			if (*change)
			{
				const size_t at = text.find(change);
				CHECK(at != std::string::npos);
				if (at != std::string::npos)
					text.replace(at, std::strlen(change), with);
			}
			return text;
		};
		WorldDesc desc;
		std::string error;
		CHECK(ParseWorld(world(), desc, error));
		if (desc.plumbing.size() != 8) { std::printf("  %s\n", error.c_str()); return; }
		const auto start = [&] {
			auto sim = std::make_unique<Simulation>(desc);
			sim->AddRule(std::make_unique<PlumbingRule>());
			return sim;
		};
		// Everything that came in either went out or is still there.
		const auto nothingLost = [](const World& w, float before) {
			const double in = FlowOf(w, "street").total, out = FlowOf(w, "waste").total;
			const double there = FlowOf(w, "tub").held + FlowOf(w, "bowl").held + 4.5 * FlowOf(w, "cistern").level;
			return Near(static_cast<float>(in + before), static_cast<float>(out + there), 0.02f);
		};

		auto sim = start();
		World& w = sim->GetWorld();
		sim->Step();
		const float before = FlowOf(w, "bowl").held + 4.5f;
		CHECK(Near(FlowOf(w, "bowl").depth, 0.1f, 1e-3f) && FlowOf(w, "tub").held == 0.0f && FlowOf(w, "waste").liters == 0.0f);

		// With the plug in it fills by a centimetre a litre, up to the overflow, and then as much leaves as comes.
		w.SetControl("tap", true);
		sim->Step(20 * 240);
		const PipeFlow& tub = FlowOf(w, "tub");
		const float given = static_cast<float>(FlowOf(w, "tap").total);
		CHECK(given > 8.0f && Near(tub.held, given, 0.01f) && Near(tub.depth, 0.01f * given, 1e-3f) && tub.liters == 0.0f);
		sim->Step(100 * 240);
		CHECK(tub.depth > 0.3f && tub.depth < 0.33f && Near(tub.liters, FlowOf(w, "tap").liters, 1e-3f) && nothingLost(w, before));

		// Plug out: v = sqrt(2 g h) makes the time to empty A / (0.6 a) * sqrt(2 h / g).
		w.SetControl("tap", false);
		sim->Step(60 * 240);
		CHECK(Near(tub.depth, 0.3f, 2e-3f));
		w.SetControl("plug", true);
		const float expected = 0.1f / (0.6f * 3.14159f * 0.0004f) * std::sqrt(2.0f * 0.3f / 9.81f);
		int steps = 0;
		for (; steps < 60 * 240 && tub.held > 0.0f; ++steps)
			sim->Step();
		CHECK(Near(steps / 240.0f, expected, 0.03f * expected) && nothingLost(w, before));
		// An open drain and a running tap: a little stays in.
		w.SetControl("tap", true);
		sim->Step(60 * 240);
		CHECK(tub.depth > 0.01f && tub.depth < 0.05f && Near(tub.liters, FlowOf(w, "tap").liters, 2e-3f));

		// A flush: up, then sucked out all at once, then slowly back to where it was.
		auto flush = start();
		World& f = flush->GetWorld();
		const PipeFlow& bowl = FlowOf(f, "bowl");
		flush->Step();
		const float rest = bowl.held;
		f.SetControl("flush", true);
		float highest = 0.0f, lowest = 1.0f, fastest = 0.0f;
		for (int i = 0; i < 10 * 240; ++i)
		{
			flush->Step();
			highest = (std::max)(highest, bowl.depth);
			lowest = (std::min)(lowest, bowl.depth);
			fastest = (std::max)(fastest, bowl.liters);
		}
		CHECK(highest > 0.125f && highest < 0.17f && lowest < 0.025f && fastest > 2.0f);
		flush->Step(120 * 240);
		CHECK(Near(bowl.depth, 0.1f, 5e-3f) && !bowl.sucking && FlowOf(f, "cistern").level == 1.0f && FlowOf(f, "street").liters == 0.0f);
		CHECK(nothingLost(f, rest + 4.5f));

		// Without weight nothing runs down, and too much of it never goes beyond the rim.
		auto still = start();
		still->GetWorld().GetEnvironment().gravity = ZNVector3();
		still->GetWorld().SetControl("tap", true);
		still->GetWorld().SetControl("plug", true);
		still->Step(20 * 240);
		CHECK(FlowOf(still->GetWorld(), "tub").liters == 0.0f);
		still->Step(100 * 240);
		CHECK(Near(FlowOf(still->GetWorld(), "tub").depth, 0.4f, 1e-3f) && FlowOf(still->GetWorld(), "tub").liters > 0.4f);

		PipePart::Ring ring{ 1.0f, { 1.0f, 2.0f, 3.0f, 4.0f } };
		CHECK(Near(ring.RadiusAt(0.0f), 1.0f, 1e-4f) && Near(ring.RadiusAt(1.5708f), 2.0f, 1e-3f) && Near(ring.RadiusAt(-0.7854f), 2.5f, 1e-3f));

		const char* const mistakes[][2] = {
			{ R"("outlet":0.02,)", "" }, { R"("overflow":0.3)", R"("overflow":0.4)" }, { R"("control":"plug",)", "" }, { R"("trap":0.1)", R"("trap":0.18)" },
			{ R"("trap":0.1)", R"("trap":0.1,"outlet":0.02)" }, { R"("height":0.01)", R"("height":0.3)" }, { R"([0.05])", "[]" }, { R"([0.05])", "[0.05,0.05]" },
			{ R"("rings":[{"height":0.4,"radii":[0.178412]}])", R"("rings":[])" }, { R"("from":"tub_in","to":"out")", R"("from":"tub_in","to":"nowhere")" },
			{ R"("from":"bowl_in")", R"("from":"tub_in")" }, { R"("flow":0.5)", R"("flow":0.5,"spray":[1,2,0])" }, { R"("to":"split")", R"("to":"tub_in")" },
			{ R"("from":"out","to":"end")", R"("from":"tub_in","to":"end")" },
		};
		for (const auto& mistake : mistakes)
		{
			const bool accepted = ParseWorld(world(mistake[0], mistake[1]), desc, error);
			CHECK(!accepted && !error.empty());
			if (accepted)
				std::printf("  accepted: %s\n", mistake[1]);
		}
	}

	void TestWarmWater()
	{
		const auto world = [](const std::string& from = "", const std::string& to = "") {
			std::string text = R"({"air":20,"plumbing":[
				{"name":"street","main":{"bar":3,"degrees":10},"to":"in"},
				{"name":"cold","pipe":{"radius":0.01},"from":"in","to":"split","path":[[0,1,0],[1,1,0]]},
				{"name":"feed","pipe":{"radius":0.01},"from":"split","to":"heater_in","path":[[1,1,0],[2,1,0]]},
				{"name":"heater","heater":{"watts":30000,"degrees":50,"liters":1,"radius":0.01,"control":"heater_off"},"from":"heater_in","to":"heater_out","path":[[2,1,0],[2,1,0.5]]},
				{"name":"hot","pipe":{"radius":0.01},"from":"hot_tap","to":"heater_out","path":[[12,1,0.5],[2,1,0.5]]},
				{"name":"hot_tap","tap":{"control":"hot","flow":0.15},"from":"hot_tap","to":"tub","position":[12,1,0]},
				{"name":"cold_tap","tap":{"control":"cold","flow":0.15},"from":"split","to":"tub","position":[12,1,0]},
				{"name":"more","tap":{"control":"more","flow":0.5},"from":"heater_out","to":"out","position":[2,1,0.5]},
				{"name":"tub","basin":{"control":"plug","outlet":0.02,"overflow":0.5,"rings":[{"height":0.6,"radii":[0.5]}]},"from":"tub","to":"out","position":[12,0.2,0]},
				{"name":"waste","drain":{"radius":0.02},"from":"out","to":"end","path":[[12,0,0],[13,0,0]]},
				{"name":"sewer","sewer":{},"from":"end"}]})";
			if (!from.empty())
			{
				CHECK(text.find(from) != std::string::npos);
				text.replace(text.find(from), from.size(), to);
			}
			return text;
		};
		WorldDesc desc;
		std::string error;
		CHECK(ParseWorld(world(), desc, error));
		if (!error.empty()) { std::printf("  %s\n", error.c_str()); return; }
		const auto start = [&] {
			auto sim = std::make_unique<Simulation>(desc);
			sim->AddRule(std::make_unique<PlumbingRule>());
			sim->AddRule(std::make_unique<HeatRule>());
			return sim;
		};
		constexpr float kHeat = 4186.0f;

		// Everything starts as warm as the air. Hot water has to push out what stands in the pipe first.
		auto sim = start();
		World& w = sim->GetWorld();
		sim->Step(240);
		CHECK(Near(FlowOf(w, "hot_tap").degrees, 20.0f, 1e-3f) && FlowOf(w, "heater").watts == 0.0f);
		w.SetControl("hot", true);
		sim->Step(240);
		const float flow = FlowOf(w, "hot_tap").liters;
		const float wait = 1000.0f * 3.14159f * 0.0001f * 10.0f / flow;   // the pipe's litres
		CHECK(flow > 0.05f && flow < 0.15f && FlowOf(w, "hot_tap").degrees < 21.0f);
		int steps = 240;
		for (; steps < 200 * 240 && FlowOf(w, "hot_tap").degrees < 35.0f; ++steps)
			sim->Step();
		CHECK(steps / 240.0f > wait && steps / 240.0f < 1.5f * wait + 5.0f);
		sim->Step(120 * 240);
		CHECK(Near(FlowOf(w, "heater").degrees, 50.0f, 0.05f) && FlowOf(w, "hot_tap").degrees > 49.0f && FlowOf(w, "hot_tap").degrees < 50.0f);
		CHECK(Near(FlowOf(w, "heater").watts, flow * kHeat * 40.0f, 0.01f * flow * kHeat * 40.0f));

		// The tub: all heat that went in is in the water, but for what the air took.
		const PipeFlow& tub = FlowOf(w, "tub");
		CHECK(tub.degrees > 40.0f && tub.degrees < 50.0f);

		// More than it can heat: colder, by what its power is worth. The rest is unchanged.
		w.SetControl("more", true);
		sim->Step(60 * 240);
		const float drawn = FlowOf(w, "heater").liters;
		CHECK(drawn > 0.3f && FlowOf(w, "heater").watts == 30000.0f);
		CHECK(Near(FlowOf(w, "heater").degrees, 10.0f + 30000.0f / (kHeat * drawn), 0.2f));
		w.SetControl("more", false);

		// Turned off: cold water comes through. No water: it does not run.
		w.SetControl("heater_off", true);
		sim->Step(180 * 240);
		CHECK(FlowOf(w, "heater").watts == 0.0f && FlowOf(w, "hot_tap").degrees < 11.0f);
		w.SetControl("heater_off", false);
		w.SetControl("hot", false);
		const double joules = FlowOf(w, "heater").joules;
		sim->Step(10 * 240);
		CHECK(FlowOf(w, "heater").joules == joules);

		// Mixing in the tub, with hardly any time to cool down.
		auto mix = start();
		World& m = mix->GetWorld();
		m.SetControl("hot", true);
		mix->Step(120 * 240);
		m.SetControl("plug", true);
		m.SetControl("hot", false);
		mix->Step(600 * 240);
		CHECK(FlowOf(m, "tub").held < 0.01f);
		// A pipe on its own cools to the air like exp(-t / tau).
		const PipeFlow& pipe = FlowOf(m, "hot");
		const float tau = 1000.0f * kHeat * 0.01f / (2.0f * 10.0f), before = pipe.along[50];
		mix->Step(300 * 240);
		CHECK(Near(pipe.along[50] - 20.0f, (before - 20.0f) * std::exp(-300.0f / tau), 0.05f) && before > 30.0f);
		m.SetControl("plug", false);
		m.SetControl("hot", true);
		m.SetControl("cold", true);
		double liters = 0.0, warmth = 0.0;
		for (int i = 0; i < 60 * 240; ++i)
		{
			mix->Step();
			for (const char* tap : { "hot_tap", "cold_tap" })
			{
				liters += FlowOf(m, tap).liters / 240.0;
				warmth += FlowOf(m, tap).liters / 240.0 * FlowOf(m, tap).degrees;
			}
		}
		CHECK(Near(FlowOf(m, "tub").held, static_cast<float>(liters), 0.05f));
		CHECK(Near(FlowOf(m, "tub").degrees, static_cast<float>(warmth / liters), 0.6f));

		// Another set temperature is another condition.
		WorldDesc other = desc;
		other.plumbing[3].degrees = 40.0f;
		CHECK(DifferentConditions(desc, other).size() == 1);

		const char* const mistakes[][2] = {
			{ R"("degrees":10)", R"("degrees":120)" }, { R"("watts":30000,)", "" }, { R"("control":"heater_off")", R"("bends":1)" }, { R"("liters":1,)", R"("liters":0,)" },
			{ R"(,"path":[[2,1,0],[2,1,0.5]])", "" }, { R"([[2,1,0],[2,1,0.5]])", R"([[2,1,0],[2,1,0.5]],"look":"red")" }, { R"("liters":1,)", R"("liters":1,"runs":["pump"],)" },
			{ R"([[2,1,0],[2,1,0.5]])", R"([[3,1,0],[2,1,0.5]])" }, { R"("air":20)", R"("air":-300)" },
		};
		for (const auto& mistake : mistakes)
		{
			const bool accepted = ParseWorld(world(mistake[0], mistake[1]), desc, error);
			CHECK(!accepted && !error.empty());
			if (accepted)
				std::printf("  accepted: %s\n", mistake[1]);
		}
	}

	// Hot water in the house needs the boiler and its pump, and those need electricity.
	void TestHouseBoilers(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "duplex.json", desc, error));
		if (!error.empty()) { std::printf("  %s\n", error.c_str()); return; }
		const auto start = [&] {
			auto sim = std::make_unique<Simulation>(desc);
			sim->AddRule(std::make_unique<PlumbingRule>());
			sim->AddRule(std::make_unique<CircuitRule>());
			sim->AddRule(std::make_unique<HeatRule>());
			return sim;
		};

		// Each hot tap makes one boiler run, with its pump, and gets hot. Cold ones make none run.
		auto sim = start();
		World& world = sim->GetWorld();
		std::string shower;   // the boiler of shower_1
		std::map<std::string, int> uses;
		for (const PipePart& part : desc.plumbing)
		{
			if (part.type != PipePart::Type::Tap)
				continue;
			const bool hot = part.control.ends_with("_hot");
			world.SetControl(part.control, true);
			sim->Step(hot ? 120 * 240 : 240);
			int running = 0;
			for (const char* number : { "1", "2" })
			{
				const std::string boiler = std::string("boiler_") + number;
				if (FlowOf(world, boiler).watts <= 0.0f)
					continue;
				++running;
				++uses[boiler];
				CHECK(world.Find(boiler)->power > 0.9f && world.Find(std::string("pump_") + number)->power > 0.9f);
				if (part.name == "shower_1_hot")
					shower = number;
			}
			CHECK(running == (hot ? 1 : 0));
			const bool right = !hot || FlowOf(world, part.name).degrees > 38.0f;
			CHECK(right);
			if (!right)
				std::printf("  %s: %.1f degrees, %.3f l/s\n", part.name.c_str(), FlowOf(world, part.name).degrees, FlowOf(world, part.name).liters);
			world.SetControl(part.control, false);
			sim->Step(2);
			CHECK(world.Find("boiler_1")->power < 1e-6f && world.Find("pump_2")->power < 1e-6f);
		}
		CHECK(uses["boiler_1"] == 6 && uses["boiler_2"] == 6);
		if (shower.empty()) { CHECK(false); return; }

		// Whichever of the two gets no electricity: the shower turns cold, and warm again afterwards.
		world.SetControl("shower_1_hot", true);
		for (const std::string& off : { "boiler_" + shower + "_breaker_off", "pump_" + shower + "_breaker_off", "boiler_" + shower + "_off" })
		{
			sim->Step(90 * 240);
			CHECK(FlowOf(world, "shower_1_hot").degrees > 45.0f);
			world.SetControl(off, true);
			sim->Step(90 * 240);
			CHECK(FlowOf(world, "shower_1_hot").degrees < 14.0f && FlowOf(world, "boiler_" + shower).watts == 0.0f);
			world.SetControl(off, false);
		}
		// Too little voltage does the same.
		for (CircuitPart& part : world.GetCircuit())
			if (part.type == CircuitPart::Type::Source)
				part.volts = 70.0f;
		sim->Step(90 * 240);
		CHECK(FlowOf(world, "shower_1_hot").degrees < 14.0f);
		for (CircuitPart& part : world.GetCircuit())
			if (part.type == CircuitPart::Type::Source)
				part.volts = 120.0f;

		// Everybody of the family wants hot water: not enough for all. The neighbours do not notice.
		sim->Step(90 * 240);
		CHECK(FlowOf(world, "shower_1_hot").degrees > 45.0f);
		for (const PipePart& part : desc.plumbing)
			if (part.control.ends_with("_hot"))
				world.SetControl(part.control, true);
		sim->Step(60 * 240);
		CHECK(FlowOf(world, "shower_1_hot").degrees < 35.0f && FlowOf(world, "boiler_1").watts == 28000.0f && WaterBalanced(world, false));
	}

	void TestHouseCircuit(const std::filesystem::path& resources)
	{
		using Type = CircuitPart::Type;
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "duplex.json", desc, error));
		const auto start = [&] {
			auto sim = std::make_unique<Simulation>(desc);
			sim->AddRule(std::make_unique<CircuitRule>());
			return sim;
		};
		const auto amps = [](const World& world, const std::string& name) {
			for (size_t i = 0; i < world.GetCircuit().size(); ++i)
				if (world.GetCircuit()[i].name == name)
					return std::fabs(world.GetFlows()[i].amps);
			CHECK(false);
			return -1.0f;
		};
		const auto powerOf = [](const World& world, const std::string& name) {
			const Object* object = world.Find(name);
			CHECK(object != nullptr);
			return object ? object->power : -1.0f;
		};

		// Every switch works the one thing its control is named after, and nothing else.
		auto sim = start();
		World& world = sim->GetWorld();
		std::map<std::string, int> uses;
		int wires = 0, wireObjects = 0;
		for (const Object& object : world.GetObjects())
			wireObjects += object.look == "cable";
		std::vector<std::string> loads, switches;
		for (const CircuitPart& part : world.GetCircuit())
		{
			if (part.type == Type::Load)
				loads.push_back(part.name);
			if (part.type == Type::Switch)
				switches.push_back(part.control);
			if (part.type == Type::Wire)
			{
				++wires;
				CHECK(world.Find(part.name) && world.Find(part.name)->look == "cable" && part.amps >= 20.0f);
			}
		}
		CHECK(wires == wireObjects && loads.size() == 73 && switches.size() == loads.size());
		for (const std::string& control : switches)
		{
			world.SetControl(control, true);
			sim->Step();
			int on = 0;
			for (const std::string& load : loads)
				on += powerOf(world, load) > 0.001f;
			const float power = powerOf(world, control);
			CHECK(on == 1 && power > 0.88f && power <= 1.0f);
			uses[world.Find(control)->look] += 1;
			world.SetControl(control, false);
		}
		CHECK(uses["lamp"] == 14 && uses["outlet"] == 47 && uses["appliance"] == 6 && uses["machine"] == 6);

		// All lights, and all machines on 240 V, are nothing to worry about.
		for (const CircuitPart& part : desc.circuit)
			if (part.type == Type::Switch && !part.control.starts_with("outlet"))
				world.SetControl(part.control, true);
		sim->Step(120 * 240);
		CHECK(Balanced(world));
		for (const CircuitPart& part : desc.circuit)
			CHECK(part.type != Type::Breaker || !world.IsControlOn(part.control));
		CHECK(powerOf(world, "stove_1") > 0.95f && Near(amps(world, "stove_1_breaker"), amps(world, "stove_1_breaker_b"), 1e-3f));

		// Two heaters on one circuit: only its breaker lets go, after a while.
		std::vector<std::string> together;
		for (const std::string& load : loads)
			if (load.starts_with("outlet"))
			{
				world.SetControl(load, true);
				sim->Step();
				if (amps(world, "breaker_1_3") > 8.0f && together.size() < 2)
					together.push_back(load);
				world.SetControl(load, false);
				sim->Step();
			}
		CHECK(together.size() == 2);
		if (together.size() != 2) return;
		auto two = start();
		World& hot = two->GetWorld();
		for (const std::string& name : { together[0], together[1], std::string("light_1"), std::string("light_2") })
			hot.SetControl(name, true);
		two->Step(5 * 240);
		CHECK(amps(hot, "breaker_1_3") > 23.0f && !hot.IsControlOn("breaker_1_3_off"));
		two->Step(60 * 240);
		CHECK(hot.IsControlOn("breaker_1_3_off") && amps(hot, "breaker_1_3") < 1e-6f && powerOf(hot, together[0]) < 1e-6f);
		CHECK(powerOf(hot, "light_1") > 0.9f && powerOf(hot, "light_2") > 0.9f);
		hot.SetControl(together[1], false);
		hot.SetControl("breaker_1_3_off", false);
		two->Step(60 * 240);
		CHECK(!hot.IsControlOn("breaker_1_3_off") && powerOf(hot, together[0]) > 0.9f);

		// The answer is kept while nothing changes; a new voltage counts as well.
		const float before = amps(hot, "breaker_1_3");
		for (CircuitPart& part : hot.GetCircuit())
			if (part.type == Type::Source)
				part.volts *= 0.5f;
		two->Step();
		CHECK(Near(amps(hot, "breaker_1_3"), 0.5f * before, 1e-3f) && Balanced(hot));

		// Breakers that are too large leave it to the main one, which takes both legs. The neighbours do not notice.
		auto much = start();
		World& full = much->GetWorld();
		for (CircuitPart& part : full.GetCircuit())
			if (part.name.starts_with("breaker_"))
				part.amps = 1000.0f;
		for (const std::string& load : loads)
			full.SetControl(load, load.starts_with("outlet"));
		full.SetControl("light_1", true);
		much->Step(20 * 240);
		CHECK(full.IsControlOn("main_breaker_1_off") && full.IsControlOn("main_breaker_2_off"));
		full.SetControl("main_breaker_2_off", false);
		for (const std::string& load : loads)
			full.SetControl(load, load.starts_with("light"));
		much->Step();
		int lit = 0;
		for (int i = 1; i <= 14; ++i)
			lit += powerOf(full, "light_" + std::to_string(i)) > 0.9f;
		CHECK(lit == 7 && Balanced(full));
	}

	void TestHousePlumbing(const std::filesystem::path& resources)
	{
		using Type = PipePart::Type;
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "duplex.json", desc, error));
		if (!error.empty()) std::printf("  %s\n", error.c_str());
		Simulation sim(desc);
		sim.AddRule(std::make_unique<PlumbingRule>());
		World& world = sim.GetWorld();
		std::map<std::string, int> uses;
		int taps = 0, cisterns = 0, basins = 0;
		for (const PipePart& part : world.GetPlumbing())
		{
			taps += part.type == Type::Tap;
			cisterns += part.type == Type::Cistern;
			basins += part.type == Type::Basin;
			for (const std::string& object : part.objects)
			{
				++uses[object];
				CHECK(world.Find(object));
			}
		}
		CHECK(taps == 24 && cisterns == 4 && basins == 14 && uses.size() > 300);
		CHECK(std::all_of(uses.begin(), uses.end(), [](const auto& use) { return use.second == 1; }));

		// All basins fill up and empty again; the toilets flush and are ready for the next one.
		const auto basinsAre = [&](const char* what, const auto& right) {
			for (size_t i = 0; i < world.GetPlumbing().size(); ++i)
			{
				const PipePart& part = world.GetPlumbing()[i];
				const bool good = part.type != Type::Basin || right(part, world.GetPipeFlows()[i]);
				CHECK(good);
				if (!good)
					std::printf("  %s: %s, %.3f m, %.2f l\n", what, part.name.c_str(), world.GetPipeFlows()[i].depth, world.GetPipeFlows()[i].held);
			}
		};
		const auto turn = [&](Type type, bool on) {
			for (const PipePart& part : desc.plumbing)
				if (part.type == type && !part.control.empty())
					world.SetControl(part.control, on);
		};
		sim.Step();
		basinsAre("at first", [](const PipePart& p, const PipeFlow& f) { return p.trap > 0.0f ? Near(f.depth, p.trap, 1e-3f) : f.held == 0.0f; });
		turn(Type::Tap, true);
		turn(Type::Cistern, true);
		sim.Step(12 * 240);
		basinsAre("filling", [](const PipePart& p, const PipeFlow& f) { return p.trap > 0.0f ? f.depth < 0.9f * p.trap : f.depth > 0.003f && f.depth < p.overflow; });
		sim.Step(12 * 60 * 240);
		basinsAre("full", [](const PipePart& p, const PipeFlow& f) { return p.trap > 0.0f ? Near(f.depth, p.trap, 0.01f) : f.depth > p.overflow && f.depth < p.rings.back().height && f.liters > 0.1f; });
		turn(Type::Tap, false);
		turn(Type::Basin, true);
		sim.Step(8 * 60 * 240);
		basinsAre("empty", [](const PipePart& p, const PipeFlow& f) { return p.trap > 0.0f ? Near(f.depth, p.trap, 0.01f) : f.held == 0.0f; });
		turn(Type::Basin, false);

		// Every tap alone gives a usable amount, from one main and into one sewer.
		for (const PipePart& part : desc.plumbing)
		{
			if (part.type != Type::Tap)
				continue;
			world.SetControl(part.control, true);
			sim.Step();
			const float liters = FlowOf(world, part.name).liters;
			CHECK(liters > 0.4f * part.flow && liters < part.flow && WaterBalanced(world, true));
			const float a = FlowOf(world, "main_1").liters, b = FlowOf(world, "main_2").liters;
			CHECK(Near((std::max)(a, b), liters, 1e-3f) && Near((std::min)(a, b), 0.0f, 1e-3f));
			world.SetControl(part.control, false);
		}

		// Somebody showers downstairs and the bath is turned on: the shower gets a little weaker, as the
		// pipes are wide. The neighbours do not notice.
		world.SetControl("shower_2_cold", true);
		world.SetControl("shower_1_cold", true);
		sim.Step();
		const float shower = FlowOf(world, "shower_2_cold").liters, neighbour = FlowOf(world, "shower_1_cold").liters;
		world.SetControl("bathtub_2_cold", true);
		world.SetControl("bathtub_2_hot", true);
		sim.Step();
		CHECK(FlowOf(world, "shower_2_cold").liters < shower - 0.0003f && FlowOf(world, "shower_1_cold").liters == neighbour);

		// Everything open at once.
		for (const PipePart& part : desc.plumbing)
			if (!part.control.empty())
				world.SetControl(part.control, true);
		sim.Step(240);
		CHECK(WaterBalanced(world, false));
		CHECK(FlowOf(world, "main_1").liters > 0.5f && FlowOf(world, "main_2").liters > 0.5f);

		WorldDesc other = desc;
		for (PipePart& part : other.plumbing)
			if (part.name == "main_1")
				part.bar = 1.0f;
		CHECK(DifferentConditions(desc, desc).empty() && DifferentConditions(desc, other).size() == 1);
	}

	// What the renderer shows (Transform's Euler angles) must match the simulated rotation.
	ObjectDesc Person(ZNVector3 feet)
	{
		ObjectDesc person;
		person.name = "person";
		person.shape.type = Shape::Type::Cylinder;
		person.shape.radius = 0.25f;
		person.shape.halfLength = 0.85f;
		person.pose.position = feet + ZNVector3(0.0f, 0.85f, 0.0f);
		person.walk.emplace();
		return person;
	}

	// Seen from above. Negative where they look down.
	float AreaOf(const std::vector<ZNVector3>& corners)
	{
		float area = 0.0f;
		for (size_t i = 0; i + 2 < corners.size(); i += 3)
			area += 0.5f * ZNVector3::Cross(corners[i + 1] - corners[i], corners[i + 2] - corners[i]).y;
		return area;
	}

	// How a floor plan is made: walls cut through at some height, closed where they are cut.
	void TestMeshCut()
	{
		const auto box = [](ZNVector3 low, ZNVector3 high, std::vector<ZNVector3>& out) {
			const auto at = [&](int i) { return ZNVector3(i & 1 ? high.x : low.x, i & 2 ? high.y : low.y, i & 4 ? high.z : low.z); };
			for (const auto& [a, b, c, d] : { std::array{ 0, 4, 6, 2 }, { 1, 3, 7, 5 }, { 0, 1, 5, 4 }, { 2, 6, 7, 3 }, { 0, 2, 3, 1 }, { 4, 5, 7, 6 } })
				out.insert(out.end(), { at(a), at(b), at(c), at(a), at(c), at(d) });
		};
		const auto areaAt = [](const std::vector<ZNVector3>& corners, float height, float* highest = nullptr) {
			ZNFramework::Outline edge;
			std::vector<ZNVector3> top;
			const std::vector<ZNVector3> below = ZNFramework::CutAbove(corners, height, edge);
			if (highest)
			{
				*highest = -100.0f;
				for (const ZNVector3& corner : below)
					*highest = std::max(*highest, corner.y);
			}
			ZNFramework::FillOutline(edge, height, top);
			return AreaOf(top);
		};
		std::vector<ZNVector3> wall;
		box({ 1.0f, 0.0f, 2.0f }, { 4.0f, 3.0f, 2.5f }, wall);
		float highest = 0.0f;
		CHECK(std::fabs(areaAt(wall, 1.2f, &highest) - 1.5f) < 1e-4f && highest == 1.2f);
		CHECK(areaAt(wall, 3.5f, &highest) == 0.0f && highest == 3.0f);   // all of it is below
		ZNFramework::Outline none;
		CHECK(ZNFramework::CutAbove(wall, -1.0f, none).empty() && none.empty());

		// Turned, and two that go into each other: no hole where they overlap.
		std::vector<ZNVector3> turned;
		for (const ZNVector3& corner : wall)
			turned.push_back(ZNQuaternion::FromAxisAngle(ZNVector3(0, 1, 0), 0.5f).Rotate(corner));
		CHECK(std::fabs(areaAt(turned, 1.2f) - 1.5f) < 1e-3f);
		box({ 2.0f, 0.0f, 1.0f }, { 2.5f, 3.0f, 4.0f }, wall);
		CHECK(std::fabs(areaAt(wall, 1.2f) - (1.5f + 1.5f - 0.25f)) < 1e-4f);

		// A pipe is hollow: its inner side goes around the other way.
		std::vector<ZNVector3> pipe, inner;
		box({ 0.0f, 0.0f, 0.0f }, { 2.0f, 2.0f, 2.0f }, pipe);
		box({ 0.5f, 0.0f, 0.5f }, { 1.5f, 2.0f, 1.5f }, inner);
		for (size_t i = 0; i < inner.size(); i += 3)
			pipe.insert(pipe.end(), { inner[i], inner[i + 2], inner[i + 1] });
		CHECK(std::fabs(areaAt(pipe, 1.0f) - 3.0f) < 1e-4f);
	}

	// The rooms of both buildings: each on a storey, and filled exactly.
	void TestRooms(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		for (const auto& [file, count] : { std::pair("duplex.json", 21), std::pair("clinic.json", 269) })
		{
			CHECK(LoadWorld(resources / "Worlds" / file, desc, error) && desc.rooms.size() == static_cast<size_t>(count));
			int wrong = 0;
			for (const Room& room : desc.rooms)
			{
				ZNFramework::Outline around;
				float area = 0.0f;
				for (size_t i = 0; i < room.outline.size(); ++i)
				{
					const ZNVector3 a = room.outline[i], b = room.outline[(i + 1) % room.outline.size()];
					around.push_back({ a, b });
					area += 0.5f * (a.x * b.z - b.x * a.z);
				}
				std::vector<ZNVector3> corners;
				ZNFramework::FillOutline(around, room.floor, corners);
				if (std::fabs(AreaOf(corners) - std::fabs(area)) > 0.002f * std::fabs(area) + 0.01f || room.group.empty())
				{
					std::printf("%s: %.2f m2 instead of %.2f\n", room.name.c_str(), AreaOf(corners), std::fabs(area));
					++wrong;
				}
			}
			CHECK(wrong == 0);
		}
		CHECK(ParseWorld(R"({"rooms":[{"name":"a","group":"g","floor":2,"outline":[[0,0],[1,0],[1,1]]}]})", desc, error) && desc.rooms[0].outline[2].y == 2.0f);
		CHECK(!ParseWorld(R"({"rooms":[{"name":"a","outline":[[0,0],[1,0]]}]})", desc, error));
		CHECK(!ParseWorld(R"({"rooms":[{"name":"a","outline":[[0,0],[1,0,2],[1,1]]}]})", desc, error));
	}

	// A second building, made by the same script with settings only.
	void TestClinic(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		const bool ok = LoadWorld(resources / "Worlds" / "clinic.json", desc, error);
		CHECK(ok);
		if (!ok)
		{
			std::printf("%s\n", error.c_str());
			return;
		}
		const auto amps = [](const World& world, const std::string& name) {
			for (size_t i = 0; i < world.GetCircuit().size(); ++i)
				if (world.GetCircuit()[i].name == name)
					return std::fabs(world.GetFlows()[i].amps);
			return 0.0f;
		};
		const auto count = [](const auto& parts, auto type) {
			return std::count_if(parts.begin(), parts.end(), [&](const auto& part) { return part.type == type; });
		};
		CHECK(count(desc.circuit, CircuitPart::Type::Breaker) > 300);
		CHECK(count(desc.circuit, CircuitPart::Type::Load) > 1500);
		CHECK(count(desc.plumbing, PipePart::Type::Tap) > 100);
		{
			Simulation sim(desc);
			sim.AddRule(std::make_unique<CircuitRule>());
			sim.Step();
			World& world = sim.GetWorld();
			for (const char* line : { "main_breaker_ms2_a", "main_breaker_ms2_b", "main_breaker_ms2_c" })
				CHECK(amps(world, line) < 10.0f);   // a few lights have no switch
			for (const CircuitPart& part : desc.circuit)
				if (part.type == CircuitPart::Type::Switch && part.control != desc.elevators.at(0).pump)   // only runs for seconds
					world.SetControl(part.control, true);
			sim.Step();
			// 673 A is written next to this panel in the drawings.
			for (const char* line : { "main_breaker_ms2_a", "main_breaker_ms2_b", "main_breaker_ms2_c" })
			{
				CHECK(amps(world, line) > 0.7f * 673.0f);
				CHECK(amps(world, line) < 1.05f * 673.0f);
			}
			CHECK(Balanced(world));
			int dark = 0;
			for (const CircuitPart& part : desc.circuit)
				if (part.type == CircuitPart::Type::Load && world.Find(part.name) && world.Find(part.name)->power < 0.5f && part.name != desc.elevators[0].pump)
					++dark;
			CHECK(dark == 0);
			// Two minutes: a circuit with too much on it lets go, and no main breaker does.
			sim.Step(120 * 240);
			for (const CircuitPart& part : desc.circuit)
				if (part.type == CircuitPart::Type::Breaker && part.name.starts_with("main_breaker"))
					CHECK(!world.IsControlOn(part.control));
			CHECK(world.IsControlOn("breaker_l41b_1_off"));
			CHECK(Balanced(world));
		}
		{
			Simulation sim(desc);
			sim.AddRule(std::make_unique<PlumbingRule>());
			sim.AddRule(std::make_unique<CircuitRule>());
			sim.AddRule(std::make_unique<HeatRule>());
			sim.Step(240);
			World& world = sim.GetWorld();
			CHECK(FlowOf(world, "main_1").liters == 0.0f);
			CHECK(std::fabs(FlowOf(world, "boiler_1").degrees - 50.0f) < 1.0f);   // the tank is warm before anybody needs it
			for (const PipePart& part : desc.plumbing)
				if (part.type == PipePart::Type::Tap)
					world.SetControl(part.control, true);
			sim.Step(240);
			int dry = 0;
			for (size_t i = 0; i < desc.plumbing.size(); ++i)
				if (desc.plumbing[i].type == PipePart::Type::Tap && world.GetPipeFlows()[i].liters < 0.01f)
					++dry;
			CHECK(dry == 0);
			for (const PipePart& part : desc.plumbing)
				if (part.type == PipePart::Type::Cistern)
					world.SetControl(part.control, true);
			sim.Step(5 * 240);
			CHECK(WaterBalanced(world, false));
		}
		// The drawings have no floors. Whoever walks around stands on those the script made up, on both storeys.
		for (const float height : { 0.0f, 4.572f })
		{
			for (ObjectDesc& object : desc.objects)
				if (object.walk)
					object.pose.position.y = height + 0.9f;
			Simulation sim(desc);
			sim.AddRule(std::make_unique<WalkRule>());
			sim.AddRule(std::make_unique<PhysicsRule>());
			sim.Step(240);
			const Object* person = sim.GetWorld().Find("person");
			CHECK(person && person->walk->onGround);
			CHECK(person && std::fabs(person->pose.position.y - height - 0.85f) < 0.05f);
		}
	}

	void AddWalking(Simulation& sim)
	{
		sim.AddRule(std::make_unique<WaveRule>());
		sim.AddRule(std::make_unique<VolumeRule>());
		sim.AddRule(std::make_unique<WalkRule>());
		sim.AddRule(std::make_unique<PhysicsRule>());
		sim.AddRule(std::make_unique<ReturnFallenRule>(-10.0f));
	}

	float FeetOf(const Object& person) { return person.pose.position.y - person.shape.halfLength; }

	void TestWalking()
	{
		WorldDesc desc;
		desc.objects = { Person(ZNVector3(0, 0.3f, 0)), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(40, 1, 40)),
			Box("wall", ZNVector3(5.0f, 1.0f, 0), ZNVector3(0.2f, 2, 6)), Box("light", ZNVector3(0, 0.2f, 3.0f), ZNVector3(0.4f, 0.4f, 0.4f)),
			Box("step_1", ZNVector3(-3.25f, 0.1f, 0), ZNVector3(0.5f, 0.2f, 4)), Box("step_2", ZNVector3(-3.75f, 0.2f, 0), ZNVector3(0.5f, 0.4f, 4)),
			Box("top", ZNVector3(-5.0f, 0.3f, 0), ZNVector3(2.0f, 0.6f, 4)), Box("low", ZNVector3(0, 2.2f, -3.0f), ZNVector3(2.0f, 0.2f, 2.0f)) };
		desc.objects[3].moves = true;
		desc.objects[3].density = 150.0f;
		Simulation sim(desc);
		AddWalking(sim);
		const auto person = [&]() -> Object& { return *sim.GetWorld().Find("person"); };

		sim.Step(240);
		CHECK(person().walk->onGround);
		CHECK(Near(FeetOf(person()), 0.0f, 0.03f));
		const ZNVector3 rest = person().pose.position;
		sim.Step(480);
		CHECK(Near(person().pose.position, rest, 0.001f));   // stands still

		// A second of walking and of running, after getting up to speed.
		for (const bool runs : { false, true })
		{
			sim.Reset();
			sim.Step(120);
			person().walk->wish = ZNVector3(0, 0, -1);
			person().walk->hurry = runs;
			sim.Step(120);
			const float from = person().pose.position.z;
			sim.Step(120);
			CHECK(Near(from - person().pose.position.z, 0.5f * (runs ? 4.0f : 1.6f), 0.05f));
			person().walk->wish = ZNVector3();
			sim.Step(120);
			CHECK(person().velocity.Length() < 0.02f);
		}

		// Stopped by a wall, and along it when going at an angle.
		sim.Reset();
		person().walk->wish = ZNVector3(1, 0, 0);
		sim.Step(240 * 5);
		CHECK(Near(person().pose.position.x, 4.9f - 0.25f, 0.05f));
		CHECK(person().walk->atWall);
		person().walk->wish = ZNVector3(0.7f, 0, 0.7f);
		sim.Step(240);
		CHECK(person().pose.position.z > 0.5f && person().pose.position.x < 4.7f);

		// Up the steps and down again, always near the ground.
		sim.Reset();
		person().walk->wish = ZNVector3(-1, 0, 0);
		sim.Step(240 * 3);
		CHECK(Near(person().pose.position.x, -4.6f, 0.4f));
		CHECK(Near(FeetOf(person()), 0.6f, 0.03f));
		person().walk->wish = ZNVector3(1, 0, 0);
		float highest = 0.0f;
		for (int i = 0; i < 240 * 3; ++i)
		{
			sim.Step();
			const float x = person().pose.position.x;
			const float ground = x < -4.0f ? 0.6f : x < -3.5f ? 0.4f : x < -3.0f ? 0.2f : 0.0f;
			highest = (std::max)(highest, FeetOf(person()) - ground);
		}
		CHECK(highest < 0.25f);
		CHECK(Near(FeetOf(person()), 0.0f, 0.03f));

		// A jump goes v^2 / 2g high, unless a ceiling is in the way.
		for (const bool below : { false, true })
		{
			sim.Reset();
			if (below)
				person().pose.position = ZNVector3(0, 0.87f, -3.0f);
			sim.Step(120);
			person().walk->up = true;
			sim.Step(2);
			person().walk->up = false;
			float top = 0.0f;
			for (int i = 0; i < 240; ++i)
			{
				sim.Step();
				top = (std::max)(top, FeetOf(person()));
			}
			CHECK(Near(top, below ? 2.1f - 1.7f : 9.0f / (2.0f * 9.81f), 0.05f));
			CHECK(person().walk->onGround);
		}

		// Pushes a light box away.
		sim.Reset();
		person().walk->wish = ZNVector3(0, 0, 1);
		sim.Step(240 * 4);
		CHECK(sim.GetWorld().Find("light")->pose.position.z > 3.5f || std::fabs(sim.GetWorld().Find("light")->pose.position.x) > 0.3f);

		// Off the edge of the world and back to the start.
		sim.Reset();
		person().pose.position = ZNVector3(25, 1, 0);
		sim.Step(240 * 2);
		CHECK(Near(person().pose.position, rest, 0.4f));

		// The same twice, and after a reset.
		std::vector<ZNVector3> ends;
		for (int i = 0; i < 2; ++i)
		{
			sim.Reset();
			person().walk->wish = ZNVector3(-0.6f, 0, 0.8f);
			sim.Step(600);
			ends.push_back(person().pose.position);
		}
		CHECK(ends[0] == ends[1]);

		// Sensors are no obstacle.
		desc.objects[2].solid = false;
		Simulation open(desc);
		AddWalking(open);
		open.GetWorld().Find("person")->walk->wish = ZNVector3(1, 0, 0);
		open.Step(240 * 5);
		CHECK(open.GetWorld().Find("person")->pose.position.x > 6.0f);

		// Weak gravity jumps higher.
		desc.environment.gravity = ZNVector3(0, -1.62f, 0);
		Simulation moon(desc);
		AddWalking(moon);
		moon.Step(480);
		moon.GetWorld().Find("person")->walk->up = true;
		float top = 0.0f;
		for (int i = 0; i < 480; ++i)
		{
			moon.Step();
			top = (std::max)(top, FeetOf(*moon.GetWorld().Find("person")));
		}
		CHECK(Near(top, 9.0f / (2.0f * 1.62f), 0.1f));
	}

	void TestSwimming(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "pool.json", desc, error));
		Simulation sim(desc);
		AddWalking(sim);
		const auto person = [&]() -> Object& { return *sim.GetWorld().Find("person"); };
		const auto go = [&](ZNVector3 wish, float seconds, bool up = false) {
			person().walk->wish = wish;
			person().walk->up = up;
			sim.Step(static_cast<int>(seconds * 240));
		};
		constexpr float kWater = -0.15f, kEye = 0.75f;   // above the middle of the person

		go(ZNVector3(), 1.0f);
		CHECK(person().walk->onGround && person().walk->submerged == 0.0f);

		// Down the steps: wades in the shallow part, slower than on land.
		go(ZNVector3(1, 0, 0), 4.5f);
		CHECK(person().walk->submerged > 0.3f);
		CHECK(Near(FeetOf(person()), -1.2f, 0.1f));
		CHECK(person().walk->onGround);
		CHECK(person().velocity.Length() < 1.3f && person().velocity.Length() > 0.5f);

		// On into the deep: floats with the eyes over the water, and stays there.
		go(ZNVector3(1, 0, -0.2f), 5.0f);
		go(ZNVector3(), 6.0f);
		CHECK(person().walk->submerged > 0.7f && !person().walk->onGround);
		float low = 10.0f, high = -10.0f;
		for (int i = 0; i < 480; ++i)
		{
			sim.Step();
			low = (std::min)(low, person().pose.position.y + kEye);
			high = (std::max)(high, person().pose.position.y + kEye);
		}
		CHECK(low > kWater + 0.02f && high < kWater + 0.35f);

		// Dives to the bottom, and comes up again without doing anything.
		go(ZNVector3(0, -1, 0), 4.0f);
		CHECK(Near(FeetOf(person()), -2.8f, 0.1f));
		CHECK(person().walk->submerged > 0.99f);
		go(ZNVector3(), 5.0f);
		CHECK(person().pose.position.y + kEye > kWater);

		// As fast as it is said to swim.
		person().pose.position = ZNVector3(4.5f, -1.3f, -1.5f);
		person().velocity = ZNVector3();
		go(ZNVector3(-1, -0.35f, 0), 1.0f);
		const float from = person().pose.position.x;
		go(ZNVector3(-1, -0.35f, 0), 1.0f);
		CHECK(Near(from - person().pose.position.x, 1.13f, 0.12f));

		// Out over the edge.
		sim.Reset();
		person().pose.position = ZNVector3(3.0f, -0.8f, -2.4f);
		go(ZNVector3(0, 0, -1), 2.0f);
		CHECK(person().walk->atWall && person().walk->submerged > 0.6f);
		go(ZNVector3(0, 0, -1), 2.0f, true);
		person().walk->up = false;
		go(ZNVector3(), 1.0f);
		CHECK(person().walk->onGround && Near(FeetOf(person()), 0.0f, 0.03f));
		CHECK(person().pose.position.z < -3.0f);

		// Up the steps to the board, off it, and the water moves.
		sim.Reset();
		person().pose.position = ZNVector3(9.5f, 0.87f, 0);
		go(ZNVector3(-1, 0, 0), 2.0f);
		CHECK(Near(FeetOf(person()), 1.0f, 0.05f));
		go(ZNVector3(-1, 0, 0), 1.6f);
		go(ZNVector3(), 0.7f);
		CHECK(person().walk->submerged > 0.5f);
		float wave = 0.0f;
		for (const float height : sim.GetWorld().GetSurfaces()[0].height)
			wave = (std::max)(wave, std::fabs(height));
		CHECK(wave > 0.02f && wave < 1.0f);

		// Everything stays where it can be reached.
		go(ZNVector3(), 10.0f);
		for (const Object& object : sim.GetWorld().GetObjects())
			if (object.moves || object.walk)
				CHECK(object.pose.position.y > -3.0f && object.pose.position.y < 1.5f);
	}

	void TestSoundMixer()
	{
		using namespace ZNFramework;
		constexpr size_t kFrames = 4096;
		const auto tone = [](float hertz) {
			std::vector<float> samples(kFrames);
			for (size_t i = 0; i < kFrames; ++i)
				samples[i] = 0.5f * std::sin(6.2831853f * hertz * i / ZNAudio::kSampleRate);
			return samples;
		};
		struct Loud { float left = 0.0f, right = 0.0f; };
		const auto loudness = [&](SoundMixer& mixer, size_t skipped = 0) {
			std::vector<float> out(2 * kFrames);
			mixer.Fill(out.data(), kFrames);
			Loud loud;
			for (size_t i = skipped; i < kFrames; ++i)
				loud = { std::max(loud.left, std::fabs(out[2 * i])), std::max(loud.right, std::fabs(out[2 * i + 1])) };
			return loud;
		};

		SoundMixer mixer;
		const int low = mixer.Add(tone(200.0f)), high = mixer.Add(tone(4000.0f));
		CHECK(loudness(mixer).left == 0.0f);
		// From the left, then it is over.
		mixer.Play(low, 1.0f, -1.0f, 1.0f);
		const Loud left = loudness(mixer);
		CHECK(left.left > 0.45f && left.left < 0.55f && left.right < 0.01f);
		CHECK(loudness(mixer, 200).left < 0.01f);
		// Slower: twice as long.
		mixer.Play(low, 1.0f, 0.0f, 0.5f);
		const Loud middle = loudness(mixer);
		CHECK(std::fabs(middle.left - middle.right) < 1e-4f && middle.left > 0.3f);
		CHECK(loudness(mixer).left > 0.3f);
		CHECK(loudness(mixer, 200).left < 0.01f);
		// Under water the low sound is left.
		mixer.SetMuffled(1.0f);
		mixer.Play(low, 1.0f, -1.0f, 1.0f);
		CHECK(loudness(mixer, 1000).left > 0.35f);
		mixer.Play(high, 1.0f, -1.0f, 1.0f);
		CHECK(loudness(mixer, 1000).left < 0.05f);
		// Too many, and one that is not there.
		mixer.SetMuffled(0.0f);
		for (int i = 0; i < 100; ++i)
			mixer.Play(low, 1.0f, 0.0f, 1.0f);
		mixer.Play(99, 1.0f, 0.0f, 1.0f);
		CHECK(loudness(mixer).left <= 1.0f);

		// Round and round: still there long after its end, louder and softer without a jump, then gone.
		SoundMixer round;
		const int always = round.Add(std::vector<float>(1000, 0.5f));
		round.SetLoop(always, 1.0f, -1.0f);
		std::vector<float> out(2 * kFrames);
		const auto steepest = [&] {
			round.Fill(out.data(), kFrames);
			float most = 0.0f;
			for (size_t i = 1; i < kFrames; ++i)
				most = std::max(most, std::fabs(out[2 * i] - out[2 * i - 2]));
			return most;
		};
		CHECK(steepest() < 0.001f && out[2 * kFrames - 2] > 0.45f);
		CHECK(steepest() < 0.001f && std::fabs(out[2 * kFrames - 2] - 0.5f) < 0.01f && std::fabs(out[2 * kFrames - 1]) < 0.01f);
		round.SetLoop(always, 0.0f, -1.0f);
		CHECK(steepest() < 0.001f && out[2 * kFrames - 2] < 0.01f);
		steepest();
		CHECK(out[0] < 0.001f && std::fabs(out[2 * kFrames - 2]) < 1e-6f);
		round.SetLoop(99, 1.0f, 0.0f);   // not there
		steepest();
		CHECK(std::fabs(out[0]) < 1e-6f);
	}

	void TestStyleDoors(const std::filesystem::path& resources)
	{
		using ZNFramework::StyleDoor;
		using enum ZNFramework::DrawingStyle;
		const auto door = [](float z, ZNFramework::DrawingStyle before, ZNFramework::DrawingStyle beyond) { return StyleDoor{ ZNVector3(0, 1, z), ZNVector3(1, 0, 0), 0.9f, 1.0f, before, beyond }; };
		ZNFramework::StyleDoors style;
		style.doors = { door(16, Real, Sketch), door(4, Real, Comic), door(10, Comic, Real) };   // in any order
		const ZNVector3 start(0, 1, 0);
		CHECK(style.After(Real, start, ZNVector3(0, 1, 3.9f)) == Real);
		CHECK(style.After(Real, start, ZNVector3(0, 1, 4.1f)) == Comic);
		CHECK(style.After(Comic, ZNVector3(0, 1, 4.1f), start) == Real);      // and back
		CHECK(style.After(Real, start, ZNVector3(0, 1, 12)) == Real);         // through two
		CHECK(style.After(Real, start, ZNVector3(0, 1, 18)) == Sketch);
		CHECK(style.After(Sketch, ZNVector3(0, 1, 18), start) == Real);
		CHECK(style.After(Real, start, ZNVector3(3, 1, 5)) == Real);          // past it
		CHECK(style.After(Real, start, ZNVector3(0, 6, 5)) == Real);          // over it
		CHECK(style.After(Comic, start, ZNVector3(0, 1, 5)) == Real);         // around the outside before: changes all the same
		style.doors = { StyleDoor{ ZNVector3(4, 1, 0), ZNVector3(0, 0, 1), 0.9f, 1.0f, Real, Sketch } };   // turned
		CHECK(style.After(Real, start, ZNVector3(0, 1, 5)) == Real);
		CHECK(style.After(Real, ZNVector3(5, 1, 0.5f), start) == Sketch);

		// Straight ahead leads through the doors of the scene.
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "doors.json", desc, error));
		Simulation sim(desc);
		sim.AddRule(std::make_unique<WalkRule>());
		sim.AddRule(std::make_unique<PhysicsRule>());
		Object* person = sim.GetWorld().Find("person");
		CHECK(person && person->walk);
		if (!person || !person->walk)
			return;
		person->walk->wish = ZNVector3(0, 0, 1);
		person->walk->hurry = true;
		for (int i = 0; i < 4 * 240; ++i)
			sim.Step();
		CHECK(person->pose.position.z > 17.0f && std::fabs(person->pose.position.x) < 0.05f && person->walk->onGround);
	}

	// A box to stand on, with a door, between two storeys 3 m apart.
	void TestElevator()
	{
		WorldDesc desc;
		desc.objects = { Person(ZNVector3(0, 0.02f, 0)), Box("cab", ZNVector3(0, -0.05f, 0), ZNVector3(2, 0.1f, 2)), Box("door", ZNVector3(0, 1.0f, 1.0f), ZNVector3(1, 2, 0.04f)),
			Box("landing_1", ZNVector3(0, 1.0f, 1.1f), ZNVector3(1, 2, 0.04f)), Box("landing_2", ZNVector3(0, 4.0f, 1.1f), ZNVector3(1, 2, 0.04f)),
			Box("button", ZNVector3(3, 1, 0), ZNVector3(0.1f, 0.1f, 0.1f)), Box("pump", ZNVector3(9, 1, 0), ZNVector3(1, 1, 1)), Box("lamp", ZNVector3(9, 5, 0), ZNVector3(1, 1, 1)) };
		Elevator lift;
		lift.name = "lift";
		lift.stops = { 0.0f, 3.0f };
		lift.speed = 1.0f;
		lift.cab = { "cab" };
		lift.doors = { { "door", ZNVector3(1, 0, 0), -1 }, { "landing_1", ZNVector3(1, 0, 0), 0 }, { "landing_2", ZNVector3(1, 0, 0), 1 } };
		lift.buttons = { { "button", 1 } };
		lift.pump = "pump";
		lift.supply = "lamp";
		desc.elevators = { lift };
		// The circuit is not what is tested here: the electricity is there or not.
		struct Power : Rule
		{
			bool* pump; bool* lamp;
			Power(bool* p, bool* l) : pump(p), lamp(l) {}
			void Step(World& world, float) override
			{
				world.Find("pump")->power = *pump && world.IsControlOn("pump") ? 1.0f : 0.0f;
				world.Find("lamp")->power = *lamp ? 1.0f : 0.0f;
			}
		};
		bool pump = true, lamp = true;
		const auto rules = [&](Simulation& sim) {
			sim.AddRule(std::make_unique<Power>(&pump, &lamp));
			sim.AddRule(std::make_unique<ElevatorRule>());
			sim.AddRule(std::make_unique<WalkRule>());
			sim.AddRule(std::make_unique<PhysicsRule>());
		};
		const auto ran = [&](Simulation& sim) { return sim.GetWorld().IsControlOn("pump"); };
		{
			Simulation sim(desc);
			rules(sim);
			World& world = sim.GetWorld();
			const Cab& cab = world.GetCabs()[0];
			sim.Step(240);
			CHECK(cab.stop == 0 && cab.open == 0.0f && cab.doing == Cab::Doing::Waits && !ran(sim));

			// Up, with somebody in it who never leaves the floor.
			world.SetControl("lift_call_2", true);
			sim.Step(2);
			CHECK(world.Find("button")->power == 1.0f && ran(sim));
			bool stands = true, shut = true;
			float fastest = 0.0f, hardest = 0.0f, before = 0.0f;
			int steps = 0;
			for (; steps < 10 * 240 && cab.stop != 1; ++steps)
			{
				sim.Step();
				const Object* person = world.Find("person");
				stands &= std::fabs(FeetOf(*person) - cab.height) < 0.03f && (steps < 5 || person->walk->onGround);
				shut &= cab.open == 0.0f;
				fastest = (std::max)(fastest, cab.velocity);
				if (cab.velocity > 0.05f)   // the last millimetres are too short to tell
					hardest = (std::max)(hardest, std::fabs(cab.velocity - before) * 240.0f);
				before = cab.velocity;
			}
			CHECK(stands && shut);
			CHECK(std::fabs((fastest) - (1.0f)) < 0.001f);
			CHECK(hardest < 0.6f);
			// 3 m at 1 m/s, and 2 s to start and to stop, each at half the speed.
			CHECK(std::fabs((steps / 240.0f) - (5.0f)) < 0.1f);
			CHECK(cab.height == 3.0f && !ran(sim) && world.Find("button")->power == 0.0f);
			sim.Step(3 * 240);
			CHECK(cab.open == 1.0f);
			CHECK(std::fabs((world.Find("door")->pose.position.x) - (1.0f)) < 0.001f);
			CHECK(std::fabs((world.Find("door")->pose.position.y) - (4.0f)) < 0.001f);
			CHECK(std::fabs((world.Find("landing_2")->pose.position.x) - (1.0f)) < 0.001f);
			CHECK(std::fabs((world.Find("landing_1")->pose.position.x) - (0.0f)) < 0.001f);

			// Whoever stands in the door keeps it open, and the cab waits although it is called.
			world.Find("person")->pose.position.z = 0.95f;
			world.SetControl("lift_call_1", true);
			sim.Step(10 * 240);
			CHECK(cab.open == 1.0f && cab.stop == 1);
			world.Find("person")->pose.position.z = 0.0f;
			bool pumped = false;
			for (int i = 0; i < 20 * 240 && cab.stop != 0; ++i)
			{
				sim.Step();
				pumped |= ran(sim);
			}
			CHECK(cab.stop == 0 && !pumped);   // down by its own weight
			CHECK(std::fabs((FeetOf(*world.Find("person"))) - (0.0f)) < 0.03f);
		}
		{
			// The electricity goes off halfway: it stays there, with its doors shut. Afterwards it sinks to the storey below.
			Simulation sim(desc);
			rules(sim);
			World& world = sim.GetWorld();
			const Cab& cab = world.GetCabs()[0];
			world.SetControl("lift_call_2", true);
			sim.Step(3 * 240);
			lamp = pump = false;
			sim.Step(240);
			const float height = cab.height;
			CHECK(height > 1.0f && height < 2.5f && cab.velocity == 0.0f && cab.doing == Cab::Doing::NoPower);
			CHECK(!world.IsControlOn("lift_call_2") && !ran(sim));
			sim.Step(5 * 240);
			CHECK(cab.height == height && cab.open == 0.0f);
			lamp = pump = true;
			sim.Step(8 * 240);
			CHECK(cab.stop == 0 && cab.open == 1.0f);

			// Only the pump has none: the call is given up, and the doors open again.
			pump = false;
			world.SetControl("lift_call_2", true);
			sim.Step(20 * 240);
			CHECK(cab.stop == 0 && !world.IsControlOn("lift_call_2") && !ran(sim));
			// From above it still gets down.
			pump = true;
			world.SetControl("lift_call_2", true);
			sim.Step(12 * 240);
			CHECK(cab.stop == 1);
			pump = false;
			world.SetControl("lift_call_1", true);
			sim.Step(14 * 240);
			CHECK(cab.stop == 0);
			pump = true;
			sim.Reset();
			CHECK(world.GetCabs()[0].stop == 0 && world.GetCabs()[0].height == 0.0f);
		}

		WorldDesc faster = desc;
		faster.elevators[0].speed = 2.0f;
		CHECK(DifferentConditions(desc, faster).size() == 1);

		const auto parses = [](const std::string& elevator) {
			WorldDesc read;
			std::string error;
			return ParseWorld(R"({"objects":[{"name":"a","shape":{"sphere":1}},{"name":"b","shape":{"sphere":1}},{"name":"c","shape":{"sphere":1},"moves":true}],"elevators":[)" + elevator + "]}", read, error);
		};
		const std::string door = R"("doors":[{"object":"b","slide":[1,0,0]}])";
		CHECK(parses(R"({"name":"e","stops":[0,3],"cab":["a"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0],"cab":["a"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0,3,2],"cab":["a"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[1,3],"cab":["a"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0,3],"cab":["x"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0,3],"cab":["b"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0,3],"cab":["c"],)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0,3],"cab":["a"]})"));
		CHECK(!parses(R"({"name":"e","stops":[0,3],"cab":["a"],"pump":"b",)" + door + "}"));
		CHECK(!parses(R"({"name":"e","stops":[0,3],"cab":["a"],"doors":[{"object":"b","slide":[1,0,0],"stop":3}]})"));
	}

	// From the corridor into the cab, up, and out on the other storey.
	void TestClinicElevator(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		if (!LoadWorld(resources / "Worlds" / "clinic.json", desc, error) || desc.elevators.size() != 1)
		{
			CHECK(false);
			return;
		}
		const Elevator& lift = desc.elevators[0];
		CHECK(lift.stops.size() == 2 && lift.doors.size() == 6 && lift.buttons.size() == 4);
		const auto control = [&](const std::string& load) {   // of the breaker that this hangs on
			std::string point;
			for (const CircuitPart& part : desc.circuit)
				if (part.name == load)
					point = part.from;
			for (int k = 0; k < 9; ++k)
				for (const CircuitPart& part : desc.circuit)
					if (part.to == point && part.type != CircuitPart::Type::Load)
					{
						if (part.type == CircuitPart::Type::Breaker)
							return part.control;
						point = part.from;
						break;
					}
			return std::string();
		};
		for (ObjectDesc& object : desc.objects)
			if (object.walk)
				object.pose.position = ZNVector3(9.31f, 0.9f, 1.5f);   // across a hole in a wall that once had a face too many
		// Only what is around the shaft, and what uses electricity: the rest of the building has nothing to do with it.
		std::unordered_set<std::string> keep = { lift.pump, lift.supply };
		std::erase_if(desc.objects, [&](const ObjectDesc& object) {
			if (keep.count(object.name) || object.name.starts_with("elevator_"))
				return false;
			ZNVector3 low = object.pose.position, high = low;
			if (object.shape.type == Shape::Type::Mesh)
			{
				low = ZNVector3(1e9f, 1e9f, 1e9f);
				high = ZNVector3(-1e9f, -1e9f, -1e9f);
				for (const ZNVector3& corner : *object.shape.triangles)
				{
					const ZNVector3 p = object.pose.position + object.pose.rotation.Rotate(corner);
					low = ZNVector3((std::min)(low.x, p.x), (std::min)(low.y, p.y), (std::min)(low.z, p.z));
					high = ZNVector3((std::max)(high.x, p.x), (std::max)(high.y, p.y), (std::max)(high.z, p.z));
				}
			}
			return high.x < 7.0f || low.x > 12.0f || high.z < -3.5f || low.z > 2.0f;
		});
		Simulation sim(desc);
		sim.AddRule(std::make_unique<CircuitRule>());
		sim.AddRule(std::make_unique<ElevatorRule>());
		sim.AddRule(std::make_unique<WalkRule>());
		sim.AddRule(std::make_unique<PhysicsRule>());
		World& world = sim.GetWorld();
		const Cab& cab = world.GetCabs()[0];
		const Object* lamp = world.Find(lift.supply);
		Object* person = world.Find("person");
		const auto walk = [&](float z, float seconds) {
			person->walk->wish = ZNVector3(0, 0, z);
			sim.Step(static_cast<int>(seconds * 240));
			person->walk->wish = ZNVector3();
		};
		walk(-1.0f, 3.0f);
		CHECK(person->pose.position.z < -0.1f && person->pose.position.z > -0.6f);   // the doors are shut
		CHECK(lamp->power > 0.9f);
		walk(1.0f, 0.4f);
		world.SetControl(lift.CallOf(0), true);
		sim.Step(3 * 240);
		CHECK(cab.open == 1.0f);
		walk(-1.0f, 1.2f);
		CHECK(person->pose.position.z < -0.9f && person->pose.position.z > -2.2f);
		CHECK(std::fabs((FeetOf(*person)) - (0.0f)) < 0.04f);
		world.SetControl(lift.CallOf(1), true);
		float most = 0.0f;
		bool stands = true;
		for (int i = 0; i < 30 * 240 && cab.stop != 1; ++i)
		{
			sim.Step();
			most = (std::max)(most, world.Find(lift.pump)->power);
			stands &= std::fabs(FeetOf(*person) - cab.height) < 0.04f;
		}
		CHECK(cab.stop == 1 && stands);
		CHECK(most > 0.85f && most < 1.05f);
		sim.Step(3 * 240);
		walk(1.0f, 1.5f);
		CHECK(person->pose.position.z > -0.4f);
		CHECK(std::fabs((FeetOf(*person)) - (lift.stops[1])) < 0.04f);

		// Its pump alone is switched off: down it goes, up it does not.
		sim.Step(8 * 240);
		world.SetControl(control(lift.pump), true);
		world.SetControl(lift.CallOf(0), true);
		sim.Step(16 * 240);
		CHECK(cab.stop == 0);
		world.SetControl(lift.CallOf(1), true);
		sim.Step(12 * 240);
		CHECK(cab.stop == 0 && !world.IsControlOn(lift.CallOf(1)));
		// And when all of the building has no electricity, it stops between the storeys.
		world.SetControl(control(lift.pump), false);
		world.SetControl(lift.CallOf(1), true);
		sim.Step(8 * 240);
		CHECK(cab.velocity > 0.0f);
		world.SetControl("main_breaker_ms2_off", true);
		sim.Step(2 * 240);
		CHECK(cab.stop == -1 && cab.velocity == 0.0f && cab.doing == Cab::Doing::NoPower && lamp->power < 0.01f);
	}

	// Whoever comes down beside the street corner can walk up onto it.
	void TestStepsOfStreetCorner(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "street_corner.json", desc, error));
		for (const bool fromRight : { false, true })
		{
			for (ObjectDesc& object : desc.objects)
				if (object.name == "person")
					object.pose.position = fromRight ? ZNVector3(10.5f, -0.2f, 0) : ZNVector3(0, -0.2f, -10.5f);
			Simulation sim(desc);
			AddWalking(sim);
			sim.Step(120);
			Object& person = *sim.GetWorld().Find("person");
			CHECK(Near(FeetOf(person), -1.1f, 0.03f));
			person.walk->wish = fromRight ? ZNVector3(-1, 0, 0) : ZNVector3(0, 0, 1);
			sim.Step(240 * 3);
			CHECK(FeetOf(person) > -0.3f);
		}
	}

	void TestWalkingInHouse(const std::filesystem::path& resources)
	{
		WorldDesc desc;
		std::string error;
		CHECK(LoadWorld(resources / "Worlds" / "duplex.json", desc, error));
		Simulation sim(desc);
		sim.AddRule(std::make_unique<WalkRule>());
		sim.AddRule(std::make_unique<PhysicsRule>());
		sim.AddRule(std::make_unique<ReturnFallenRule>(-3.0f));
		const auto person = [&]() -> Object& { return *sim.GetWorld().Find("person"); };
		sim.Step(240);
		CHECK(person().walk->onGround);
		CHECK(Near(FeetOf(person()), 0.02f, 0.04f));

		// Both stairs, up and down.
		for (const float side : { 1.0f, -1.0f })
		{
			person().pose.position = ZNVector3(side * 3.475f, 0.9f, side * -3.5f);
			person().velocity = person().walk->wish = ZNVector3();
			sim.Step(120);
			CHECK(person().walk->onGround);
			person().walk->wish = ZNVector3(0, 0, side);
			int steps = 0;
			while (steps < 240 * 6 && FeetOf(person()) < 3.08f)
			{
				sim.Step();
				++steps;
			}
			CHECK(Near(FeetOf(person()), 3.1f, 0.05f));
			person().walk->wish = ZNVector3(0, 0, -side);
			sim.Step(240 * 5);
			CHECK(Near(FeetOf(person()), 0.02f, 0.05f));
		}
	}

	void TestHits()
	{
		WorldDesc desc;
		desc.objects = { Ball(ZNVector3(0, 2.0f, 0), 0.25f), Box("floor", ZNVector3(0, -0.5f, 0), ZNVector3(10, 1, 10)) };
		desc.objects[0].bounce = 0.5f;
		Simulation sim(desc);
		AddPhysics(sim);
		auto rule = std::make_unique<HitRule>();
		HitRule& hits = *rule;
		sim.AddRule(std::move(rule));
		sim.Step(60);
		CHECK(hits.Take().empty());
		sim.Step(180);
		const std::vector<Contact> found = hits.Take();
		CHECK(!found.empty());
		CHECK(!found.empty() && Near(found[0].speed, std::sqrt(2.0f * 9.81f * 1.75f), 0.1f));
		CHECK(found.size() < 2 || Near(found[1].speed, 0.5f * found[0].speed, 0.2f));
		CHECK(hits.Take().empty());
		sim.Step(240);
		sim.Reset();
		CHECK(hits.Take().empty());
	}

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

	// ---- The globe. Places in metres, as doubles; what is drawn is floats around the eye.

	bool Near(const ZNFramework::Double3& a, const ZNFramework::Double3& b, double tolerance) { return (a - b).Length() <= tolerance; }

	void TestEarth()
	{
		using namespace ZNFramework;
		CHECK(Near(ToPosition({ 0.0, 90.0 }), Double3{ 0.0, kEarthRadius, 0.0 }, 1e-3));
		CHECK(Near(ToPosition({ 90.0, 0.0 }), Double3{ 0.0, 0.0, kEarthRadius }, 1e-3));
		const LongitudeLatitude seoul = { 126.978, 37.5665 }, back = ToLongitudeLatitude(ToPosition(seoul, 500.0));
		CHECK(std::fabs(back.longitude - seoul.longitude) < 1e-10 && std::fabs(back.latitude - seoul.latitude) < 1e-10);
		// Seoul to Tokyo is about 1160 km.
		const Double3 tokyo = ToPosition({ 139.6917, 35.6895 }).Normalized();
		CHECK(std::fabs(std::acos(Double3::Dot(ToPosition(seoul).Normalized(), tokyo)) * kEarthRadius - 1.16e6) < 1.0e4);

		// Squares of the map: Seoul is in 14/13970/6344, and squares side by side share their edge.
		const LongitudeLatitude low = PlaceIn({ 14, 13970, 6344 }, 0.0, 1.0), high = PlaceIn({ 14, 13970, 6344 }, 1.0, 0.0);
		CHECK(low.longitude < seoul.longitude && seoul.longitude < high.longitude && low.latitude < seoul.latitude && seoul.latitude < high.latitude);
		CHECK(std::fabs(PlaceIn({ 0, 0, 0 }, 0.0, 0.0).latitude - kMapEnd) < 1e-9);
		CHECK(PlaceIn({ 5, 7, 9 }, 1.0, 1.0).latitude == PlaceIn({ 5, 8, 10 }, 0.0, 0.0).latitude);
	}

	void TestSolarSystem()
	{
		using namespace ZNFramework;
		constexpr double kDegrees = 57.29577951308232;
		const Double3 north = EclipticNorth();
		const auto longitude = [&](const Double3& at) {
			return std::atan2(Double3::Dot(at, Double3::Cross(Double3{ 1.0, 0.0, 0.0 }, north)), at.x) * kDegrees; };
		const auto seen = [](Body body, double days) { return PositionOf(body, days) - PositionOf(Body::Earth, days); };
		const auto apart = [&](Body a, Body b, double days) {
			return std::acos(std::clamp(Double3::Dot(seen(a, days).Normalized(), seen(b, days).Normalized()), -1.0, 1.0)) * kDegrees; };

		// The example of Meeus, 12 April 1992.
		const Double3 moon = seen(Body::Moon, DaysFromUnix(703036800.0 - 69.0));
		CHECK(std::fabs(longitude(moon) - 133.1627) < 0.003);
		CHECK(std::fabs(std::asin(Double3::Dot(moon.Normalized(), north)) * kDegrees + 3.2291) < 0.005);
		CHECK(std::fabs(moon.Length() - 3.684097e8) < 3e4);
		std::printf("solar system: the Moon at %.4f %.4f, %.0f km\n", longitude(moon), std::asin(Double3::Dot(moon.Normalized(), north)) * kDegrees, moon.Length() / 1000.0);

		// Total eclipses of the sun: 21 August 2017, 8 April 2024, 2 August 2027, where they were longest.
		struct Eclipse { double unix; LongitudeLatitude place; };
		for (const Eclipse& each : { Eclipse{ 1503339932.0, { -87.7, 37.0 } }, { 1712600240.0, { -104.1, 25.3 } }, { 1817201210.0, { 33.2, 25.5 } } })
		{
			const double days = DaysFromUnix(each.unix);
			const auto left = [&](const LongitudeLatitude& place) {
				return SunLeft(TurnFromEarth(ToPosition(place), days), seen(Body::Sun, days), seen(Body::Moon, days), InfoOf(Body::Moon).radius); };
			std::printf("solar system: %.4f of the sun left in the eclipse, %.2f a little north\n", left(each.place), left({ each.place.longitude, each.place.latitude + 12.0 }));
			CHECK(left(each.place) < 0.001);
			CHECK(left({ each.place.longitude, each.place.latitude + 12.0 }) > 0.1);
		}
		// The Moon in the shadow of the Earth, 14 March 2025 at 06:59, and two weeks later not.
		const auto moonLit = [&](double days) { return SunLeft(seen(Body::Moon, days), seen(Body::Sun, days), Double3{}, kEarthRadius); };
		CHECK(moonLit(DaysFromUnix(1741935540.0)) < 0.001);
		CHECK(moonLit(DaysFromUnix(1741935540.0) + 14.0) == 1.0);

		// Jupiter close to Saturn on 21 December 2020: 0.1 degrees. Mars at its nearest on 27 August 2003.
		CHECK(apart(Body::Jupiter, Body::Saturn, DaysFromUnix(1608574800.0)) < 0.35);
		CHECK(std::fabs(seen(Body::Mars, DaysFromUnix(1061977860.0)).Length() / kAstronomicalUnit - 0.37272) < 0.0003);
		// Venus and Mercury in front of the sun: 6 June 2012 at 01:30, 0.154 degrees from its middle, and 11 November 2019.
		std::printf("solar system: Venus %.3f and Mercury %.3f degrees from the middle of the sun, Jupiter %.3f from Saturn\n",
		            apart(Body::Venus, Body::Sun, DaysFromUnix(1338946200.0)), apart(Body::Mercury, Body::Sun, DaysFromUnix(1573485600.0)),
		            apart(Body::Jupiter, Body::Saturn, DaysFromUnix(1608574800.0)));
		CHECK(std::fabs(apart(Body::Venus, Body::Sun, DaysFromUnix(1338946200.0)) - 0.154) < 0.02);
		CHECK(apart(Body::Mercury, Body::Sun, DaysFromUnix(1573485600.0)) < 0.04);
		// Saturn and Neptune met on 20 February 2026, 0.75 degrees after the equinox.
		const double met = DaysFromUnix(1771606200.0);
		CHECK(std::fabs(longitude(seen(Body::Saturn, met)) - 0.75) < 0.3 && std::fabs(longitude(seen(Body::Neptune, met)) - 0.75) < 0.1);
		// Jupiter and Uranus on 21 April 2024 at 51.8.
		CHECK(std::fabs(longitude(seen(Body::Jupiter, 8876.6)) - 51.8) < 0.3 && std::fabs(longitude(seen(Body::Uranus, 8876.6)) - 51.8) < 0.15);
		CHECK(std::fabs(PositionOf(Body::Pluto, 5673.0).Length() / kAstronomicalUnit - 32.9) < 0.2);   // when New Horizons was there

		// Axes stand straight on each other. A day on Mars; the Moon shows us the same side.
		for (uint32 i = 0; i < kBodyCount; ++i)
		{
			const BodyAxes axes = AxesOf(static_cast<Body>(i), 9000.3);
			CHECK(std::fabs(Double3::Dot(axes.x, axes.y)) < 1e-9 && Near(Double3::Cross(axes.x, axes.y), axes.z, 1e-9) && std::fabs(axes.x.Length() - 1.0) < 1e-9);
		}
		CHECK(Near(AxesOf(Body::Mars, 9000.0).x, AxesOf(Body::Mars, 9000.0 + 1.02595676).x, 1e-3));
		CHECK(Double3::Dot(AxesOf(Body::Moon, 9000.0).x, seen(Body::Moon, 9000.0).Normalized()) < -0.99);

		// Around once, and through where it is.
		const std::vector<Double3> path = OrbitOf(Body::Mars, 9000.0, 181), around = OrbitOf(Body::Moon, 9000.0, 91);
		CHECK(Near(path[90], PositionOf(Body::Mars, 9000.0), 1e3) && Near(path.front(), path.back(), 1e3));
		CHECK(Near(around[45], seen(Body::Moon, 9000.0), 1.0));
		CHECK(Near(TurnToEarth(TurnFromEarth({ 1.0, 2.0, 3.0 }, 77.7), 77.7), { 1.0, 2.0, 3.0 }, 1e-9));
	}

	// The mean of January and July in some places, 1991 to 2020 and rounded, against what is calculated from the
	// sunlight. The numbers of the climate were chosen with the first ones; the others only check them.
	void TestClimate(const std::filesystem::path& resources)
	{
		using namespace ZNFramework;
		const auto began = std::chrono::steady_clock::now();
		const GroundMap ground = GroundMap::Read(resources / "Globe" / "ground.json");
		const auto upright = std::async(std::launch::async, [&] { return ClimateYear(ground, { 0.0, 1.0 }); }).share();
		const auto dim = std::async(std::launch::async, [&] { return ClimateYear(ground, { 23.44, 0.80 }); }).share();
		const ClimateYear year(ground);
		std::printf("climate: %.2f s, %.3f degrees changed in the last year\n", std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count(), year.GetLastChange());
		CHECK(year.GetLastChange() < 0.05);

		constexpr double kJanuary = 9511.0, kMarch = 9570.0, kJuly = 9692.0, kSeptember = 9755.0;   // the middle of these in 2026
		struct Station { const char* name; LongitudeLatitude place; float height, january, july; };
		const std::vector<Station> chosen = { { "Seoul", { 127.0, 37.6 }, 86, -2, 25 }, { "Tokyo", { 139.7, 35.7 }, 25, 5, 26 }, { "Beijing", { 116.4, 39.9 }, 50, -3, 27 },
			{ "Yakutsk", { 129.7, 62.0 }, 100, -37, 20 }, { "Moscow", { 37.6, 55.8 }, 150, -6, 20 }, { "London", { -0.1, 51.5 }, 20, 6, 19 }, { "Cairo", { 31.2, 30.0 }, 70, 14, 28 },
			{ "Delhi", { 77.2, 28.6 }, 216, 14, 31 }, { "Singapore", { 103.8, 1.3 }, 15, 27, 28 }, { "Nairobi", { 36.8, -1.3 }, 1700, 19, 17 }, { "Winnipeg", { -97.1, 49.9 }, 240, -16, 20 },
			{ "Chicago", { -87.6, 41.9 }, 180, -4, 24 }, { "Manaus", { -60.0, -3.1 }, 70, 27, 27 }, { "Buenos Aires", { -58.4, -34.6 }, 25, 25, 11 }, { "Cape Town", { 18.4, -33.9 }, 40, 21, 13 },
			{ "Alice Springs", { 133.9, -23.7 }, 545, 29, 12 }, { "Sydney", { 151.2, -33.9 }, 40, 23, 13 }, { "McMurdo", { 166.7, -77.8 }, 10, -3, -26 }, { "Reykjavik", { -21.9, 64.1 }, 50, 1, 12 } };
		const std::vector<Station> others = { { "Paris", { 2.3, 48.9 }, 75, 5, 21 }, { "Madrid", { -3.7, 40.4 }, 650, 6, 26 }, { "Istanbul", { 29.0, 41.0 }, 40, 6, 24 },
			{ "Novosibirsk", { 82.9, 55.0 }, 150, -17, 19 }, { "Mumbai", { 72.9, 19.1 }, 15, 25, 28 }, { "Jakarta", { 106.8, -6.2 }, 10, 27, 28 }, { "Lima", { -77.0, -12.0 }, 30, 23, 17 },
			{ "New York", { -74.0, 40.7 }, 10, 1, 25 }, { "Vancouver", { -123.1, 49.2 }, 5, 4, 18 }, { "Anchorage", { -149.9, 61.2 }, 40, -8, 15 }, { "Dakar", { -17.4, 14.7 }, 25, 21, 27 },
			{ "Johannesburg", { 28.0, -26.1 }, 1700, 20, 10 }, { "Perth", { 115.9, -31.9 }, 20, 25, 13 }, { "Santiago", { -70.7, -33.4 }, 520, 21, 9 }, { "Oslo", { 10.7, 59.9 }, 95, -4, 18 },
			{ "Churchill", { -94.0, 58.7 }, 30, -25, 13 } };
		const auto off = [&](const std::vector<Station>& stations) {
			double squares = 0.0;
			for (const Station& station : stations)
				squares += std::pow(year.At(station.place, kJanuary).LandAt(station.height) - station.january, 2.0)
				         + std::pow(year.At(station.place, kJuly).LandAt(station.height) - station.july, 2.0);
			return std::sqrt(squares / (2.0 * stations.size()));
		};
		std::printf("climate: off by %.1f degrees, %.1f in the other cities\n", off(chosen), off(others));
		CHECK(off(chosen) < 6.2);
		CHECK(off(others) < 5.6);

		// Real: 14 degrees in all, 46 and 4 million km2 of snow, 15 and 5 of ice in the north, 3 and 18 in the south.
		const ClimateYear::Whole january = year.Sum(kJanuary), march = year.Sum(kMarch), july = year.Sum(kJuly), september = year.Sum(kSeptember);
		for (const ClimateYear::Whole& whole : { january, march, july, september })
			std::printf("climate: %.1f degrees, north %.1f, south %.1f; million km2: snow %.1f, ice north %.1f, south %.1f\n", whole.temperature, whole.north, whole.south,
			            whole.snowNorth * 1e-6, whole.iceNorth * 1e-6, whole.iceSouth * 1e-6);
		CHECK(std::fabs(0.5 * (january.temperature + july.temperature) - 14.0) < 2.0);
		CHECK(std::fabs(january.snowNorth * 1e-6 - 46.0) < 8.0);
		CHECK(july.snowNorth < 0.2 * january.snowNorth);
		CHECK(std::fabs(march.iceNorth * 1e-6 - 15.0) < 4.0);
		CHECK(std::fabs(september.iceNorth * 1e-6 - 5.0) < 3.0);
		CHECK(std::fabs(march.iceSouth * 1e-6 - 3.0) < 3.0);
		CHECK(std::fabs(september.iceSouth * 1e-6 - 18.0) < 4.0);

		// The hottest day comes weeks after the longest one (21 June), and later over the sea.
		const auto hottest = [&](const LongitudeLatitude& place, bool sea) {
			double best = 0.0;
			float most = -100.0f;
			for (double day = 0.0; day < 365.0; day += 1.0)
				if (const ClimateCell cell = year.At(place, 9496.5 + day); (sea ? cell.sea : cell.land) > most)
				{
					most = sea ? cell.sea : cell.land;
					best = day;
				}
			return best;
		};
		const double onLand = hottest({ 100.0, 50.0 }, false), atSea = hottest({ 180.0, 40.0 }, true);
		std::printf("climate: hottest %.0f days after the solstice on land, %.0f at sea\n", onLand - 171.0, atSea - 171.0);
		CHECK(onLand > 171.0 + 14.0 && onLand < 171.0 + 50.0);
		CHECK(atSea > onLand + 14.0 && atSea < 171.0 + 100.0);

		// Without a tilt there are no seasons but the little that the way around the sun makes.
		const LongitudeLatitude seoul = { 127.0, 37.6 };
		CHECK(std::fabs(upright.get().At(seoul, kJuly).land - upright.get().At(seoul, kJanuary).land) < 4.0f);
		CHECK(year.At(seoul, kJuly).land - year.At(seoul, kJanuary).land > 20.0f);
		// With much less sunlight ice comes from the poles.
		CHECK(dim.get().Sum(kJuly).temperature < 0.0);
		CHECK(dim.get().Sum(kMarch).iceNorth > 1.5 * march.iceNorth);
	}

	// Nothing in the calculation says where the wind blows to. The belts of wind and pressure that are known from
	// the real Earth have to come out by themselves.
	void TestWeather(const std::filesystem::path& resources)
	{
		using namespace ZNFramework;
		const GroundMap ground = GroundMap::Read(resources / "Globe" / "ground.json");
		const ClimateYear year(ground);
		constexpr double kJanuary = 9511.0, kJuly = 9692.0;
		constexpr int kDays = 44, kFirst = 20;   // of which the last ones are counted

		struct Run { std::vector<Weather::Mean> mean; double least = 1e9, most = 0.0; };
		const auto run = [&](double day, double turns) {
			Weather weather(ground, { turns, true });
			weather.SetClimate(year.All(day));
			Run result{ std::vector<Weather::Mean>(Weather::kDown) };
			for (int i = 1; i <= kDays; ++i)
			{
				for (double until = i * 86400.0; weather.GetSeconds() < until;)
					weather.Step();
				if (i <= kFirst)
					continue;
				result.least = std::min(result.least, weather.Energy());
				result.most = std::max(result.most, weather.Energy());
				const std::vector<Weather::Mean> now = weather.Means();
				for (uint32 j = 0; j < Weather::kDown; ++j)
				{
					for (uint32 k = 0; k < Weather::kLayers; ++k)
					{
						result.mean[j].east[k] += now[j].east[k] / (kDays - kFirst);
						result.mean[j].north[k] += now[j].north[k] / (kDays - kFirst);
					}
					result.mean[j].pressure += now[j].pressure / (kDays - kFirst);
				}
			}
			return result;
		};
		const auto began = std::chrono::steady_clock::now();
		std::future<Run> runs[] = { std::async(std::launch::async, run, kJanuary, 1.0), std::async(std::launch::async, run, kJuly, 1.0), std::async(std::launch::async, run, kJanuary, 0.25) };
		std::future<double> calm = std::async(std::launch::async, [&] {
			Weather weather(ground, { 1.0, false });
			std::vector<ClimateCell> cells = year.All(kJanuary);
			for (ClimateCell& cell : cells)
				cell.land = cell.sea = cell.air = 14.0f;
			weather.SetClimate(cells);
			while (weather.GetSeconds() < 20 * 86400.0)
				weather.Step();
			return weather.Energy();
		});
		const Run january = runs[0].get(), july = runs[1].get(), slow = runs[2].get();
		std::printf("weather: %d days three times in %.1f s\n", kDays, std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count());

		// The mean between two latitudes, and where the most is.
		constexpr uint32 kBottom = Weather::kLayers - 1;
		using Value = std::function<double(const Weather::Mean&)>;
		const Value east = [](const Weather::Mean& at) { return at.east[kBottom]; }, north = [](const Weather::Mean& at) { return at.north[kBottom]; };
		const Value high = [](const Weather::Mean& at) { return at.east[1]; }, pressure = [](const Weather::Mean& at) { return at.pressure; };
		const auto between = [](const Run& of, const Value& value, double south, double to) {
			double sum = 0.0;
			int count = 0;
			for (uint32 j = 0; j < Weather::kDown; ++j)
				if (const double latitude = Weather::LatitudeOf(j); latitude > south && latitude < to)
				{
					sum += value(of.mean[j]);
					++count;
				}
			return sum / count;
		};
		const auto most = [](const Run& of, const Value& value, double south, double to) {
			double best = -1e9, at = 0.0;
			for (uint32 j = 0; j < Weather::kDown; ++j)
				if (const double latitude = Weather::LatitudeOf(j); latitude > south && latitude < to && value(of.mean[j]) > best)
				{
					best = value(of.mean[j]);
					at = latitude;
				}
			return std::pair(at, best);
		};
		for (const auto& [name, of] : { std::pair("january", &january), std::pair("july", &july), std::pair("slow", &slow) })
		{
			const auto jet = most(*of, high, 15.0, 80.0), ridge = most(*of, pressure, 10.0, 50.0);
			std::printf("weather: %s: energy %.0f to %.0f, trades %.1f and %.1f, westerlies %.1f and %.1f, jet %.0f m/s at %.0f, high %.0f hPa at %.0f, south of it %.0f, at 55 to 65 S %.0f\n", name, of->least, of->most,
			            between(*of, east, 8, 22), between(*of, east, -22, -8), between(*of, east, 38, 55), between(*of, east, -58, -38), jet.second, jet.first, ridge.second, ridge.first,
			            between(*of, pressure, -5, 5), between(*of, pressure, -65, -55));
		}

		for (const Run* of : { &january, &july })
		{
			// It blows on and on, and never faster and faster.
			CHECK(of->least > 40.0 && of->most < 250.0);
			// Trade winds from the east, towards the equator. Further away from it wind from the west.
			CHECK(between(*of, east, 8, 22) < -0.5 && between(*of, east, -22, -8) < -0.5);
			CHECK(between(*of, east, 38, 55) > 1.0 && between(*of, east, -58, -38) > 3.0);
			// High pressure where the deserts are, low at the equator and around the Antarctic.
			CHECK(between(*of, pressure, -38, -25) > between(*of, pressure, -5, 5) + 3.0);
			CHECK(between(*of, pressure, -38, -25) > between(*of, pressure, -65, -55) + 8.0);
		}
		CHECK(between(january, north, 5, 18) < -0.5 && between(july, north, -18, -5) > 0.5);
		// The jet stream: faster in winter.
		const auto jet = most(january, high, 15.0, 80.0);
		CHECK(jet.first > 25.0 && jet.first < 50.0 && jet.second > 20.0 && jet.second < 60.0);
		CHECK(jet.second > most(july, high, 15.0, 80.0).second + 5.0);
		// On an Earth that turns slowly the air gets further before it is turned aside.
		CHECK(most(slow, high, 15.0, 80.0).first > jet.first + 4.0);

		// As warm everywhere: the little push at the start is over soon, and next to no wind is left. (Not none: it
		// gets cold more slowly with the height near the equator, and that is written in.)
		const double still = calm.get();
		std::printf("weather: energy %.1f when it is as warm everywhere\n", still);
		CHECK(still < 0.06 * january.least);

		// Lines that go with a wind that blows around the equator to the east, 10 m/s, and nowhere else to.
		std::vector<AirCell> hour(static_cast<size_t>(Weather::kAcross) * Weather::kDown);
		for (uint32 j = 0; j < Weather::kDown; ++j)
			for (uint32 i = 0; i < Weather::kAcross; ++i)
			{
				const double longitude = i * 2.0 * 3.14159265358979 / Weather::kAcross, wide = std::cos(Weather::LatitudeOf(j) * 3.14159265358979 / 180.0);
				hour[j * Weather::kAcross + i].below = { static_cast<float>(-10.0 * wide * std::sin(longitude)), 0.0f, static_cast<float>(10.0 * wide * std::cos(longitude)) };
			}
		bool isRight = true;
		for (const LongitudeLatitude place : { LongitudeLatitude{ 0.0, 0.0 }, { 179.9, 45.0 }, { -179.9, 45.0 }, { -90.0, -70.0 }, { 33.0, 12.0 } })
		{
			const Double3 at = ToPosition(place).Normalized(), expected = { -10.0 * at.z, 0.0, 10.0 * at.x };
			const ZNVector3 found = WindLines::WindAt(hour, at);
			isRight = isRight && Near({ found.x, found.y, found.z }, expected, 0.1);
		}
		CHECK(isRight);
		GlobeView view;
		view.LookAt({ 0.0, 0.0 }, 1.9e7);
		WindLines lines;
		for (int i = 0; i < 120; ++i)
			lines.Update(hour, view, 1.0 / 60.0);
		const std::vector<WindLines::Point> points = lines.GetPoints();
		CHECK(points.size() == static_cast<size_t>(WindLines::kLines) * WindLines::kPoints);
		bool onBall = true, toEast = true;
		for (size_t i = 0; i + 1 < points.size(); ++i)
		{
			onBall = onBall && std::fabs(points[i].at.Length() - 1.0) < 1e-6;
			if (i % WindLines::kPoints + 1 < WindLines::kPoints)
				toEast = toEast && Double3::Dot(Double3::Cross(points[i].at, points[i + 1].at), { 0.0, -1.0, 0.0 }) > -1e-12;
		}
		CHECK(onBall && toEast);

		// It can be stopped at any time, also before there is any weather.
		WeatherAhead ahead(year, kJanuary);
		std::vector<AirCell> none;
		CHECK(!ahead.Take(none));
	}

	void TestSpaceView()
	{
		using namespace ZNFramework;
		constexpr double kDays = 9850.0, dt = 1.0 / 60.0;
		GlobeView globe;
		globe.LookAt({ 127.0, 20.0 }, 6.0e7);
		globe.Turn(30.0, 0.0);
		SpaceView view;
		const auto fixed = [&](const Double3& of) { return TurnFromEarth(of, kDays); };
		view.Start(fixed(globe.GetEye()), fixed(globe.GetUp()), kDays);
		// The same picture as before.
		const Double3 earth = PositionOf(Body::Earth, kDays);
		CHECK(Near(view.GetEye() - earth, fixed(globe.GetEye()), 1.0));
		CHECK(Near(view.GetForward(), fixed(globe.GetForward()), 1e-9) && Near(view.GetUp(), fixed(globe.GetUp()), 1e-6));

		// Out to see everything, without a jump. Then the Sun is in the middle.
		double worstTurn = 0.0, worstStep = 0.0;
		const auto step = [&](double notches) {
			const Double3 up = view.GetUp(), eye = view.GetEye();
			const double from = view.GetDistance();
			if (notches != 0.0)
				view.Zoom(notches);
			view.Update(dt, kDays);
			worstTurn = std::max(worstTurn, (view.GetUp() - up).Length());
			worstStep = std::max(worstStep, (view.GetEye() - eye).Length() / std::max(from, view.GetDistance()));
		};
		for (int i = 0; i < 900; ++i)
			step(-0.3);
		CHECK(view.GetDistance() == SpaceView::kFarthest);
		CHECK(Near(view.GetMiddle(), {}, 1.0));
		for (int i = 0; i < 1200; ++i)
			step(0.3);
		std::printf("space view: at most %.3f turned in a frame, %.3f of the distance\n", worstTurn, worstStep);
		CHECK(worstTurn < 0.05 && worstStep < 0.25);
		CHECK(view.IsBackAtEarth() && view.GetDistance() < 7.0e7);

		// To Saturn and back. It comes into the middle and stays there.
		view.GoTo(Body::Saturn, 4.0e8, kDays);
		worstTurn = 0.0;
		bool wasFar = false;
		for (int i = 0; i < 900; ++i)
		{
			step(0.0);
			wasFar = wasFar || view.GetDistance() > 1.0e11;
			CHECK(!view.IsBackAtEarth());
		}
		std::printf("space view: at most %.3f turned in a frame of a flight\n", worstTurn);
		CHECK(wasFar && worstTurn < 0.05);
		CHECK(!view.IsFlying() && Near(view.GetMiddle(), PositionOf(Body::Saturn, kDays), 1.0) && std::fabs(view.GetDistance() / 4.0e8 - 1.0) < 1e-9);
		view.Zoom(100.0);
		for (int i = 0; i < 600; ++i)
			step(0.0);
		CHECK(view.GetDistance() > InfoOf(Body::Saturn).radius);
		view.GoTo(Body::Earth, SpaceView::kBackAt * 0.9, kDays);
		for (int i = 0; i < 900; ++i)
			step(0.0);
		CHECK(view.IsBackAtEarth());
	}

	void TestSun()
	{
		using namespace ZNFramework;
		const auto below = [](double unix) { return ToLongitudeLatitude(SunDirection(DaysFromUnix(unix))); };
		// Equinox on 20 March 2026 at 14:46 UTC, solstices on 21 June at 08:25 and 21 December at 20:50.
		CHECK(std::fabs(below(1774017960.0).latitude) < 0.02);
		CHECK(std::fabs(below(1782030300.0).latitude - 23.44) < 0.01);
		CHECK(std::fabs(below(1797886200.0).latitude + 23.44) < 0.01);
		// At noon in Greenwich it is about there: up to 16 minutes early or late over the year.
		double most = 0.0;
		for (int day = 0; day < 365; ++day)
			most = std::max(most, std::fabs(below(1767268800.0 + day * 86400.0).longitude));
		CHECK(most > 3.9 && most < 4.2);
		// Later the sun is further west.
		CHECK(below(1767268800.0 + 3600.0).longitude < below(1767268800.0).longitude - 14.9);
	}

	void TestGlobeView()
	{
		using namespace ZNFramework;
		GlobeView view;
		view.LookAt({ 127.0, 37.5 }, 1.0e6);
		CHECK(std::fabs(view.GetAltitude() - 1.0e6) < 1.0);
		Double3 ground;
		CHECK(view.FindGround(0.5, 0.5, ground) && Near(ground, ToPosition({ 127.0, 37.5 }), 0.01));
		CHECK(view.FindGround(0.7, 0.5, ground) && ToLongitudeLatitude(ground).longitude > 127.5);   // east is right
		CHECK(view.FindGround(0.5, 0.3, ground) && ToLongitudeLatitude(ground).latitude > 38.0);     // north is up

		// What was grabbed stays below the mouse, also slanted and turned, and close to the ground.
		std::mt19937 random(7);
		std::uniform_real_distribution<double> place(0.25, 0.75), turn(-180.0, 180.0), slant(0.0, 50.0), where(-70.0, 70.0), far(2.4, 6.9);
		int slipped = 0;   // happens when it is dragged along the horizon
		for (int i = 0; i < 300; ++i)
		{
			GlobeView hand;
			hand.LookAt({ turn(random), where(random) }, std::pow(10.0, far(random)));
			hand.Turn(turn(random), slant(random));
			const double x = place(random), y = place(random), toX = place(random), toY = place(random);
			Double3 before, after;
			if (!hand.FindGround(x, y, before) || !hand.FindGround(toX, toY, after))
				continue;
			hand.Grab(x, y);
			for (int step = 1; step <= 10; ++step)
				hand.Drag(x + (toX - x) * step / 10.0, y + (toY - y) * step / 10.0);
			if (hand.FindGround(toX, toY, after))
				slipped += (after - before).Length() > 1e-3 * hand.GetDistance();
		}
		CHECK(slipped <= 2);

		// The same for the wheel.
		view.LookAt({ 127.0, 37.5 }, 1.0e6);
		view.FindGround(0.7, 0.3, ground);
		view.Zoom(12.0, 0.7, 0.3);
		for (int i = 0; i < 200; ++i)
			view.Update(1.0 / 60.0);
		Double3 now;
		CHECK(view.FindGround(0.7, 0.3, now) && Near(ground, now, 100.0));
		CHECK(std::fabs(view.GetDistance() - 1.0e6 * std::pow(0.8, 12.0)) < 1.0);

		view.FlyTo({ -74.0, 40.7 }, 5.0e4);
		for (int i = 0; i < 1200; ++i)
			view.Update(1.0 / 60.0);
		CHECK(Near(ToPosition(view.GetPlace()), ToPosition({ -74.0, 40.7 }), 1.0) && std::fabs(view.GetDistance() - 5.0e4) < 1.0);
	}

	// Moves the eye a little, puts the ground on the screen the way the graphics card does, in floats, and
	// compares with doubles. In pixels of a screen 1080 high.
	void TestGlobeIsSteady()
	{
		using namespace ZNFramework;
		std::mt19937 random(3);
		std::uniform_real_distribution<double> step(-0.01, 0.01);
		const double pixels = 1080.0 / (2.0 * GlobeView().GetHalfHeight());
		for (const double distance : { 200.0, 2000.0, 1.0e5, 1.0e7 })
		{
			GlobeView view;
			view.LookAt({ 126.978, 37.5665 }, distance);
			view.Turn(20.0, 45.0);
			double worst = 0.0, worstInFloats = 0.0;
			size_t most = 0;
			for (int i = 0; i < 20; ++i)
			{
				view.Move(step(random), step(random));
				const ZNVector3 right = view.GetRight().ToFloat(), up = view.GetUp().ToFloat(), forward = view.GetForward().ToFloat();
				const std::vector<TileKey> patches = SelectPatches(view, 1080.0);
				most = std::max(most, patches.size());
				for (const TileKey& key : patches)
				{
					const PatchShape shape = MakePatch(key);
					const ZNVector3 offset = (shape.middle - view.GetEye()).ToFloat();
					for (size_t p = 0; p < shape.points.size(); p += 7)
					{
						const Double3 exact = shape.middle + Double3{ shape.points[p].position.x, shape.points[p].position.y, shape.points[p].position.z } - view.GetEye();
						const double depth = Double3::Dot(exact, view.GetForward());
						const double x = Double3::Dot(exact, view.GetRight()) / depth, y = Double3::Dot(exact, view.GetUp()) / depth;
						if (depth <= 0.0 || std::fabs(x) > view.GetHalfWidth() || std::fabs(y) > view.GetHalfHeight())
							continue;
						const ZNVector3 seen = offset + shape.points[p].position;
						worst = std::max(worst, pixels * std::fabs(ZNVector3::Dot(seen, right) / ZNVector3::Dot(seen, forward) - x));
						worst = std::max(worst, pixels * std::fabs(ZNVector3::Dot(seen, up) / ZNVector3::Dot(seen, forward) - y));
						// The ordinary way: places in floats, minus the eye in floats.
						const ZNVector3 plain = (shape.middle + exact - (shape.middle - view.GetEye())).ToFloat() - view.GetEye().ToFloat();
						worstInFloats = std::max(worstInFloats, pixels * std::fabs(ZNVector3::Dot(plain, right) / ZNVector3::Dot(plain, forward) - x));
					}
				}
			}
			std::printf("globe: %.0f m away: off by %.4f pixels (in floats all the way %.2f), %zu patches\n", distance, worst, worstInFloats, most);
			CHECK(worst < 0.05);
			CHECK(most > 4 && most < 400);
		}
	}

	void TestTileSources()
	{
		using namespace ZNFramework;
		// Everything, and a triangle with finer ones.
		const std::vector<TileSource> sources = {
			{ "all", {}, 14 }, { "some", {}, 18, 15, { { { 10.0, 10.0 }, { 14.0, 10.0 }, { 10.0, 14.0 } } } } };
		const auto at = [&](double longitude, double latitude, uint32 zoom) {
			double x, y;
			return SourceOf(sources, TileAt({ longitude, latitude }, zoom, x, y)).address; };
		CHECK(at(11.0, 11.0, 17) == "some" && at(11.0, 11.0, 15) == "some");
		CHECK(at(11.0, 11.0, 14) == "all" && at(13.0, 13.0, 17) == "all" && at(9.0, 11.0, 17) == "all" && at(-11.0, -11.0, 17) == "all");
		// Across the edge: a square of the coarsest zoom is not shared by two.
		for (double longitude = 11.9; longitude < 12.1; longitude += 0.0007)
		{
			double x, y;
			const TileKey fine = TileAt({ longitude, 12.0 }, 18, x, y);
			CHECK(&SourceOf(sources, fine) == &SourceOf(sources, fine.Above(15)));
		}
	}

	void TestGlobePatches()
	{
		using namespace ZNFramework;
		// Everything seen is covered, by one patch only.
		std::mt19937 random(11);
		std::uniform_real_distribution<double> screen(0.0, 1.0), turn(-180.0, 180.0), where(-60.0, 60.0), far(2.4, 7.7), slant(0.0, 75.0);
		int missing = 0, twice = 0, looked = 0;
		for (int i = 0; i < 60; ++i)
		{
			GlobeView view;
			view.LookAt({ turn(random), where(random) }, std::pow(10.0, far(random)));
			view.Turn(turn(random), slant(random));
			const std::vector<TileKey> patches = SelectPatches(view, 1080.0);
			for (int j = 0; j < 40; ++j)
			{
				Double3 ground;
				if (!view.FindGround(screen(random), screen(random), ground))
					continue;
				const LongitudeLatitude place = ToLongitudeLatitude(ground);
				if (std::fabs(place.latitude) > 85.0)
					continue;
				int found = 0;
				for (const TileKey& key : patches)
				{
					const LongitudeLatitude low = PlaceIn(key, 0.0, 1.0), high = PlaceIn(key, 1.0, 0.0);
					found += place.longitude >= low.longitude && place.longitude < high.longitude && place.latitude >= low.latitude && place.latitude < high.latitude;
				}
				++looked;
				missing += found == 0;
				twice += found > 1;
			}
		}
		CHECK(looked > 1000 && missing == 0 && twice == 0);

		// All corners of a patch are on the ground, and its rim is below.
		const PatchShape shape = MakePatch({ 14, 13970, 6344 });
		for (const PatchShape::Point& point : shape.points)
		{
			const double height = (shape.middle + Double3{ point.position.x, point.position.y, point.position.z }).Length() - kEarthRadius;
			CHECK(std::fabs(height) < 0.01 || (height < -10.0 && height > -100.0));
		}
	}

	// Hills that are easy to calculate, as if they came from a server: only up to one zoom.
	class MadeUpHeights final : public ZNFramework::Heights
	{
	public:
		explicit MadeUpHeights(uint32 finest) : finest(finest) {}
		static double At(const ZNFramework::LongitudeLatitude& place)
		{
			if (place.longitude < 0.0)   // a sea, 100 to 4100 m deep
				return -2100.0 + 2000.0 * std::sin(place.longitude * 6.0) * std::cos(place.latitude * 5.0);
			return 1500.0 + 1500.0 * std::sin(place.longitude * 6.0) * std::cos(place.latitude * 5.0);
		}
		// As the real ones: the finest do not know how deep the sea is.
		static double AtLand(const ZNFramework::LongitudeLatitude& place) { return std::max(At(place), 0.0); }
		const ZNFramework::HeightTile* FindBest(const ZNFramework::TileKey& tile) override
		{
			using namespace ZNFramework;
			TileKey key = tile;
			while (key.zoom > finest)
				key = key.Parent();
			std::unique_ptr<HeightTile>& made = tiles[key];
			if (!made)
			{
				made = std::make_unique<HeightTile>(HeightTile{ key, {} });
				for (uint32 i = 0; i < HeightTile::kSize * HeightTile::kSize; ++i)
					made->values.push_back(static_cast<float>((key.zoom > kSeaZoom ? AtLand : At)(PlaceIn(key, (i % HeightTile::kSize + 0.5) / HeightTile::kSize, (i / HeightTile::kSize + 0.5) / HeightTile::kSize))));
			}
			return made.get();
		}
	private:
		uint32 finest;
		std::map<ZNFramework::TileKey, std::unique_ptr<ZNFramework::HeightTile>> tiles;
	};

	void TestHeights()
	{
		using namespace ZNFramework;
		// Sea level is 128, 0, 0 in this encoding.
		std::vector<uint8> pixels(HeightTile::kSize * HeightTile::kSize * 4, 0);
		pixels[0] = 128; pixels[1] = 100; pixels[2] = 128;   // 100.5 m
		pixels[4] = 127; pixels[5] = 156;                    // -100 m
		const HeightTile read = ReadHeights({ 0, 0, 0 }, pixels);
		CHECK(read.values[0] == 100.5f && read.values[1] == -100.0f && read.values[2] == -32768.0f);

		double x = 0.0, y = 0.0;
		const TileKey seoul = TileAt({ 126.978, 37.5665 }, 14, x, y);
		const LongitudeLatitude back = PlaceIn(seoul, x, y);
		CHECK(std::fabs(back.longitude - 126.978) < 1e-9 && std::fabs(back.latitude - 37.5665) < 1e-9);

		// Points of a patch are where the hills are, also with the heights of a larger square, and the
		// normals are as steep as the ground.
		MadeUpHeights hills(11);
		const TileKey key = seoul.Parent();
		const PatchShape shape = MakePatch(key, hills.FindBest(key));
		double worst = 0.0, worstNormal = 0.0;
		for (const PatchShape::Point& point : shape.points)
		{
			const Double3 position = shape.middle + Double3{ point.position.x, point.position.y, point.position.z };
			const LongitudeLatitude place = PlaceIn(key, point.u, point.v);
			if (position.Length() - kEarthRadius < point.height - 1.0)   // the rim
				continue;
			worst = std::max(worst, std::fabs(position.Length() - kEarthRadius - MadeUpHeights::At(place)));
			const double metres = 111195.0, small = 1e-4;
			const double east = (MadeUpHeights::At({ place.longitude + small, place.latitude }) - MadeUpHeights::At(place)) / (small * metres * std::cos(place.latitude * 0.0174533));
			const double north = (MadeUpHeights::At({ place.longitude, place.latitude + small }) - MadeUpHeights::At(place)) / (small * metres);
			const Double3 normal = { point.normal.x, point.normal.y, point.normal.z };
			worstNormal = std::max(worstNormal, std::fabs(Double3::Dot(normal, position.Normalized()) - 1.0 / std::sqrt(1.0 + east * east + north * north)));
		}
		std::printf("globe: hills are off by at most %.2f m, their slope by %.4f\n", worst, worstNormal);
		CHECK(worst < 1.0 && worstNormal < 0.01);

		// Two patches side by side, whose heights come from different squares, meet.
		const PatchShape west = MakePatch({ 13, 7 * 4 + 3, 3000 }, hills.FindBest({ 13, 7 * 4 + 3, 3000 })), east = MakePatch({ 13, 8 * 4, 3000 }, hills.FindBest({ 13, 8 * 4, 3000 }));
		double gap = 0.0;
		for (const PatchShape::Point& a : west.points)
			for (const PatchShape::Point& b : east.points)
				if (a.u == 1.0f && b.u == 0.0f && a.v == b.v)
				{
					const Double3 between = west.middle + Double3{ a.position.x, a.position.y, a.position.z } - east.middle - Double3{ b.position.x, b.position.y, b.position.z };
					if (between.Length() < 200.0)   // not the rim of one with the edge of the other
						gap = std::max(gap, between.Length());
				}
		CHECK(gap < 0.5);

		// The eye never goes into a hill, however it is moved.
		std::mt19937 random(5);
		std::uniform_real_distribution<double> step(-1.0, 1.0);
		GlobeView view;
		view.SetHeights(&hills);
		view.LookAt({ 127.0, 37.5 }, 3000.0);
		double lowest = 1e9;
		for (int i = 0; i < 3000; ++i)
		{
			view.Turn(step(random) * 10.0, step(random) * 20.0);
			view.Move(step(random) * 0.3, step(random) * 0.3);
			view.Zoom(step(random));
			view.Update(1.0 / 60.0);
			lowest = std::min(lowest, view.GetAltitude() - hills.Surface(ToLongitudeLatitude(view.GetEye()), 12));
		}
		CHECK(lowest > 15.0);
		// Standing still it looks at the ground itself.
		view.LookAt({ 127.3, 37.5 }, 3000.0);
		for (int i = 0; i < 300; ++i)
			view.Update(1.0 / 60.0);
		CHECK(std::fabs(view.GetGroundHeight() - MadeUpHeights::At({ 127.3, 37.5 })) < 1.0);
	}

	void TestDiving()
	{
		using namespace ZNFramework;
		MadeUpHeights sea(11);
		GlobeView view;
		view.SetHeights(&sea);
		view.LookAt({ -20.0, 10.0 }, 1000.0);
		view.Turn(30.0, 20.0);
		for (int i = 0; i < 120; ++i)
			view.Update(1.0 / 60.0);

		// Down to the bottom and up again, without a jump of the eye or of where it looks.
		constexpr double dt = 1.0 / 60.0;
		double worstTurn = 0.0, atSurface = 0.0, worstJump = 0.0, lowest = 0.0, least = 1e9;
		int steps = 0;
		const auto step = [&](double notches) {
			const Double3 eye = view.GetEye(), forward = view.GetForward();
			const double before = view.GetAltitude();
			view.Zoom(notches);
			view.Update(dt);
			const double after = view.GetAltitude();
			worstTurn = std::max(worstTurn, (view.GetForward() - forward).Length());
			worstJump = std::max(worstJump, (view.GetEye() - eye).Length() / (std::fabs(before) + 10.0));
			if (std::fabs(after) < 1.0)
				atSurface = std::max(atSurface, std::fabs(after - before) / dt);
			lowest = std::min(lowest, after);
			least = std::min(least, view.GetClearance());
			++steps;
		};
		while (steps < 3000 && view.GetAltitude() > -500.0)
			step(0.15);
		CHECK(view.IsDiving() && view.GetAltitude() <= -500.0);
		std::printf("globe: under water after %.1f s, through the surface at %.1f m/s\n", steps * dt, atSurface);
		CHECK(atSurface > 0.5 && atSurface < 6.0);
		for (int i = 0; i < 600; ++i)
			step(0.2);
		CHECK(least > 4.99 && least < 5.5);   // on the bottom
		CHECK(std::fabs(lowest - MadeUpHeights::At(ToLongitudeLatitude(view.GetEye()))) < 10.0);
		view.Turn(0.0, 80.0);                 // and look up
		CHECK(Double3::Dot(view.GetForward(), view.GetEye().Normalized()) > 0.5);
		for (steps = 0; steps < 3000 && view.IsDiving();)
			step(-0.2);
		CHECK(!view.IsDiving() && view.GetAltitude() > 350.0);
		std::printf("globe: at most %.3f of its height in a frame, and %.3f turned\n", worstJump, worstTurn);
		CHECK(worstJump < 0.12 && worstTurn < 0.08);

		// Along the bottom, up and down with it.
		view.LookAt({ -20.0, 10.0 }, 250.0);
		for (int i = 0; i < 1200; ++i)
		{
			view.Zoom(0.2);
			view.Move(0.0, 0.05);
			view.Update(dt);
		}
		CHECK(view.IsDiving() && view.GetClearance() > 4.99);

		// From down there to another place.
		view.FlyTo({ 30.0, 40.0 }, 1.0e5);
		for (int i = 0; i < 2400; ++i)
			view.Update(dt);
		CHECK(!view.IsDiving() && Near(ToPosition(view.GetPlace()), ToPosition({ 30.0, 40.0 }), 1.0));

		// Not where there is land.
		view.LookAt({ 30.0, 40.0 }, 250.0);
		for (int i = 0; i < 300; ++i)
		{
			view.Zoom(0.2);
			view.Update(dt);
		}
		CHECK(!view.IsDiving());

		// No closer to land than the pictures are good for, but still down into the sea, and up again from
		// there to land.
		view.SetNearestToLand([](const LongitudeLatitude& place) { return place.longitude < 32.0 ? 3000.0 : 400.0; });
		view.LookAt({ 30.0, 40.0 }, 1.0e5);
		view.Zoom(100.0);
		for (int i = 0; i < 300; ++i)
			view.Update(dt);
		CHECK(std::fabs(view.GetDistance() / 3000.0 - 1.0) < 1e-3);
		view.FlyTo({ 30.0, 40.0 }, 500.0);
		for (int i = 0; i < 600; ++i)
			view.Update(dt);
		CHECK(std::fabs(view.GetDistance() / 3000.0 - 1.0) < 1e-3);
		// Where there are better pictures, closer, and higher again on the way back.
		view.FlyTo({ 35.0, 40.0 }, 500.0);
		for (int i = 0; i < 600; ++i)
			view.Update(dt);
		CHECK(std::fabs(view.GetDistance() / 500.0 - 1.0) < 1e-3);
		view.FlyTo({ 30.0, 40.0 }, 500.0);
		for (int i = 0; i < 600; ++i)
			view.Update(dt);
		CHECK(std::fabs(view.GetDistance() / 3000.0 - 1.0) < 1e-3);
		view.LookAt({ -20.0, 10.0 }, 1.0e5);
		for (int i = 0; i < 1200 && !view.IsDiving(); ++i)
		{
			view.Zoom(0.2);
			view.Update(dt);
		}
		CHECK(view.IsDiving());
		view.SetNearestToLand({});

		// The bottom instead of the flat sea.
		const TileKey key = { 12, 1800, 1900 };
		const PatchShape flat = MakePatch(key, sea.FindBest(key)), bottom = MakePatch(key, sea.FindBest(key), true, sea.FindBest(key.Above(kSeaZoom)));
		CHECK(std::fabs(flat.middle.Length() - kEarthRadius) < 0.01);
		CHECK(std::fabs(bottom.middle.Length() - kEarthRadius - MadeUpHeights::At(PlaceIn(key, 0.5, 0.5))) < 1.0);
	}
}

// Tests [Resources folder] [part]: without a part, everything runs. The parts do not depend on
// each other, so they can run at the same time.
int main(int argc, char** argv)
{
	const std::filesystem::path resources = argc > 1 ? argv[1] : "Resources";
	const std::string part = argc > 2 ? argv[2] : "";

	if (part.empty() || part == "basics")
	{
		TestFreeFall();
		TestFrameRateIndependent();
		TestClock();
		TestBlend();
		TestReset();
		TestSoundMixer();
		TestBounce();
		TestFastBallHitsThinWall();
		TestRolling();
		TestSameStartSameResult();
		TestOthersMayChangeTheWorld();
		TestDrive();
		TestFlipper();
		TestReturnFallen();
		TestContacts();
		TestKick();
		TestOneWay();
		TestRamp();
		TestPortal();
		TestVolumeGravity();
		TestBuoyancy();
		TestDrag();
		TestTouch();
		TestElevator();
		TestStyleDoors(resources);
		TestComparison();
		TestCircuit();
		TestBreaker();
		TestRay();
		TestElectricRoom(resources);
		TestPlumbing();
		TestBasins();
		TestRulesRunInOrder();
		TestWorldFile(resources);
		TestMeshFile(resources);
		TestQuaternion();
		TestMeshCut();
	}
	if (part.empty() || part == "house")
	{
		TestHousePlumbing(resources);
		TestHouseCircuit(resources);
		TestWarmWater();
		TestHouseBoilers(resources);
	}
	if (part.empty() || part == "globe")
	{
		TestEarth();
		TestSun();
		TestSolarSystem();
		TestSpaceView();
		TestClimate(resources);
		TestWeather(resources);
		TestTileSources();
		TestGlobeView();
		TestGlobeIsSteady();
		TestGlobePatches();
		TestHeights();
		TestDiving();
	}
	if (part.empty() || part == "walk")
	{
		TestWalking();
		TestSwimming(resources);
		TestStepsOfStreetCorner(resources);
		TestWalkingInHouse(resources);
		TestHits();
	}
	if (part.empty() || part == "clinic")
	{
		TestRooms(resources);
		TestClinic(resources);
		TestClinicElevator(resources);
	}
	if (part.empty() || part == "waves")
		TestWaves();
	if (part.empty() || part == "volumes")
		TestVolumeWorld(resources);
	if (part.empty() || part == "pinball")
		TestPinball(resources);

	std::printf("%d checks, %d failed\n", checks, failures);
	return failures || !checks ? 1 : 0;
}
