#pragma once
#include <ZNFramework.h>
#include "SceneModels.h"

class MirrorBallScene : public ZNFramework::ZNScene
{
public:
    MirrorBallScene() = default;
    ~MirrorBallScene() = default;

    void Initialize()            override;
    void Update(float deltaTime) override;
    void Render()                override;
    void RenderForward()         override;

private:
    ZNFramework::ZNShader* defaultShader     = nullptr;
    ZNFramework::ZNShader* glassShader       = nullptr;
    ZNFramework::ZNShader* envCaptureShader  = nullptr; // forward_pbr.hlsli, used only for the env cubemap capture

    SceneModels::Model mirrorBall;  // Metallic 1.0 / Roughness 0.0, deferred pass
    SceneModels::Model glassBall;   // Translucent glass, forward pass

    SceneModels::Model helmet;  // DamagedHelmet.glb, deferred pass
    SceneModels::Model room;  // room.glb background, deferred pass

    ZNFramework::ZNSpotLight*  spotLights[4] = {};
    ZNFramework::ZNPointLight* innerLight    = nullptr;

    // Disco caustics are now computed per-pixel in deferred_lighting.hlsli's
    // ComputeDiscoCaustics — the scene just registers the reflecting bodies (mirror ball,
    // helmet) as DiscoSources each frame in Update() (updating each body's
    // live center/rotation), and the deferred pass scatters every spotlight off them onto
    // floor/walls/geometry, tracking live light color/intensity automatically. No sprite
    // objects or per-glint materials to own here anymore.
};
