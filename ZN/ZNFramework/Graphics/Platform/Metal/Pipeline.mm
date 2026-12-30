#include "Pipeline.h"
#include "Mesh.h"
#include "ZNFramework.h"
#include <fstream>
#include <sstream>
#include <stdexcept>

using namespace ZNFramework;

namespace ZNFramework::Platform::Metal
{
	ZNPipeline* CreatePipeline(const PipelineDesc& desc)
	{
		return new Pipeline(desc);
	}
}

namespace
{
	// The build turns Resources/Shaders/name.hlsli into Shaders/name.vert.metal and name.frag.metal beside
	// the program (see CMakeLists.txt).
	id<MTLFunction> LoadFunction(const std::wstring& shader, const char* ending, NSString* function)
	{
		std::filesystem::path path = GetExecutablePath() / "Shaders" / std::filesystem::path(shader).stem();
		path += ending;
		std::ifstream file(path);
		if (!file)
			throw std::runtime_error("cannot read " + path.string());
		std::stringstream text;
		text << file.rdbuf();

		NSError* error = nil;
		id<MTLLibrary> library = [GetMetalDevice() newLibraryWithSource:[NSString stringWithUTF8String:text.str().c_str()]
		                                                        options:nil
		                                                          error:&error];
		if (!library)
			throw std::runtime_error(path.string() + ": " + (error ? error.localizedDescription.UTF8String : "does not compile"));
		id<MTLFunction> result = [library newFunctionWithName:function];
		if (!result)
			throw std::runtime_error(path.string() + " has no " + function.UTF8String);
		return result;
	}
}

Pipeline::Pipeline(const PipelineDesc& desc)
	: hideBackFaces(desc.hideBackFaces && !desc.wireframe)
	, wireframe(desc.wireframe)
{
	MTLRenderPipelineDescriptor* pipeline = [[MTLRenderPipelineDescriptor alloc] init];
	pipeline.vertexFunction = LoadFunction(desc.shader, ".vert.metal", @"VS_Main");

	MTLRenderPipelineColorAttachmentDescriptor* target = pipeline.colorAttachments[0];
	if (desc.target != TextureFormat::Depth)
	{
		pipeline.fragmentFunction = LoadFunction(desc.shader, ".frag.metal", @"PS_Main");
		target.pixelFormat = ToMetal(desc.target);
		for (size_t i = 0; i < desc.moreTargets.size(); ++i)
			pipeline.colorAttachments[i + 1].pixelFormat = ToMetal(desc.moreTargets[i]);
	}
	const auto add = [](MTLRenderPipelineColorAttachmentDescriptor* target) {
		target.blendingEnabled = YES;
		target.sourceRGBBlendFactor = MTLBlendFactorOne;
		target.destinationRGBBlendFactor = MTLBlendFactorOne;
		target.sourceAlphaBlendFactor = MTLBlendFactorOne;
		target.destinationAlphaBlendFactor = MTLBlendFactorOne;
	};
	const auto cover = [](MTLRenderPipelineColorAttachmentDescriptor* target) {
		target.blendingEnabled = YES;
		target.sourceRGBBlendFactor = MTLBlendFactorSourceAlpha;
		target.destinationRGBBlendFactor = MTLBlendFactorOneMinusSourceAlpha;
		target.sourceAlphaBlendFactor = MTLBlendFactorOne;
		target.destinationAlphaBlendFactor = MTLBlendFactorZero;
	};
	for (size_t i = 0; i <= desc.moreTargets.size() && desc.blend != BlendMode::None; ++i)   // all of them, as in D3D12
		desc.blend == BlendMode::Add ? add(pipeline.colorAttachments[i]) : cover(pipeline.colorAttachments[i]);

	// Shaders over the whole picture take no vertices.
	if (pipeline.vertexFunction.vertexAttributes.count > 0)
		pipeline.vertexDescriptor = Mesh::Layout();

	MTLDepthStencilDescriptor* depthDesc = [[MTLDepthStencilDescriptor alloc] init];
	if (desc.depth != DepthMode::None)
	{
		pipeline.depthAttachmentPixelFormat = kDepthFormat;
		depthDesc.depthCompareFunction = MTLCompareFunctionLess;
		depthDesc.depthWriteEnabled = desc.depth == DepthMode::Write;
	}
	depth = [GetMetalDevice() newDepthStencilStateWithDescriptor:depthDesc];

	NSError* error = nil;
	state = [GetMetalDevice() newRenderPipelineStateWithDescriptor:pipeline error:&error];
	if (!state)
		throw std::runtime_error(std::filesystem::path(desc.shader).string() + ": " + (error ? error.localizedDescription.UTF8String : "no pipeline"));
}
