#include "WalkRule.h"
#include "ZNFramework/Simulation/ShapeMath.h"
#include "ZNFramework/Simulation/World.h"
#include <algorithm>
#include <cmath>

using namespace ZNSim;

namespace
{
	constexpr float kDensity = 850.0f;     // kg/m3. Lighter than a body is, for the arms and legs that keep the head out
	constexpr float kSwimsFrom = 0.6f;     // up to the chest in water
	constexpr float kClimbSpeed = 2.2f;    // out of the water, over the edge

	struct Around
	{
		ZNVector3 gravity;
		float     density = 0.0f;     // of what surrounds the person, averaged from head to foot
		float     viscosity = 0.0f;
		float     submerged = 0.0f;
	};

	Around LookAround(const World& world, const Object& person)
	{
		constexpr int kPieces = 12;
		const float height = 2.0f * person.shape.halfLength, half = 0.5f * height / kPieces;
		Around around;
		for (int i = 0; i < kPieces; ++i)
		{
			const ZNVector3 middle = person.pose.position + ZNVector3(0.0f, (2 * i + 1 - kPieces) * half, 0.0f);
			ZNVector3 gravity = world.GetEnvironment().gravity;
			float density = 0.0f, viscosity = 0.0f, wet = 0.0f;
			for (size_t v = 0; v < world.GetVolumes().size(); ++v)
			{
				const Volume& volume = world.GetVolumes()[v];
				if (!volume.on)
					continue;
				const float distance = Distance(volume, world.GetSurfaces()[v], middle);
				const float part = std::clamp(0.5f - 0.5f * distance / half, 0.0f, 1.0f);   // gradually, else they would jitter
				if (volume.gravity)   gravity   += (*volume.gravity - gravity) * part;
				if (volume.density)   density   += (*volume.density - density) * part;
				if (volume.viscosity) viscosity += (*volume.viscosity - viscosity) * part;
				if (volume.density && *volume.density > 100.0f)
					wet = (std::max)(wet, part);
			}
			around.gravity += gravity * (1.0f / kPieces);
			around.density += density / kPieces;
			around.viscosity += viscosity / kPieces;
			around.submerged += wet / kPieces;
		}
		return around;
	}

	// Closes this part of what is left within a step, the same for any length of steps.
	float Part(float perSecond, float dt) { return 1.0f - std::exp(-perSecond * dt); }
}

void WalkRule::Step(World& world, float dt)
{
	for (Object& object : world.GetObjects())
	{
		if (!object.walk)
			continue;
		Walk& walk = *object.walk;
		const Around around = LookAround(world, object);
		walk.submerged = around.submerged;

		ZNVector3 wish = walk.wish;
		if (const float length = wish.Length(); length > 1.0f)
			wish = wish * (1.0f / length);
		// Sideways it keeps trying at full speed, else it would never get up a step. Falls and jumps end where they end.
		ZNVector3& velocity = walk.trying;
		velocity.y = object.velocity.y;
		const bool swims = walk.submerged > kSwimsFrom;
		const float sticky = 1.0f / (1.0f + 0.05f * around.viscosity);   // slime holds on

		// Out of the water: up along the edge for as long as they are at it, then over it.
		walk.climbs = walk.up && walk.atWall && walk.submerged < 1.0f && (swims || walk.climbs);
		if (walk.climbs)
		{
			velocity = ZNVector3(wish.x * walk.speed, kClimbSpeed * sticky, wish.z * walk.speed);
			continue;
		}

		const ZNVector3 weight = around.gravity * (1.0f - around.density / kDensity);
		if (swims)
		{
			if (walk.up)
				wish.y = (std::min)(1.0f, wish.y + 1.0f);
			const ZNVector3 wanted = wish * (walk.swimSpeed * (walk.hurry ? 1.6f : 1.0f) * sticky);
			velocity += weight * dt;
			velocity += (wanted - velocity) * Part(3.0f / sticky, dt);
			continue;
		}

		// On foot. Water up to the knees slows down.
		const float pace = (walk.hurry ? walk.runSpeed : walk.speed) * (1.0f - 0.7f * walk.submerged) * sticky;
		const ZNVector3 wanted = ZNVector3(wish.x * pace, 0.0f, wish.z * pace) + (walk.onGround ? walk.groundVelocity : ZNVector3());
		const float grip = Part(walk.onGround ? 14.0f : 2.0f, dt);
		velocity.x += (wanted.x - velocity.x) * grip;
		velocity.z += (wanted.z - velocity.z) * grip;
		if (walk.onGround)
			velocity.y = walk.groundVelocity.y + (walk.up ? walk.jumpSpeed * sticky : 0.0f);
		velocity.y += weight.y * dt;
		velocity.y -= velocity.y * Part(3.0f * walk.submerged / sticky, dt);
	}
}
