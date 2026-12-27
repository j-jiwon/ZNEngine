#pragma once
#include <ZNFramework.h>
#include <filesystem>
#include <string>
#include <vector>

// Model loading shared by the sample scenes: file -> ModelData -> materials / meshes / game objects.
namespace SceneModels
{
    // Loads a model file. Logs and returns false when it is missing or fails to parse.
    bool Load(const std::filesystem::path& path, ZNFramework::ModelData& out);

    bool HasAlbedoTexture(const ZNFramework::MaterialData& data);

    // Untextured near-black slots become a warm white, so they don't render as black holes.
    void BrightenIfBlack(ZNFramework::MaterialData& data);

    // Material for a model that ships none.
    ZNFramework::MaterialData FallbackMaterial();

    // The material a mesh refers to, or the first one when its index is out of range.
    ZNFramework::ZNMaterial* MaterialFor(const ZNFramework::MeshData& mesh,
                                         const std::vector<ZNFramework::ZNMaterial*>& materials);

    ZNFramework::ZNMesh* CreateMesh(const ZNFramework::MeshData& data, ZNFramework::ZNMaterial* material);

    // Mesh + object. The caller places it and adds it to a scene.
    ZNFramework::ZNGameObject* CreateObject(const ZNFramework::MeshData& data, ZNFramework::ZNMaterial* material,
                                            const std::string& name);

    struct Model
    {
        ZNFramework::ZNGameObject*              root = nullptr; // moves all parts; null when ungrouped
        std::vector<ZNFramework::ZNGameObject*> objects;
        std::vector<ZNFramework::ZNMaterial*>   materials;      // one per glTF material slot
    };

    // room.glb. Transparent slots (window glass) can't go through the opaque G-buffer, so they use
    // glassShader in the forward pass.
    Model AddRoom(ZNFramework::ZNScene& scene, ZNFramework::ZNShader* opaqueShader,
                  ZNFramework::ZNShader* glassShader, bool groupUnderRoot);
}
