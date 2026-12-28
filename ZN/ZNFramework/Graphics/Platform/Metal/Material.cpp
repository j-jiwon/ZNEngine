#include "ZNFramework.h"
#include <stdexcept>

// What scenes ask for and ZNSceneDrawer does not need: it has shaders of its own.
namespace ZNFramework
{
	class Material : public ZNMaterial
	{
	public:
		void Bind() override { throw std::runtime_error("Material::Bind is not written for Metal, see ZNSceneDrawer"); }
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
		return new ZNShader();
	}
}
