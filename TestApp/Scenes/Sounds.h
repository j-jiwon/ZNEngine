#pragma once
#include "ZNFramework/Audio/ZNAudio.h"
#include <chrono>
#include <map>
#include <memory>

// The sounds of the simulated worlds. Made from a few fading tones and some noise when the app starts,
// so there are no files for them. All scenes share one set.
class Sounds
{
public:
    enum class Kind { Knock, Metal, Wood, Rubber, Bumper, Bell, Flipper, Warp, Splash, Snow, Rain, Thunder };
    static constexpr float kRainLasts = 2.4f;   // s. Fades in and out: a new one every half of that

    static std::shared_ptr<Sounds> Get();

    // The same kind again within a moment is left out: it would only be louder.
    void Play(Kind kind, float volume, float pan = 0.0f, float pitch = 1.0f);
    // Heard from under water, or not. Gets there within a moment.
    void SetUnderWater(bool under, float seconds);

    static std::vector<float> Make(Kind kind);

    bool  on = true;
    float volume = 0.6f;

private:
    float muffled = 0.0f;

    Sounds();

    std::unique_ptr<ZNFramework::ZNAudio> audio;
    std::map<Kind, int> numbers;
    std::map<Kind, std::chrono::steady_clock::time_point> last;
};
