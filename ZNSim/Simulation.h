#pragma once
#include "Rule.h"
#include "World.h"
#include <cstdint>
#include <memory>
#include <vector>

namespace ZNSim
{
	// Owns a world and its time. Time moves in fixed steps, whatever the frame rate is, so the same
	// start and the same number of steps always give the same result.
	class Simulation
	{
	public:
		static constexpr double kStepSeconds = 1.0 / 240.0;

		explicit Simulation(WorldDesc desc);

		// Rules run in the order they were added.
		void AddRule(std::unique_ptr<Rule> rule);

		// --- With a window: call every frame with the real time that passed ---
		void  Advance(double realSeconds);
		void  Play()                 { playing = true; }
		void  Pause()                { playing = false; }
		bool  IsPlaying() const      { return playing; }
		void  SetSpeed(double value) { speed = value > 0.0 ? value : 0.0; }
		double GetSpeed() const      { return speed; }

		// How far the current moment is between the last two steps, 0..1.
		float GetBlend() const;
		Pose  GetBlendedPose(const Object& object) const;

		// --- Headless, or stepping by hand (works while paused) ---
		void Step(int count = 1);

		// Back to the initial placement at time zero. Play/pause and speed stay as they are.
		void Reset();

		World&       GetWorld()       { return world; }
		const World& GetWorld() const { return world; }

		// The initial placement. Changes to it take effect at the next Reset().
		WorldDesc&       GetInitial()       { return initial; }
		const WorldDesc& GetInitial() const { return initial; }

		uint64_t GetStepCount() const { return stepCount; }
		double   GetTime() const      { return static_cast<double>(stepCount) * kStepSeconds; }

	private:
		void StepOnce();

		WorldDesc                          initial;
		World                              world;
		std::vector<std::unique_ptr<Rule>> rules;
		uint64_t stepCount = 0;
		double   pending   = 0.0;    // real time not yet turned into steps
		double   speed     = 1.0;
		bool     playing   = true;
	};
}
