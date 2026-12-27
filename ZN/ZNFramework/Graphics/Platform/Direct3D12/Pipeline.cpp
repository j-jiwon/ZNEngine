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
	shader.DisableDepthTest();
	shader.SetRenderTargetFormats(1, &target);
	if (desc.blend == BlendMode::Add)
		shader.EnableAdditiveBlend();
	state = shader.GetFilledState();
}
