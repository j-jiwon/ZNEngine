#include "SceneModels.h"
#include <memory>

using namespace ZNFramework;

namespace
{
    bool IsTransparent(const MaterialParams& params) { return params.albedoColor.w < 0.98f; }
}

bool SceneModels::Load(const std::filesystem::path& path, ModelData& out)
{
    const std::string name = path.filename().string();
    if (!std::filesystem::exists(path))
    {
        ZNLOG_WARN(LogChannel::Scene, "%s not found: %s", name.c_str(), path.string().c_str());
        return false;
    }

    ZNLOG_INFO(LogChannel::Scene, "Loading %s", name.c_str());
    std::unique_ptr<ZNModelLoader> loader(Platform::CreateModelLoader());
    if (!loader->Load(path, out))
    {
        ZNLOG_WARN(LogChannel::Scene, "Failed to load %s", name.c_str());
        return false;
    }
    ZNLOG_INFO(LogChannel::Scene, "%s loaded: %zu meshes, %zu materials",
               name.c_str(), out.meshes.size(), out.materials.size());
    return true;
}

bool SceneModels::HasAlbedoTexture(const MaterialData& data)
{
    const size_t slot = static_cast<size_t>(TextureType::Albedo);
    return !data.texturePaths[slot].empty() || !data.embeddedTextureData[slot].empty();
}

void SceneModels::BrightenIfBlack(MaterialData& data)
{
    if (HasAlbedoTexture(data)) return;

    ZNVector4& albedo = data.params.albedoColor;
    const float lum = albedo.x * 0.299f + albedo.y * 0.587f + albedo.z * 0.114f;
    if (lum < 0.05f)
        albedo = ZNVector4(0.8f, 0.75f, 0.70f, 1.0f);
}

MaterialData SceneModels::FallbackMaterial()
{
    MaterialData data;
    data.params.albedoColor = ZNVector4(0.8f, 0.75f, 0.70f, 1.0f);
    data.params.roughness   = 0.6f;
    return data;
}

ZNMaterial* SceneModels::MaterialFor(const MeshData& mesh, const std::vector<ZNMaterial*>& materials)
{
    return materials[mesh.materialIndex < materials.size() ? mesh.materialIndex : 0];
}

ZNMesh* SceneModels::CreateMesh(const MeshData& data, ZNMaterial* material)
{
    ZNMesh* mesh = Platform::CreateMesh();
    mesh->Init(data.vertices, data.indices);
    mesh->SetMaterial(material);
    return mesh;
}

ZNGameObject* SceneModels::CreateObject(const MeshData& data, ZNMaterial* material, const std::string& name)
{
    ZNGameObject* obj = new ZNGameObject();
    obj->SetMesh(CreateMesh(data, material));
    obj->SetMaterial(material);
    obj->SetName(name);
    return obj;
}

SceneModels::Model SceneModels::AddRoom(ZNScene& scene, ZNShader* opaqueShader, ZNShader* glassShader,
                                        bool groupUnderRoot)
{
    Model room;
    ModelData data;
    if (!Load(GetResourcePath() / L"Models" / L"room.glb", data)) return room;

    for (MaterialData& mat : data.materials)
    {
        const bool transparent = IsTransparent(mat.params);
        if (!transparent && !HasAlbedoTexture(mat))
        {
            BrightenIfBlack(mat);
            if (mat.params.roughness < 0.25f)
                mat.params.roughness = 0.25f;
        }
        room.materials.push_back(ZNMaterialFactory::CreatePBRFromData(transparent ? glassShader : opaqueShader, mat));
    }
    if (room.materials.empty())
        room.materials.push_back(ZNMaterialFactory::CreatePBRFromData(opaqueShader, FallbackMaterial()));

    if (groupUnderRoot)
        room.root = scene.AddModelRoot("Room", Transform{});

    for (const MeshData& mesh : data.meshes)
    {
        ZNMaterial* mat = MaterialFor(mesh, room.materials);
        ZNGameObject* obj = CreateObject(mesh, mat, "Room_" + std::to_string(room.objects.size()));
        obj->SetTag("Room");
        obj->SetCastShadow(false);
        if (room.root)
            room.root->AddChild(obj);

        if (IsTransparent(mat->GetParams()))
            scene.AddForwardGameObject(obj);
        else
            scene.AddGameObject(obj);
        room.objects.push_back(obj);
    }
    return room;
}
