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
    static constexpr int kAcross = 5, kDown = 8;     // points of the cape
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
    struct Swing { float back = 0.0f, aside = 0.0f, backSpeed = 0.0f, asideSpeed = 0.0f; };   // of a row of the cape, degrees
    // Stands still in the world, or swings from one place on the ground to the next.
    struct Foot
    {
        ZNFramework::ZNVector3 at, from;      // of the ankle, if the foot was flat on the ground there
        float yaw = 0.0f, fromYaw = 0.0f;     // radians, in the world
        float pitch = 0.0f, fromPitch = 0.0f; // degrees, below 0 the heel is up
        float lift = 0.0f, fromLift = 0.0f;   // m
        float landed = 0.0f;                  // its pitch when it came down
        float part = 0.0f;                    // of the swing
        float turn = 0.0f;                    // of its own steps: comes down at 0, up to 1
        bool  swings = false;
    };

    static Turn Pitch(float degrees);   // brings the lower end forward
    static Turn Yaw(float degrees);     // from ahead to the right (+x)
    static Turn Roll(float degrees);    // brings the lower end to the right
    static Turn Then(const Turn& a, const Turn& b);   // b first
    static ZNFramework::ZNVector3 Apply(const Turn& turn, const ZNFramework::ZNVector3& v);

    void Step(float seconds, float moved, float turned);   // the feet
    void PlaceFeet();                         // to where they are at this moment of the steps
    float Turned(int side) const;
    ZNFramework::ZNVector3 Rest(int side) const;   // where a foot stands, in the world
    void Pose();
    void Bend();                        // the surface to the pose
    void MoveTail(float seconds);
    void MoveCape(float seconds);
    void ShowCape();
    void ShowTail();
    void LeaveEchoes(float seconds);
    void Say(ZNFramework::DrawingMarks::Sound sound, float side);   // which foot, 0 both
    ZNFramework::ZNVector3 ToWorld(const ZNFramework::ZNVector3& local) const;
    ZNFramework::ZNVector3 ToLocal(const ZNFramework::ZNVector3& world) const;

    std::vector<Part> parts;            // of the body
    Part              cape, tail[2];    // the tail in fur and stripes: the same points, each with its own rings
    Swing             capeRows[kDown];
    ZNFramework::ZNVector3 cloth[kDown][kAcross];   // seen from the feet
    ZNFramework::ZNVector3 tailAt[kRings], tailWay[kRings];   // seen from the feet; which way it goes on, in the world
    Bone              bones[kBones];    // now, seen from the feet
    Foot              steps[2];         // left, right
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
    float turning = 0.0f;    // radians a second
    float leaning = 0.0f;    // into a turn, degrees
    float pushing = 0.0f;    // forward to get faster, back to stop, degrees
    float lastSpeed = 0.0f;
    ZNFramework::ZNVector3 way;   // it looks, of length 1
    bool  moves = false;
    float phase = 0.0f;      // of the steps, radians
    float pace = 0.0f;       // 0 stands, 1 walks, 2 runs
    float air = 0.0f;        // 1: off the ground
    float rising = 0.0f;     // 1 on the way up, 0 on the way down
    float landed = 0.0f;     // 1 right after coming down hard, then back to 0
    float giving = 0.0f;     // follows `landed`: the knees need a moment
    float lastChest = 0.0f;  // its height, when the cape last moved
    float falling = 0.0f;    // m/s, before it touched the ground
    float held = 0.0f;       // seconds since the pose changed
    float clock = 0.0f;
    bool  started = false;
};
