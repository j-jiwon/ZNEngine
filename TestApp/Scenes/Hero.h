#pragma once
#include <ZNFramework.h>
#include <memory>
#include <vector>

// A tiger with a red cape, 1.85 m tall, who walks, runs, jumps and lands. Body and head are smooth surfaces,
// grown around its bones when the scene is prepared and bent with them. No model and no recorded animation.
class Hero
{
public:
    struct Looks { ZNFramework::ZNMaterial *fur, *stripe, *light, *suit, *gold, *eye, *nose, *cape; };

    // Adds the parts to the scene, which then owns them. The materials stay with the caller.
    void Build(ZNFramework::ZNScene& scene, const Looks& looks);
    void SetVisible(bool visible);

    // Where the feet are and how it moves. `perSecond` > 0 holds each pose, as drawn films do.
    void Update(const ZNFramework::ZNVector3& feet, const ZNFramework::ZNVector3& velocity, bool onGround, float seconds, float perSecond = 0.0f);

    // What a comic draws around the hero: where they were a moment ago, and the sounds of their feet.
    const std::vector<ZNFramework::DrawingMarks::Echo>& GetEchoes() const { return shownEchoes; }
    const std::vector<ZNFramework::DrawingMarks::Word>& GetWords() const { return words; }
    float GetPace() const { return pace; }   // 0 stands, 1 walks, 2 runs

private:
    static constexpr int kEchoes = 4;
    static constexpr int kBones = 17;
    static constexpr int kAcross = 11, kDown = 15;    // points of the cape
    static constexpr int kRings = 29, kAround = 10;   // of the tail

    struct Turn { float m[3][3] = { { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, 1 } }; };   // of a column vector
    struct Bone { Turn turn; ZNFramework::ZNVector3 at; };
    struct Skin { ZNFramework::ZNVector3 at, normal; int bones[3] = { 0, 0, 0 }; float weights[3] = { 1.0f, 0.0f, 0.0f }; };
    struct Part   // of one color
    {
        std::unique_ptr<ZNFramework::ZNMesh> mesh;
        ZNFramework::ZNGameObject*           object = nullptr;
        std::vector<Skin>                    skin;
        std::vector<ZNFramework::Vertex>     vertices;
    };
    struct Link { ZNFramework::ZNVector3 at, before; };

    static Turn Pitch(float degrees);   // brings the lower end forward
    static Turn Yaw(float degrees);     // from ahead to the right (+x)
    static Turn Roll(float degrees);    // brings the lower end to the right
    static Turn Then(const Turn& a, const Turn& b);   // b first
    static ZNFramework::ZNVector3 Apply(const Turn& turn, const ZNFramework::ZNVector3& v);

    void Pose();
    void Bend();                        // the surface to the pose
    void HoldTail();
    void MoveCape(float seconds);
    void ShowCape();
    void ShowTail();
    void LeaveEchoes(float seconds);
    void Say(ZNFramework::DrawingMarks::Sound sound, float side);   // which foot, 0 both
    ZNFramework::ZNVector3 ToWorld(const ZNFramework::ZNVector3& local) const;
    ZNFramework::ZNVector3 ToLocal(const ZNFramework::ZNVector3& world) const;

    std::vector<Part> parts;            // of the body
    Part              cape, tail[2];    // the tail in fur and stripes: the same points, each with its own rings
    Link              cloth[kDown][kAcross];
    ZNFramework::ZNVector3 tailAt[kRings];   // seen from the feet
    ZNFramework::ZNVector3 capeFeet;         // where the feet were when the cape last moved
    Bone              bones[kBones];    // now, seen from the feet
    ZNFramework::ZNGameObject* root = nullptr;

    struct Echo { std::unique_ptr<ZNFramework::ZNMesh> mesh; ZNFramework::ZNVector3 at; float heading = 0.0f, age = 10.0f; int color = 0; };
    Echo  echoes[kEchoes];
    int   nextEcho = 0, echoCount = 0;
    float sinceEcho = 0.0f;
    std::vector<ZNFramework::Vertex>             everything;   // all parts in one, for an echo
    std::vector<ZNFramework::DrawingMarks::Echo> shownEchoes;
    std::vector<ZNFramework::DrawingMarks::Word> words;
    int   said = 0;
    bool  wasOnGround = true;

    ZNFramework::ZNVector3 feet, velocity;
    float heading = 0.0f;    // 0 looks along +z, more turns towards +x
    float leaning = 0.0f;    // into a turn, degrees
    float phase = 0.0f;      // of the steps, radians
    float pace = 0.0f;       // 0 stands, 1 walks, 2 runs
    float air = 0.0f;        // 1: off the ground
    float rising = 0.0f;     // 1 on the way up, 0 on the way down
    float landed = 0.0f;     // 1 right after coming down hard, then back to 0
    float falling = 0.0f;    // m/s, before it touched the ground
    float held = 0.0f;       // seconds since the pose changed
    float clock = 0.0f;
    bool  started = false;
};
