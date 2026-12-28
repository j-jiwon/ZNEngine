#include "Mesh.h"
#include <cstddef>
#include <stdexcept>

using namespace ZNFramework;

namespace ZNFramework::Platform::Metal
{
	ZNMesh* CreateMesh()
	{
		return new Mesh();
	}
}

namespace
{
	// The last one there is: constants and buffers of the shaders count from 0.
	constexpr NSUInteger kVertexSlot = 30;

	template <typename T>
	id<MTLBuffer> MakeBuffer(const std::vector<T>& content)
	{
		id<MTLBuffer> buffer = [GetMetalDevice() newBufferWithBytes:content.data()
		                                                     length:content.size() * sizeof(T)
		                                                    options:MTLResourceStorageModeShared];
		if (!buffer)
			throw std::runtime_error("could not make a buffer for a mesh");
		return buffer;
	}
}

void Mesh::Init(const std::vector<Vertex>& vertexBuffer, const std::vector<uint32>& indexBuffer)
{
	MarkChanged(vertexBuffer);
	vertexCount = static_cast<uint32>(vertexBuffer.size());
	indexCount = static_cast<uint32>(indexBuffer.size());
	vertices = vertexCount ? MakeBuffer(vertexBuffer) : nil;
	indices = indexCount ? MakeBuffer(indexBuffer) : nil;
}

// Another buffer each time: the graphics card may still be drawing the last frame with the old one.
void Mesh::UpdateVertices(const std::vector<Vertex>& vertexBuffer)
{
	if (vertexBuffer.size() != vertexCount || vertexBuffer.empty())
		return;
	vertices = MakeBuffer(vertexBuffer);
	MarkChanged(vertexBuffer);
}

void Mesh::Render()
{
	throw std::runtime_error("Mesh::Render is not written for Metal, see ZNSceneDrawer");
}

void Mesh::RenderShadow(const ZNMatrix4&, ZNShader*)
{
	throw std::runtime_error("Mesh::RenderShadow is not written for Metal, see ZNSceneDrawer");
}

void Mesh::Draw(id<MTLRenderCommandEncoder> pass, uint32 instances) const
{
	if (!vertices || !indices || instances == 0)
		return;
	[pass setVertexBuffer:vertices offset:0 atIndex:kVertexSlot];
	[pass drawIndexedPrimitives:MTLPrimitiveTypeTriangle
	                 indexCount:indexCount
	                  indexType:MTLIndexTypeUInt32
	                indexBuffer:indices
	          indexBufferOffset:0
	              instanceCount:instances];
}

MTLVertexDescriptor* Mesh::Layout()
{
	// In the order in which the shaders name them, which is how they are numbered on the way to Metal.
	const struct { MTLVertexFormat format; size_t offset; } parts[] = {
		{ MTLVertexFormatFloat3, offsetof(Vertex, pos) },
		{ MTLVertexFormatFloat4, offsetof(Vertex, color) },
		{ MTLVertexFormatFloat2, offsetof(Vertex, uv) },
		{ MTLVertexFormatFloat3, offsetof(Vertex, normal) } };

	MTLVertexDescriptor* layout = [MTLVertexDescriptor vertexDescriptor];
	for (NSUInteger i = 0; i < 4; ++i)
	{
		layout.attributes[i].format = parts[i].format;
		layout.attributes[i].offset = parts[i].offset;
		layout.attributes[i].bufferIndex = kVertexSlot;
	}
	layout.layouts[kVertexSlot].stride = sizeof(Vertex);
	return layout;
}
