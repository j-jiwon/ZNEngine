#include "ZNFramework.h"
#include <stdexcept>

// What scenes ask for and ZNSceneDrawer does not need: it has shaders of its own and draws no sky.
namespace ZNFramework
{
	class Material : public ZNMaterial
	{
	public:
		void Bind() override { throw std::runtime_error("Material::Bind is not written for Metal, see ZNSceneDrawer"); }
	};

	class Shader : public ZNShader
	{
	public:
		void Load(const std::filesystem::path&) override {}
		void Bind() override {}
		void ReadScene() override { readsScene = true; }
		bool ReadsScene() const override { return readsScene; }

	private:
		bool readsScene = false;
	};
}

namespace ZNFramework::Platform::Metal
{
	ZNMaterial* CreateMaterial()
	{
		return new Material();
	}

	ZNShader* CreateShader()
	{
		return new Shader();
	}

	std::shared_ptr<ZNCubeTexture> LoadCubeTexture(const std::filesystem::path&, uint32, bool)
	{
		return nullptr;
	}
}
