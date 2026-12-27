#include "RenderCommands.h"
#include "Pipeline.h"
#include "RenderTexture.h"
#include <cstring>
#include <stdexcept>

using namespace ZNFramework;

namespace
{
	id<MTLSamplerState> MakeSampler(MTLSamplerAddressMode outside, NSUInteger anisotropy, bool compare)
	{
		MTLSamplerDescriptor* desc = [[MTLSamplerDescriptor alloc] init];
		desc.minFilter = MTLSamplerMinMagFilterLinear;
		desc.magFilter = MTLSamplerMinMagFilterLinear;
		desc.mipFilter = compare ? MTLSamplerMipFilterNearest : MTLSamplerMipFilterLinear;
		desc.maxAnisotropy = anisotropy;
		desc.sAddressMode = outside;
		desc.tAddressMode = outside;
		if (compare)
		{
			desc.compareFunction = MTLCompareFunctionLessEqual;
			desc.borderColor = MTLSamplerBorderColorOpaqueWhite;
		}
		return [GetMetalDevice() newSamplerStateWithDescriptor:desc];
	}
}

RenderCommands::RenderCommands(id<MTLCommandBuffer> inFrame)
	: frame(inFrame)
{}

void RenderCommands::Begin(ZNRenderTexture& target)
{
	pass = [frame renderCommandEncoderWithDescriptor:static_cast<RenderTexture&>(target).BeginPass()];

	// s0, s1, s2: the same as in the D3D12 RootSignature.
	static id<MTLSamplerState> samplers[] = {
		MakeSampler(MTLSamplerAddressModeRepeat, 16, false),
		MakeSampler(MTLSamplerAddressModeClampToBorderColor, 1, true),
		MakeSampler(MTLSamplerAddressModeClampToEdge, 1, false) };
	for (NSUInteger i = 0; i < 3; ++i)
		[pass setFragmentSamplerState:samplers[i] atIndex:i];
}

void RenderCommands::End()
{
	[pass endEncoding];
	pass = nil;
}

void RenderCommands::SetPipeline(const ZNPipeline& pipeline)
{
	[pass setRenderPipelineState:static_cast<const Pipeline&>(pipeline).GetState()];
}

void RenderCommands::SetTexture(uint32 slot, ZNRenderTexture& texture)
{
	[pass setFragmentTexture:static_cast<RenderTexture&>(texture).GetTexture() atIndex:slot];
}

void RenderCommands::SetConstants(uint32 slot, const void* data, uint32 bytes)
{
	// Always the full size: the block in the shader may be larger than what was given.
	unsigned char block[256] = {};
	if (bytes > sizeof(block))
		throw std::runtime_error("more than 256 bytes of constants");
	memcpy(block, data, bytes);
	[pass setVertexBytes:block length:sizeof(block) atIndex:slot];
	[pass setFragmentBytes:block length:sizeof(block) atIndex:slot];
}

void RenderCommands::Draw(uint32 vertices)
{
	[pass drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:vertices];
}
