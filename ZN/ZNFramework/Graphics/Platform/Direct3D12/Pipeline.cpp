#include "Pipeline.h"
#include "ZNFramework.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
	ZNPipeline* CreatePipeline(const PipelineDesc& desc)
	{
		return new Pipeline(desc);
	}
}

Pipeline::Pipeline(const PipelineDesc& desc)
{
	const DXGI_FORMAT target = ToDXGI(desc.target);
	Shader shader;
	shader.Load(GetResourcePath() / L"Shaders" / desc.shader);
	if (desc.depth == DepthMode::None)
		shader.DisableDepthTest();
	else if (desc.depth == DepthMode::Read)
		shader.DisableDepthWrite();
	shader.SetRenderTargetFormats(1, &target);
	if (desc.blend == BlendMode::Add)
		shader.EnableAdditiveBlend();
	else if (desc.blend == BlendMode::Alpha)
		shader.EnableAlphaBlend();
	state = shader.GetFilledState();
}
