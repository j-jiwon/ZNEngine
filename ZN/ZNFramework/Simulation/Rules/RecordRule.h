#pragma once
#include "ZNFramework/Simulation/Rule.h"
#include "ZNFramework/Simulation/World.h"
#include <optional>
#include <string>
#include <vector>

namespace ZNSim
{
	// Writes down where everything that moves was, from the start on, kSampleSteps apart. Add it last.
	class RecordRule : public Rule
	{
	public:
		static constexpr int kSampleSteps = 4;

		struct Sample
		{
			ZNVector3 position;
			ZNVector3 velocity;
		};
		struct Track
		{
			std::string         object;
			std::vector<Sample> samples;   // the first one is the start
		};

		void Begin(World& world) override;
		void Step(World& world, float dt) override;

		const std::vector<Track>& GetTracks() const { return tracks; }   // in the order of the objects
		static double SecondsAt(size_t sample);

	private:
		void Write(const World& world);

		std::vector<Track> tracks;
		int                steps = 0;
	};

	// The first sample in which two tracks are further apart than this, if there is one.
	std::optional<size_t> FirstApart(const RecordRule::Track& a, const RecordRule::Track& b, float distance);

	// One line for each condition that is not the same in both: gravity, volumes, and what objects
	// are made of. Placement and shapes are not looked at.
	std::vector<std::string> DifferentConditions(const WorldDesc& a, const WorldDesc& b);
}
