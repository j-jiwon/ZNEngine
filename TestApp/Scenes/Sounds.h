#pragma once
#include "ZNFramework/Audio/ZNAudio.h"
#include <chrono>
#include <map>
#include <memory>
#include <random>
#include <vector>

// The sounds of the simulated worlds. Made from a few fading tones and some noise when they are first needed,
// so there are no files for them. All scenes share one set.
class Sounds
{
public:
    enum class Kind { Knock, Metal, Wood, Rubber, Bumper, Bell, Flipper, Warp, Splash, Snow, Thunder, Rain, Wind };

    static std::shared_ptr<Sounds> Get();

    // The same kind again within a moment is left out: it would only be louder.
    void Play(Kind kind, float volume, float pan = 0.0f, float pitch = 1.0f);
    // Rain and Wind: goes on for as long as this is called every frame, and follows the volume within a moment.
    void Loop(Kind kind, float volume, float pan, float seconds);
    void StopLoops();
    // Takes some milliseconds the first time. Otherwise done when it is first played.
    const std::vector<int>& Prepare(Kind kind);
    // Heard from under water, or not. Gets there within a moment.
    void SetUnderWater(bool under, float seconds);

    // Several of the same kind take turns.
    static std::vector<std::vector<float>> Make(Kind kind);

    bool  on = true;
    float volume = 0.6f;

private:
    float muffled = 0.0f;

    Sounds();

    std::unique_ptr<ZNFramework::ZNAudio> audio;
    std::map<Kind, std::vector<int>> numbers;
    std::map<Kind, size_t> lastOf;   // of the numbers
    std::map<Kind, float> loops;     // how loud now
    std::minstd_rand random;
    std::map<Kind, std::chrono::steady_clock::time_point> last;
};
