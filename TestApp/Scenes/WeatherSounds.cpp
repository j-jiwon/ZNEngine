#include "WeatherSounds.h"
#include "ZNFramework/Audio/ZNAudio.h"
#include <algorithm>
#include <cmath>
#include <random>

namespace
{
    constexpr float kRate = static_cast<float>(ZNFramework::ZNAudio::kSampleRate);
    constexpr float kTurn = 6.2831853f;

    using Samples = std::vector<float>;

    class Random
    {
    public:
        explicit Random(unsigned seed) : engine(seed) {}
        float Any(float from, float to) { return from + (to - from) * (static_cast<float>(engine() >> 8) / 16777216.0f); }
        float Hiss() { return Any(-1.0f, 1.0f); }
        // Around the middle, as often half of it as twice.
        float Around(float middle, float octaves) { return middle * std::exp2(octaves * (Any(-1.0f, 1.0f) + Any(-1.0f, 1.0f)) * 0.5f); }
        // Mostly small, seldom up to 1.
        float Seldom(float power) { return std::pow(Any(0.0f, 1.0f), power); }
    private:
        std::mt19937 engine;
    };

    // Lets through what is near one pitch, the broader the smaller `sharp`.
    struct Band
    {
        Band(float hertz, float sharp) { Set(hertz, sharp); }
        void Set(float hertz, float sharp)
        {
            const float turn = kTurn * std::min(hertz, 0.45f * kRate) / kRate, alpha = std::sin(turn) / (2.0f * sharp), all = 1.0f + alpha;
            in = alpha / all;
            back1 = -2.0f * std::cos(turn) / all;
            back2 = (1.0f - alpha) / all;
        }
        float Next(float x)
        {
            const float y = in * (x - x2) - back1 * y1 - back2 * y2;
            x2 = x1; x1 = x;
            y2 = y1; y1 = y;
            return y;
        }
        float in = 0.0f, back1 = 0.0f, back2 = 0.0f, x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
    };

    // Lets through what is below.
    struct Low
    {
        explicit Low(float hertz) : share(1.0f - std::exp(-kTurn * hertz / kRate)) {}
        float Next(float x) { return y += share * (x - y); }
        float share, y = 0.0f;
    };

    // A burst of noise around one pitch, over at once. Past the end it goes on at the start.
    void AddBurst(Samples& to, Random& random, float start, float hertz, float sharp, float fades, float strength)
    {
        Band band(hertz, sharp);
        const size_t first = static_cast<size_t>(start * kRate), count = static_cast<size_t>(6.0f * fades * kRate) + 8;
        const float fade = std::exp(-1.0f / (fades * kRate));
        strength *= std::sqrt(sharp);
        for (size_t i = 0; i < count; ++i, strength *= fade)
            to[(first + i) % to.size()] += strength * band.Next(random.Hiss());
    }

    // Slowly up and down around 1, the same at the end as at the start.
    struct Drift
    {
        Drift(Random& random, float inSeconds, int slowest) : seconds(inSeconds)
        {
            for (int i = 0; i < 4; ++i)
                waves[i] = { static_cast<float>(slowest + i) + static_cast<float>(i * i / 2), random.Any(0.0f, kTurn) };
        }
        float At(float t) const
        {
            float sum = 0.0f;
            for (const auto& wave : waves)
                sum += std::sin(kTurn * wave.times * t / seconds + wave.phase);
            return 0.25f * sum;
        }
        struct Wave { float times, phase; } waves[4];
        float seconds;
    };

    float Hill(float t, float middle, float width) { return std::exp(-(t - middle) * (t - middle) / (width * width)); }

    // To this loudness (the mean, not the highest); what is far louder is rounded off instead of cut.
    Samples Level(Samples samples, float loudness)
    {
        double sum = 0.0;
        for (const float sample : samples)
            sum += static_cast<double>(sample) * sample;
        const float times = loudness / std::max(static_cast<float>(std::sqrt(sum / samples.size())), 1e-6f);
        for (float& sample : samples)
            sample = 0.9f * std::tanh(times * sample / 0.9f);
        return samples;
    }

    Samples Fade(Samples samples, float in, float out)
    {
        for (size_t i = 0; i < samples.size(); ++i)
            samples[i] *= std::min({ 1.0f, i / (in * kRate), (samples.size() - 1 - i) / (out * kRate) });
        return samples;
    }
}

std::vector<float> WeatherSounds::Rain(unsigned seed, float seconds)
{
    Random random(seed);
    Samples samples(static_cast<size_t>(seconds * kRate));

    // What falls further away: too many to tell apart.
    Samples noise(samples.size());
    for (float& sample : noise)
        sample = random.Hiss();
    const Drift drift(random, seconds, 1);
    Low high(3000.0f), higher(6500.0f), low(420.0f);
    for (int round = 0; round < 2; ++round)   // the first one only so that the filters are as at the end
        for (size_t i = 0; i < samples.size(); ++i)
        {
            const float soft = higher.Next(high.Next(noise[i]));
            samples[i] = (soft - 0.85f * low.Next(soft)) * (0.20f + 0.035f * drift.At(i / kRate));
        }

    // Drops nearby, on hard ground. Most are small.
    for (int i = 0; i < static_cast<int>(650 * seconds); ++i)
        AddBurst(samples, random, random.Any(0.0f, seconds), random.Around(2600.0f, 1.3f), 0.8f, random.Any(0.0006f, 0.0028f), 0.10f + 1.3f * random.Seldom(7.0f));
    // On cloth, and on the wet ground.
    for (int i = 0; i < static_cast<int>(16 * seconds); ++i)
        AddBurst(samples, random, random.Any(0.0f, seconds), random.Around(750.0f, 0.8f), 0.7f, random.Any(0.003f, 0.007f), 0.25f + 0.75f * random.Seldom(3.0f));
    return Level(std::move(samples), 0.11f);
}

std::vector<float> WeatherSounds::NightWind(unsigned seed, float seconds)
{
    Random random(seed);
    Samples samples(static_cast<size_t>(seconds * kRate)), noise(samples.size());
    for (float& sample : noise)
        sample = random.Hiss();
    const Drift strength(random, seconds, 1), pitch(random, seconds, 1);
    Band body(320.0f, 0.7f), air(900.0f, 0.6f);
    Low deep(140.0f);
    for (int round = 0; round < 2; ++round)
        for (size_t i = 0; i < samples.size(); ++i)
        {
            const float t = i / kRate, gust = 1.0f + 0.75f * strength.At(t);
            if (i % 64 == 0)   // higher while it is stronger
            {
                body.Set(320.0f * std::exp2(0.5f * (gust - 1.0f) + 0.35f * pitch.At(t)), 0.7f);
                air.Set(950.0f * std::exp2(0.7f * (gust - 1.0f)), 0.6f);
            }
            samples[i] = gust * gust * (body.Next(noise[i]) + 0.15f * gust * air.Next(noise[i])) + 0.7f * gust * deep.Next(noise[i]);
        }
    return Level(std::move(samples), 0.10f);
}

// Lightning heats a long crooked channel at once. Each piece of it sends out a short push of air, and these
// arrive one after the other, the near ones first: a crack, then rolling. (After Ribner and Roy, 1982.)
std::vector<float> WeatherSounds::Thunder(unsigned seed)
{
    constexpr float kSeconds = 5.5f, kSound = 340.0f, kPiece = 3.0f, kAside = 90.0f;   // m
    Random random(seed);
    Samples samples(static_cast<size_t>(kSeconds * kRate));

    struct Place { float x, y, z; };
    Place at = { kAside, 0.0f, 0.0f };
    float across = 0.0f, up = 1.35f, wantedAcross = 0.0f, wantedUp = 1.35f;   // angles of the way it takes
    const float nearest = kAside;
    for (int piece = 0; piece < 1100; ++piece)
    {
        if (piece % 14 == 0)
        {
            const bool inCloud = at.y > 420.0f;
            wantedAcross = across + random.Any(-1.3f, 1.3f);
            wantedUp = inCloud ? random.Any(-0.4f, 0.4f) : random.Any(0.6f, 1.5f);
        }
        across += 0.3f * (wantedAcross - across) + random.Any(-0.25f, 0.25f);
        up += 0.3f * (wantedUp - up) + random.Any(-0.25f, 0.25f);
        const Place way = { std::cos(up) * std::cos(across), std::sin(up), std::cos(up) * std::sin(across) };
        at = { at.x + kPiece * way.x, std::fabs(at.y + kPiece * way.y), at.z + kPiece * way.z };
        const float away = std::max(std::sqrt(at.x * at.x + at.y * at.y + at.z * at.z), nearest);
        const float start = (away - nearest) / kSound;
        if (start > kSeconds - 0.1f)
            continue;
        // Most of it goes sideways from the channel. The further, the longer and duller.
        const float along = (at.x * way.x + at.y * way.y + at.z * way.z) / away, sideways = 1.0f - along * along;
        const float lasts = 0.0015f * std::pow(away / nearest, 0.55f) * random.Around(1.0f, 0.5f);
        const float strength = std::pow(nearest / away, 1.45f) * sideways * random.Any(0.3f, 1.0f);
        const size_t first = static_cast<size_t>(start * kRate), count = static_cast<size_t>(2.0f * lasts * kRate);
        for (size_t i = 0; i < count && first + i < samples.size(); ++i)
        {
            const float t = static_cast<float>(i) / count;   // up at once, evenly down below, and back
            samples[first + i] += strength * (1.0f - 2.0f * t) * std::min({ 1.0f, 12.0f * t, 12.0f * (1.0f - t) });
        }
    }
    // Air takes the high part away on the long ways, and the ground and houses give some of it back.
    Samples echo(samples.size());
    Low dull(380.0f), duller(520.0f);
    for (int i = 0; i < 110; ++i)
    {
        const float late = random.Any(0.04f, 2.6f), strength = 0.20f * std::exp(-late / 0.9f) * (random.Any(0.0f, 1.0f) < 0.5f ? -1.0f : 1.0f);
        for (size_t k = 0, from = static_cast<size_t>(late * kRate); from + k < samples.size(); ++k)
            echo[from + k] += strength * samples[k];
    }
    // The nearest branches tear.
    for (int i = 0; i < 110; ++i)
    {
        const float start = -0.11f * std::log(random.Any(0.004f, 1.0f));
        AddBurst(samples, random, start, random.Around(2300.0f, 1.2f), 0.7f, random.Any(0.001f, 0.004f), 2.2f * std::exp(-start / 0.25f) * random.Any(0.3f, 1.0f));
    }
    Low all(9000.0f), later(1500.0f), hum(45.0f);
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const float t = i / kRate, crack = std::exp(-t / 0.35f), sharp = all.Next(samples[i]), soft = later.Next(samples[i]);
        const float sum = sharp * crack + soft * (1.0f - crack) + duller.Next(dull.Next(echo[i]));
        samples[i] = sum - hum.Next(sum);   // the lowest part is lost on speakers, and takes the room of the rest
    }
    return Fade(Level(std::move(samples), 0.17f), 0.0004f, 1.6f);
}

// Snow under a boot: grains break by the hundred as it is pressed, and where it is pressed hard they stick
// and slip against each other, which creaks.
std::vector<float> WeatherSounds::SnowStep(unsigned seed)
{
    constexpr float kSeconds = 0.62f;
    Random random(seed);
    Samples samples(static_cast<size_t>(kSeconds * kRate));
    const float toes = random.Any(0.23f, 0.29f), size = random.Any(0.9f, 1.12f);
    // The heel, the whole foot, the toes pushing off.
    const auto pressed = [&](float t) { return 0.85f * Hill(t, 0.055f, 0.032f) + 0.8f * Hill(t, 0.15f, 0.06f) + 0.7f * Hill(t, toes, 0.05f); };

    for (int grain = 0; grain < 2600; ++grain)
    {
        const float start = random.Any(0.0f, 0.42f), press = pressed(start);
        if (random.Any(0.0f, 1.0f) < press)
            AddBurst(samples, random, start, size * random.Around(1500.0f, 1.5f), 0.9f, random.Any(0.0006f, 0.0030f), (0.06f + 0.94f * random.Seldom(6.0f)) * (0.4f + press));
    }

    // Each slip is one small push on the snow around it, which rings dully. Uneven, or it would hum.
    Samples slips(samples.size());
    const float creaks = random.Any(0.10f, 0.13f), lasts = random.Any(0.10f, 0.14f);
    for (float t = creaks; t < creaks + lasts;)
    {
        const float share = (t - creaks) / lasts;
        slips[static_cast<size_t>(t * kRate)] += std::sin(0.5f * kTurn * share) * random.Any(0.45f, 1.0f);
        t += random.Any(0.72f, 1.28f) / (size * (150.0f + 130.0f * share));
    }
    Band one(size * 820.0f, 2.2f), two(size * 1650.0f, 2.6f), three(size * 2900.0f, 2.4f);
    Low weight(110.0f), rub(1100.0f), all(5200.0f), again(8000.0f);
    for (size_t i = 0; i < samples.size(); ++i)
    {
        const float t = i / kRate, press = pressed(t), slip = 9.0f * slips[i];
        samples[i] += one.Next(slip) + 0.9f * two.Next(slip) + 0.5f * three.Next(slip);
        samples[i] += 0.16f * press * rub.Next(random.Hiss()) + 2.2f * Hill(t, 0.05f, 0.03f) * weight.Next(random.Hiss());
        samples[i] = again.Next(all.Next(samples[i]));   // snow swallows the high part
    }
    return Fade(Level(std::move(samples), 0.10f), 0.002f, 0.12f);
}
