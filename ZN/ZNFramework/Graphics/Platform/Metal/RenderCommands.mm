#include "RenderCommands.h"
#include "CubeTexture.h"
#include "Mesh.h"
#include "Pipeline.h"
#include "RenderTexture.h"
#include "Texture.h"
#include <cstring>
#include <stdexcept>
#include <cmath>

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

void RenderCommands::Begin(ZNRenderTexture& target, bool clear)
{
	Start(static_cast<RenderTexture&>(target).BeginPass(clear));
}

void RenderCommands::Begin(const std::vector<ZNRenderTexture*>& targets, ZNRenderTexture* depth, bool clear)
{
	MTLRenderPassDescriptor* desc = [MTLRenderPassDescriptor renderPassDescriptor];
	for (size_t i = 0; i < targets.size(); ++i)
		static_cast<RenderTexture*>(targets[i])->AddColor(desc, static_cast<uint32>(i), clear);
	if (depth)
		static_cast<RenderTexture*>(depth)->AddDepth(desc, clear);
	Start(desc);
}

void RenderCommands::Begin(ZNCubeTexture& target, uint32 side, uint32 mip)
{
	Start(static_cast<CubeTexture&>(target).BeginPass(side, mip));
}

void RenderCommands::Begin(ZNCubeTexture& target, uint32 side, ZNRenderTexture& depth)
{
	MTLRenderPassDescriptor* desc = static_cast<CubeTexture&>(target).BeginPass(side, 0);
	desc.colorAttachments[0].loadAction = MTLLoadActionLoad;
	static_cast<RenderTexture&>(depth).AddDepth(desc, true);
	Start(desc);
}

void RenderCommands::Start(MTLRenderPassDescriptor* desc)
{
	pass = [frame renderCommandEncoderWithDescriptor:desc];
	if (area[0] > 0.0f || area[1] > 0.0f || area[2] < 1.0f || area[3] < 1.0f)
	{
		MTLRenderPassAttachmentDescriptor* into = desc.colorAttachments[0].texture ? static_cast<MTLRenderPassAttachmentDescriptor*>(desc.colorAttachments[0]) : desc.depthAttachment;
		const float width = static_cast<float>(into.texture.width >> into.level), height = static_cast<float>(into.texture.height >> into.level);
		const NSUInteger left = static_cast<NSUInteger>(std::floor(area[0] * width)), top = static_cast<NSUInteger>(std::floor(area[1] * height));
		[pass setScissorRect:MTLScissorRect{ left, top, static_cast<NSUInteger>(std::ceil(area[2] * width)) - left, static_cast<NSUInteger>(std::ceil(area[3] * height)) - top }];
	}

	// s0, s1, s2: the same as in the D3D12 RootSignature.
	static id<MTLSamplerState> samplers[] = {
		MakeSampler(MTLSamplerAddressModeRepeat, 16, false),
		MakeSampler(MTLSamplerAddressModeClampToBorderColor, 1, true),
		MakeSampler(MTLSamplerAddressModeClampToEdge, 1, false) };
	for (NSUInteger i = 0; i < 3; ++i)
	{
		[pass setVertexSamplerState:samplers[i] atIndex:i];
		[pass setFragmentSamplerState:samplers[i] atIndex:i];
	}
}

void RenderCommands::SetArea(float left, float top, float right, float bottom)
{
	area[0] = left;
	area[1] = top;
	area[2] = right;
	area[3] = bottom;
}

void RenderCommands::End()
{
	[pass endEncoding];
	pass = nil;
}

void RenderCommands::Copy(ZNRenderTexture& from, ZNRenderTexture& to)
{
	id<MTLBlitCommandEncoder> blit = [frame blitCommandEncoder];
	[blit copyFromTexture:static_cast<RenderTexture&>(from).GetTexture() toTexture:static_cast<RenderTexture&>(to).GetTexture()];
	[blit endEncoding];
	static_cast<RenderTexture&>(to).SetFilled();
}

void RenderCommands::SetPipeline(const ZNPipeline& pipeline)
{
	const Pipeline& own = static_cast<const Pipeline&>(pipeline);
	[pass setRenderPipelineState:own.GetState()];
	[pass setDepthStencilState:own.GetDepth()];
	[pass setFrontFacingWinding:MTLWindingCounterClockwise];
	[pass setCullMode:own.HidesBackFaces() ? MTLCullModeBack : MTLCullModeNone];
	[pass setTriangleFillMode:own.IsWireframe() ? MTLTriangleFillModeLines : MTLTriangleFillModeFill];
}

void RenderCommands::Bind(id<MTLTexture> texture, uint32 slot)
{
	[pass setVertexTexture:texture atIndex:slot];
	[pass setFragmentTexture:texture atIndex:slot];
}

void RenderCommands::SetTexture(uint32 slot, ZNRenderTexture& texture)
{
	Bind(static_cast<RenderTexture&>(texture).GetTexture(), slot);
}

void RenderCommands::SetTexture(uint32 slot, const ZNTexture& texture)
{
	Bind(static_cast<const Texture&>(texture).GetTexture(), slot);
}

void RenderCommands::SetTexture(uint32 slot, const ZNCubeTexture& texture)
{
	Bind(static_cast<const CubeTexture&>(texture).GetTexture(), slot);
}

void RenderCommands::SetBuffer(uint32 slot, const void* data, uint32 stride, uint32 count)
{
	const NSUInteger bytes = static_cast<NSUInteger>(stride) * count;
	constexpr NSUInteger kMostInline = 4096;   // more needs a buffer, which the frame keeps until it is drawn
	if (bytes <= kMostInline)
	{
		[pass setVertexBytes:data length:bytes atIndex:slot];
		[pass setFragmentBytes:data length:bytes atIndex:slot];
		return;
	}
	id<MTLBuffer> buffer = [GetMetalDevice() newBufferWithBytes:data length:bytes options:MTLResourceStorageModeShared];
	[pass setVertexBuffer:buffer offset:0 atIndex:slot];
	[pass setFragmentBuffer:buffer offset:0 atIndex:slot];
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

void RenderCommands::Draw(const ZNMesh& mesh, uint32 instances)
{
	static_cast<const Mesh&>(mesh).Draw(pass, instances);
}
