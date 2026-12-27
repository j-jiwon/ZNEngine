#include "Pipeline.h"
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
{
	MTLRenderPipelineDescriptor* pipeline = [[MTLRenderPipelineDescriptor alloc] init];
	pipeline.vertexFunction = LoadFunction(desc.shader, ".vert.metal", @"VS_Main");
	pipeline.fragmentFunction = LoadFunction(desc.shader, ".frag.metal", @"PS_Main");

	MTLRenderPipelineColorAttachmentDescriptor* target = pipeline.colorAttachments[0];
	target.pixelFormat = ToMetal(desc.target);
	if (desc.blend == BlendMode::Add)
	{
		target.blendingEnabled = YES;
		target.sourceRGBBlendFactor = MTLBlendFactorOne;
		target.destinationRGBBlendFactor = MTLBlendFactorOne;
		target.sourceAlphaBlendFactor = MTLBlendFactorOne;
		target.destinationAlphaBlendFactor = MTLBlendFactorOne;
	}

	NSError* error = nil;
	state = [GetMetalDevice() newRenderPipelineStateWithDescriptor:pipeline error:&error];
	if (!state)
		throw std::runtime_error(std::filesystem::path(desc.shader).string() + ": " + (error ? error.localizedDescription.UTF8String : "no pipeline"));
}
