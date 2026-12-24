// Headless checks for ZNSim. Links ZNSim only: if this builds, the world needs no renderer.
//   ZNSimTests.exe [Resources folder]
#include "ZNSim/GravityRule.h"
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
			&& std::memcmp(&a.velocity, &b.velocity, sizeof(ZNVector3)) == 0;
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
		desc.objects = { ball, fixed };
		return desc;
	}

	void AddGravity(Simulation& sim) { sim.AddRule(std::make_unique<GravityRule>()); }

	void TestFreeFall()
	{
		Simulation sim(BallAt(10.0f));
		AddGravity(sim);
		sim.Step(240);

		const Object* ball = sim.GetWorld().Find("ball");
		CHECK(sim.GetTime() == 1.0);
		CHECK(Near(ball->pose.position, ZNVector3(1.0f, 10.0f - 0.5f * 9.81f, 0.0f), 0.001f));
		CHECK(Near(ball->velocity.y, -9.81f, 0.001f));
		CHECK(sim.GetWorld().Find("fixed")->pose.position == ZNVector3(0.0f, 0.0f, 0.0f));
		CHECK(sim.GetWorld().Find("nobody") == nullptr);
	}

	// The frame rate must not change the outcome: same number of steps, identical state.
	void TestFrameRateIndependent()
	{
		const double frames[][3] = { { 1.0 / 60, 1.0 / 60, 1.0 / 60 }, { 1.0 / 1000, 1.0 / 37, 0.09 }, { 0.0, 0.0001, 0.05 } };
		for (const auto& frame : frames)
		{
			Simulation windowed(BallAt(10.0f));
			AddGravity(windowed);
			for (int i = 0; i < 300; ++i)
				windowed.Advance(frame[i % 3]);

			Simulation headless(BallAt(10.0f));
			AddGravity(headless);
			headless.Step(static_cast<int>(windowed.GetStepCount()));

			CHECK(windowed.GetStepCount() > 100);
			CHECK(Same(*windowed.GetWorld().Find("ball"), *headless.GetWorld().Find("ball")));
		}
	}

	void TestClock()
	{
		Simulation sim(BallAt(10.0f));
		AddGravity(sim);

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
		AddGravity(sim);
		sim.Advance(Simulation::kStepSeconds * 1.5);
		const Object* ball = sim.GetWorld().Find("ball");
		CHECK(sim.GetStepCount() == 1);
		CHECK(Near(sim.GetBlend(), 0.5f, 0.001f));
		CHECK(Near(sim.GetBlendedPose(*ball).position, (ball->previousPose.position + ball->pose.position) * 0.5f, 1e-5f));
	}

	void TestReset()
	{
		Simulation sim(BallAt(10.0f));
		AddGravity(sim);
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
		CHECK(Near(sim.GetWorld().Find("ball")->pose.position.y, 10.0f - 0.5f * 1.62f, 0.001f));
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
		CHECK(desc.objects.size() == 8);
		CHECK(!desc.objects.empty() && desc.objects[0].name == "ball" && desc.objects[0].moves);

		CHECK(ParseWorld(R"({"objects":[{"name":"b","shape":{"box":[2,4,6]},"velocity":[1,2,3],
			"rotation":{"axis":[0,0,2],"degrees":90}}]})", desc, error));
		CHECK(desc.objects[0].shape.halfExtents == ZNVector3(1.0f, 2.0f, 3.0f));
		CHECK(desc.objects[0].velocity == ZNVector3(1.0f, 2.0f, 3.0f));
		CHECK(!desc.objects[0].moves);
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
	TestRulesRunInOrder();
	TestWorldFile(argc > 1 ? argv[1] : "Resources");
	TestQuaternion();

	std::printf("%d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
