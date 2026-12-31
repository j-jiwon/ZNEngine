#pragma once
#include <vector>

namespace ZNFramework
{
	// Plays short sounds, many at once. Without a sound device it is simply silent.
	class ZNAudio
	{
	public:
		static constexpr int kSampleRate = 44100;

		virtual ~ZNAudio() = default;

		// One channel, -1..1. The number is for Play().
		virtual int  AddSound(std::vector<float> samples) = 0;
		// Volume 0..1, pan -1 (left) to 1 (right), pitch 2 is twice as fast and an octave higher.
		virtual void Play(int sound, float volume, float pan = 0.0f, float pitch = 1.0f) = 0;
		// Round and round at this volume, until it is 0. For sounds whose end goes on at their start.
		virtual void SetLoop(int sound, float volume, float pan = 0.0f) = 0;
		// 0 is clear, 1 is heard from under water. Also changes what is already playing.
		virtual void SetMuffled(float amount) = 0;
	};

	namespace Platform
	{
		ZNAudio* CreateAudio();
	}
}
