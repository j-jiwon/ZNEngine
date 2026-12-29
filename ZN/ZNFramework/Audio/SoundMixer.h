#pragma once
#include "ZNAudio.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <mutex>

namespace ZNFramework
{
	// Mixes the sounds itself, for platforms that only take finished samples. Sounds the same as the XAudio2 one.
	class SoundMixer
	{
	public:
		static constexpr size_t kVoices = 24;

		int Add(std::vector<float> samples)
		{
			const std::lock_guard guard(lock);
			sounds.push_back(std::move(samples));
			return static_cast<int>(sounds.size()) - 1;
		}

		void Play(int sound, float volume, float pan, float pitch)
		{
			const std::lock_guard guard(lock);
			if (sound < 0 || sound >= static_cast<int>(sounds.size()) || sounds[sound].empty())
				return;
			for (Voice& voice : voices)
			{
				if (voice.samples)
					continue;
				// Equally loud wherever it is.
				constexpr float kQuarter = 0.785398f;
				const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * kQuarter, loud = std::clamp(volume, 0.0f, 1.0f);
				voice = { &sounds[sound], 0.0, std::clamp(pitch, 0.1f, 8.0f), { loud * std::cos(angle), loud * std::sin(angle) } };
				return;
			}
			// All busy: one more would not be heard among them.
		}

		// Only the low part of a sound is left under water. At kClear the filter lets nearly everything through.
		void SetMuffled(float amount)
		{
			constexpr float kClear = ZNAudio::kSampleRate / 6.0f, kUnderWater = 450.0f, kPi = 3.1415927f;
			const float hertz = kClear * std::pow(kUnderWater / kClear, std::clamp(amount, 0.0f, 1.0f));
			const std::lock_guard guard(lock);
			opening = std::min(1.0f, 2.0f * std::sin(kPi * hertz / ZNAudio::kSampleRate));
		}

		// Left and right in turn. Called by the sound device, on a thread of its own.
		void Fill(float* out, size_t frames)
		{
			const std::lock_guard guard(lock);
			std::fill_n(out, 2 * frames, 0.0f);
			for (Voice& voice : voices)
				for (size_t i = 0; i < frames && voice.samples; ++i)
				{
					const size_t at = static_cast<size_t>(voice.at), next = std::min(at + 1, voice.samples->size() - 1);
					const float share = static_cast<float>(voice.at - at), sample = (*voice.samples)[at] * (1.0f - share) + (*voice.samples)[next] * share;
					out[2 * i] += sample * voice.sides[0];
					out[2 * i + 1] += sample * voice.sides[1];
					voice.at += voice.pitch;
					if (voice.at >= static_cast<double>(voice.samples->size()))
						voice.samples = nullptr;
				}
			for (size_t i = 0; i < 2 * frames; ++i)
			{
				Filter& filter = filters[i % 2];
				filter.low += opening * filter.band;
				filter.band += opening * (out[i] - filter.low - filter.band);
				out[i] = std::clamp(filter.low, -1.0f, 1.0f);
			}
		}

	private:
		struct Voice { const std::vector<float>* samples = nullptr; double at = 0.0; float pitch = 1.0f; float sides[2] = {}; };
		struct Filter { float low = 0.0f, band = 0.0f; };

		std::mutex                     lock;
		std::deque<std::vector<float>> sounds;   // stay where they are when there are more
		std::array<Voice, kVoices>     voices;
		Filter                         filters[2];
		float                          opening = 1.0f;
	};
}
