#include "Sounds.h"
#include "WeatherSounds.h"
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
}

std::vector<std::vector<float>> Sounds::Make(Kind kind)
{
    const auto one = [](std::vector<float> samples) { return std::vector<std::vector<float>>{ std::move(samples) }; };
    switch (kind)
    {
    case Kind::Metal:   return one(Mix({ { 1850, 0.40f, 0.10f }, { 2970, 0.25f, 0.07f }, { 4410, 0.15f, 0.04f } }, { 0.4f, 0.004f }));
    case Kind::Wood:    return one(Mix({ { 260, 0.60f, 0.045f }, { 545, 0.30f, 0.030f }, { 1130, 0.15f, 0.015f } }, { 0.5f, 0.006f, 0.5f }));
    case Kind::Rubber:  return one(Mix({ { 150, 0.80f, 0.060f, 0.8f }, { 310, 0.25f, 0.035f } }, { 0.3f, 0.006f, 0.8f }));
    case Kind::Bumper:  return one(Mix({ { 420, 0.60f, 0.080f, 0.6f }, { 1260, 0.35f, 0.120f }, { 2090, 0.15f, 0.080f } }, { 0.5f, 0.008f }));
    case Kind::Bell:    return one(Mix({ { 1320, 0.40f, 0.180f }, { 2645, 0.20f, 0.120f }, { 3970, 0.08f, 0.060f } }, { 0.0f, 0.01f }));
    case Kind::Flipper: return one(Mix({ { 115, 0.70f, 0.030f }, { 230, 0.30f, 0.020f } }, { 0.8f, 0.010f, 0.6f }));
    case Kind::Warp:    return one(Mix({ { 260, 0.50f, 0.160f, 5.0f }, { 390, 0.30f, 0.160f, 5.0f } }, { 0.05f, 0.1f }));
    case Kind::Snow:    return { WeatherSounds::SnowStep(1), WeatherSounds::SnowStep(2), WeatherSounds::SnowStep(3), WeatherSounds::SnowStep(4), WeatherSounds::SnowStep(5) };
    case Kind::Thunder: return { WeatherSounds::Thunder(1), WeatherSounds::Thunder(2) };
    // Left and right. Of different lengths, so that it takes long until both are the same again.
    case Kind::Rain:    return { WeatherSounds::Rain(1, 7.3f), WeatherSounds::Rain(2, 8.9f) };
    case Kind::Wind:    return { WeatherSounds::NightWind(1, 13.0f), WeatherSounds::NightWind(2, 16.1f) };
    case Kind::Splash:  return one(Mix({ { 90, 0.20f, 0.080f } }, { 1.0f, 0.180f, 0.85f }));
    default:            return one(Mix({ { 430, 0.50f, 0.030f }, { 985, 0.35f, 0.020f } }, { 0.5f, 0.006f, 0.3f }));
    }
}

Sounds::Sounds()
    : audio(Platform::CreateAudio())
{
}

std::shared_ptr<Sounds> Sounds::Get()
{
    static std::weak_ptr<Sounds> shared;   // gone with the last scene
    std::shared_ptr<Sounds> sounds = shared.lock();
    if (!sounds)
        shared = sounds = std::shared_ptr<Sounds>(new Sounds());
    return sounds;
}

const std::vector<int>& Sounds::Prepare(Kind kind)
{
    std::vector<int>& ready = numbers[kind];
    if (ready.empty())
        for (std::vector<float>& samples : Make(kind))
            ready.push_back(audio->AddSound(std::move(samples)));
    return ready;
}

void Sounds::Loop(Kind kind, float strength, float pan, float seconds)
{
    constexpr float kTakes = 0.6f;
    const float wanted = on ? std::clamp(strength, 0.0f, 1.0f) * volume : 0.0f;
    float& now = loops[kind];
    if (now <= 0.0f && wanted <= 0.0f)
        return;
    now = wanted + (now - wanted) * std::exp(-3.0f * seconds / kTakes);
    if (now < 0.001f && wanted <= 0.0f)
        now = 0.0f;
    const std::vector<int>& sides = Prepare(kind);
    for (size_t i = 0; i < sides.size(); ++i)
        audio->SetLoop(sides[i], now, std::clamp(0.6f * pan + (i % 2 ? 0.7f : -0.7f), -1.0f, 1.0f));
}

void Sounds::StopLoops()
{
    for (auto& [kind, now] : loops)
    {
        now = 0.0f;
        for (const int number : numbers[kind])
            audio->SetLoop(number, 0.0f);
    }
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
    // Not twice the same one, and never quite the same.
    const std::vector<int>& ready = Prepare(kind);
    size_t& which = lastOf[kind];
    if (ready.size() > 1)
    {
        which = (which + 1 + random() % (ready.size() - 1)) % ready.size();
        pitch *= 0.95f + 0.1f * static_cast<float>(random() % 1000) / 1000.0f;
    }
    audio->Play(ready[which], (std::min)(strength, 1.0f) * volume, pan, pitch);
}
