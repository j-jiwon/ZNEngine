#include "Sounds.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <random>

using namespace ZNFramework;

namespace
{
    constexpr float kTurn = 6.2831853f;

    struct Tone
    {
        float hertz, strength, fades;   // seconds until about a third is left
        float bends = 1.0f;             // times the pitch at the end
    };
    struct Noise
    {
        float strength, fades;
        float dull = 0.0f;              // 0 hisses, towards 1 it rumbles
    };

    // As loud as the others, without a click at either end.
    std::vector<float> Finish(std::vector<float> samples)
    {
        float peak = 1e-6f;
        for (const float sample : samples)
            peak = (std::max)(peak, std::fabs(sample));
        const float in = 0.0008f * ZNAudio::kSampleRate, out = 0.01f * ZNAudio::kSampleRate;
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] *= 0.8f / peak * (std::min)({ 1.0f, i / in, (samples.size() - 1 - i) / out });
        return samples;
    }

    std::vector<float> Mix(std::initializer_list<Tone> tones, Noise noise)
    {
        float longest = noise.fades;
        for (const Tone& tone : tones)
            longest = (std::max)(longest, tone.fades);
        const float seconds = 6.0f * longest;
        std::vector<float> samples(static_cast<size_t>(seconds * ZNAudio::kSampleRate));

        for (const Tone& tone : tones)
        {
            float phase = 0.0f;
            for (size_t i = 0; i < samples.size(); ++i)
            {
                const float t = static_cast<float>(i) / ZNAudio::kSampleRate;
                phase += kTurn * tone.hertz * std::pow(tone.bends, (std::min)(1.0f, t / (2.0f * tone.fades))) / ZNAudio::kSampleRate;
                samples[i] += tone.strength * std::sin(phase) * std::exp(-t / tone.fades);
            }
        }
        std::mt19937 random(7);
        float smooth = 0.0f;
        for (size_t i = 0; i < samples.size(); ++i)
        {
            const float hiss = static_cast<float>(random()) / 2147483648.0f - 1.0f;
            smooth += (hiss - smooth) * (1.0f - noise.dull);
            samples[i] += noise.strength * smooth * std::exp(-static_cast<float>(i) / ZNAudio::kSampleRate / noise.fades);
        }
        return Finish(std::move(samples));
    }

    // A step on dry snow: many grains that break and rub, first below the heel and then below the toes.
    std::vector<float> Crunch()
    {
        constexpr float kSeconds = 0.36f;
        std::vector<float> samples(static_cast<size_t>(kSeconds * ZNAudio::kSampleRate));
        std::mt19937 random(11);
        const auto any = [&](float from, float to) { return from + (to - from) * (static_cast<float>(random()) / 4294967296.0f); };
        const auto pressed = [](float t) { return std::exp(-std::pow((t - 0.07f) / 0.045f, 2.0f)) + 0.8f * std::exp(-std::pow((t - 0.20f) / 0.055f, 2.0f)); };
        for (int grain = 0; grain < 260; ++grain)
        {
            const float start = any(0.0f, 0.32f), hertz = any(700.0f, 3400.0f), fades = any(0.0015f, 0.006f), phase = any(0.0f, kTurn);
            const float strength = pressed(start) * any(0.2f, 1.0f) * 900.0f / hertz;
            const size_t first = static_cast<size_t>(start * ZNAudio::kSampleRate);
            const size_t count = static_cast<size_t>(6.0f * fades * ZNAudio::kSampleRate);
            for (size_t i = 0; i < count && first + i < samples.size(); ++i)
            {
                const float t = static_cast<float>(i) / ZNAudio::kSampleRate;
                samples[first + i] += strength * std::sin(kTurn * hertz * t + phase) * std::exp(-t / fades);
            }
        }
        float smooth = 0.0f, squeak = 0.0f;
        for (size_t i = 0; i < samples.size(); ++i)
        {
            const float t = static_cast<float>(i) / ZNAudio::kSampleRate;
            smooth += (any(-1.0f, 1.0f) - smooth) * 0.10f;
            squeak += kTurn * (620.0f + 900.0f * t) / ZNAudio::kSampleRate;
            // The squeak comes in tiny jerks.
            samples[i] += pressed(t) * (0.7f * smooth + 0.10f * std::sin(squeak) * (0.5f + 0.5f * std::sin(kTurn * 95.0f * t)));
        }
        return Finish(std::move(samples));
    }

    // Light rain close by: a soft hiss, and drops that each ring for a moment.
    std::vector<float> Patter(float seconds)
    {
        std::vector<float> samples(static_cast<size_t>(seconds * ZNAudio::kSampleRate));
        std::mt19937 random(23);
        const auto any = [&](float from, float to) { return from + (to - from) * (static_cast<float>(random()) / 4294967296.0f); };
        for (int drop = 0; drop < static_cast<int>(170 * seconds); ++drop)
        {
            const float hertz = any(900.0f, 4200.0f), fades = any(0.002f, 0.009f), strength = any(0.05f, 0.45f) * 1200.0f / hertz;
            const size_t first = static_cast<size_t>(any(0.0f, seconds) * ZNAudio::kSampleRate), count = static_cast<size_t>(6.0f * fades * ZNAudio::kSampleRate);
            for (size_t i = 0; i < count && first + i < samples.size(); ++i)
            {
                const float t = static_cast<float>(i) / ZNAudio::kSampleRate;
                samples[first + i] += strength * std::sin(kTurn * hertz * (1.0f + 6.0f * t) * t) * std::exp(-t / fades);
            }
        }
        float smooth = 0.0f, slow = 0.0f;
        for (size_t i = 0; i < samples.size(); ++i)
        {
            const float hiss = any(-1.0f, 1.0f);
            smooth += (hiss - smooth) * 0.45f;
            slow += (smooth - slow) * 0.06f;
            const float half = std::sin(0.5f * kTurn * static_cast<float>(i) / samples.size());
            samples[i] = (samples[i] + 0.16f * (smooth - slow)) * half * half;   // two of them half a length apart are as loud as one
        }
        return Finish(std::move(samples));
    }

    // A crack close by, and the rolling after it.
    std::vector<float> Crack()
    {
        constexpr float kSeconds = 2.6f;
        std::vector<float> samples(static_cast<size_t>(kSeconds * ZNAudio::kSampleRate));
        std::mt19937 random(31);
        float dull = 0.0f, deep = 0.0f, deeper = 0.0f;
        for (size_t i = 0; i < samples.size(); ++i)
        {
            const float t = static_cast<float>(i) / ZNAudio::kSampleRate, hiss = static_cast<float>(random()) / 2147483648.0f - 1.0f;
            dull += (hiss - dull) * 0.35f;
            deep += (hiss - deep) * 0.018f;
            deeper += (deep - deeper) * 0.03f;
            const float tears = std::exp(-t / 0.05f) + 0.7f * std::exp(-std::fabs(t - 0.11f) / 0.025f) + 0.4f * std::exp(-std::fabs(t - 0.21f) / 0.04f);
            const float rolls = std::exp(-t / 0.75f) * (0.65f + 0.35f * std::sin(kTurn * (1.7f * t + 0.6f * std::sin(5.0f * t))));
            samples[i] = 0.75f * tears * dull + rolls * (3.2f * deep + 9.0f * deeper) * (std::min)(1.0f, t / 0.03f);
        }
        return Finish(std::move(samples));
    }
}

std::vector<float> Sounds::Make(Kind kind)
{
    switch (kind)
    {
    case Kind::Metal:   return Mix({ { 1850, 0.40f, 0.10f }, { 2970, 0.25f, 0.07f }, { 4410, 0.15f, 0.04f } }, { 0.4f, 0.004f });
    case Kind::Wood:    return Mix({ { 260, 0.60f, 0.045f }, { 545, 0.30f, 0.030f }, { 1130, 0.15f, 0.015f } }, { 0.5f, 0.006f, 0.5f });
    case Kind::Rubber:  return Mix({ { 150, 0.80f, 0.060f, 0.8f }, { 310, 0.25f, 0.035f } }, { 0.3f, 0.006f, 0.8f });
    case Kind::Bumper:  return Mix({ { 420, 0.60f, 0.080f, 0.6f }, { 1260, 0.35f, 0.120f }, { 2090, 0.15f, 0.080f } }, { 0.5f, 0.008f });
    case Kind::Bell:    return Mix({ { 1320, 0.40f, 0.180f }, { 2645, 0.20f, 0.120f }, { 3970, 0.08f, 0.060f } }, { 0.0f, 0.01f });
    case Kind::Flipper: return Mix({ { 115, 0.70f, 0.030f }, { 230, 0.30f, 0.020f } }, { 0.8f, 0.010f, 0.6f });
    case Kind::Warp:    return Mix({ { 260, 0.50f, 0.160f, 5.0f }, { 390, 0.30f, 0.160f, 5.0f } }, { 0.05f, 0.1f });
    case Kind::Snow:    return Crunch();
    case Kind::Rain:    return Patter(kRainLasts);
    case Kind::Thunder: return Crack();
    case Kind::Splash:  return Mix({ { 90, 0.20f, 0.080f } }, { 1.0f, 0.180f, 0.85f });
    default:            return Mix({ { 430, 0.50f, 0.030f }, { 985, 0.35f, 0.020f } }, { 0.5f, 0.006f, 0.3f });
    }
}

Sounds::Sounds()
    : audio(Platform::CreateAudio())
{
    for (const Kind kind : { Kind::Knock, Kind::Metal, Kind::Wood, Kind::Rubber, Kind::Bumper, Kind::Bell, Kind::Flipper, Kind::Warp, Kind::Splash, Kind::Snow, Kind::Rain, Kind::Thunder })
        numbers[kind] = audio->AddSound(Make(kind));
}

std::shared_ptr<Sounds> Sounds::Get()
{
    static std::weak_ptr<Sounds> shared;   // gone with the last scene
    std::shared_ptr<Sounds> sounds = shared.lock();
    if (!sounds)
        shared = sounds = std::shared_ptr<Sounds>(new Sounds());
    return sounds;
}

void Sounds::SetUnderWater(bool under, float seconds)
{
    constexpr float kTakes = 0.12f;
    const float before = muffled;
    muffled = std::clamp(muffled + (under ? seconds : -seconds) / kTakes, 0.0f, 1.0f);
    if (muffled != before)
        audio->SetMuffled(muffled);
}

void Sounds::Play(Kind kind, float strength, float pan, float pitch)
{
    const auto now = std::chrono::steady_clock::now();
    if (!on || strength <= 0.0f || now - last[kind] < std::chrono::milliseconds(25))
        return;
    last[kind] = now;
    audio->Play(numbers[kind], (std::min)(strength, 1.0f) * volume, pan, pitch);
}
