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
	std::vector<DXGI_FORMAT> targets;
	if (desc.target != TextureFormat::Depth)
		targets.push_back(ToDXGI(desc.target));
	for (TextureFormat format : desc.moreTargets)
		targets.push_back(ToDXGI(format));

	Shader shader;
	shader.Load(GetResourcePath() / L"Shaders" / desc.shader);
	if (desc.depth == DepthMode::None)
		shader.DisableDepthTest();
	else if (desc.depth == DepthMode::Read)
		shader.DisableDepthWrite();
	shader.SetRenderTargetFormats(static_cast<uint32>(targets.size()), targets.data());
	if (desc.hideBackFaces)
		shader.HideBackFaces();
	if (desc.blend == BlendMode::Add)
		shader.EnableAdditiveBlend();
	else if (desc.blend == BlendMode::Alpha)
		shader.EnableAlphaBlend();
	state = shader.GetFilledState();
}
