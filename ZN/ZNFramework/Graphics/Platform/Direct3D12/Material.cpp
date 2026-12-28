#include "Material.h"
#include "Shader.h"
#include "RenderTexture.h"
#include "Texture.h"
#include "ConstantBuffer.h"
#include "TableDescriptorHeap.h"
#include "CommandQueue.h"
#include "GBufferManager.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Lights/ForwardLight.h"

using namespace ZNFramework;

namespace ZNFramework::Platform::Direct3D
{
	ZNMaterial* CreateMaterial()
	{
		return new Material();
	}

	// Shared 1x1 black placeholder, bound to any texture slot (t0~t2) that has no real
	// texture set. Without this, an unset slot in the per-object descriptor table keeps
	// whatever a *different* object previously wrote there (the table is a rotating pool,
	// not cleared between draws), so gbuffer.hlsli's Normal/ARM "no texture" heuristic
	// (dot(sample,sample) < 0.01) can see stale, unrelated texture data instead of black.
	static Texture* GetDefaultBlackTexture()
	{
		static Texture* tex = nullptr;
		if (!tex)
		{
			tex = new Texture();
			tex->InitSolidColor(0, 0, 0, 0);
		}
		return tex;
	}

	static Texture* GetDefaultWhiteTexture()
	{
		static Texture* tex = nullptr;
		if (!tex)
		{
			tex = new Texture();
			tex->InitSolidColor(255, 255, 255, 255);
		}
		return tex;
	}
}

void Material::Init()
{
	// Force creation now (during scene setup, before the render loop starts) rather than
	// lazily on first Bind() — GPU upload isn't meant to run mid-frame.
	Platform::Direct3D::GetDefaultBlackTexture();
	Platform::Direct3D::GetDefaultWhiteTexture();
}

void Material::Bind()
{
	CommandQueue* queue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
	bool isMRTMode = (queue->GetGBufferManager() != nullptr);
	bool isForwardPass = queue->IsForwardPass();

	// Bind shader (skip in MRT mode unless in forward pass)
	if (shader && (!isMRTMode || isForwardPass))
	{
		shader->Bind();
	}

	// Bind material parameters to constant buffer (b1)
	ConstantBuffer* constantBuffer = ZNGraphicsContext::GetInstance().GetAs<ConstantBuffer>();
	TableDescriptorHeap* tableDescHeap = ZNGraphicsContext::GetInstance().GetAs<TableDescriptorHeap>();

	MaterialParams paramsToUse = params;
	if (queue->GetViewMode() == ViewMode::Wireframe)
	{
		paramsToUse.albedoColor = queue->IsCurrentObjectSelected()
			? ZNVector4(1.0f, 0.85f, 0.0f, 1.0f)   // yellow — selected object
			: ZNVector4(0.55f, 0.55f, 0.55f, 1.0f); // gray — all others
		paramsToUse.metallic         = 0.0f;
		paramsToUse.roughness        = 1.0f;
		paramsToUse.useAlbedoTexture = 0.0f; // flat color only in wireframe
	}

	D3D12_CPU_DESCRIPTOR_HANDLE paramsHandle = constantBuffer->PushData(1, &paramsToUse, sizeof(paramsToUse));
	tableDescHeap->SetCBV(paramsHandle, CBV_REGISTER::b1);

	if (isForwardPass)   // read by forward_lit.hlsli
	{
		const ForwardLamps lamps = ForwardLamps::Current();
		tableDescHeap->SetCBV(constantBuffer->PushData(0, &lamps, sizeof(lamps)), CBV_REGISTER::b3);
	}

	// Material texture slot -> shader register. Not positional: t3 belongs to the instanced
	// GBuffer's world-matrix buffer and the forward pass's shadow map (both set in Mesh.cpp
	// before this runs), so Emissive takes t4.
	static constexpr SRV_REGISTER kTextureRegister[static_cast<size_t>(TextureType::Count)] = {
		SRV_REGISTER::t0, // Albedo
		SRV_REGISTER::t1, // Normal
		SRV_REGISTER::t2, // ARM
		SRV_REGISTER::t4, // Emissive — free in gbuffer.hlsli / gbuffer_instanced.hlsli
	};

	// Bind textures. Slots with no real texture get the shared black placeholder instead of
	// being skipped — the descriptor table is a rotating per-object pool, so a skipped slot
	// would otherwise keep whatever unrelated texture a prior draw left there.
	for (size_t i = 0; i < textures.size(); ++i)
	{
		// Forward shaders use t4 for IBL irradiance and have no emissive term.
		if (isForwardPass && i == static_cast<size_t>(TextureType::Emissive))
			continue;

		SRV_REGISTER srvRegister = kTextureRegister[i];
		if (i == 0 && albedoRendered)
			tableDescHeap->SetSRV(static_cast<RenderTexture*>(albedoRendered)->GetSRVCpuHandle(), SRV_REGISTER::t0);
		else if (textures[i])
			tableDescHeap->SetSRV(static_cast<const Texture*>(textures[i])->GetCpuHandle(), srvRegister);
		else
		{
			// Missing emissive maps use white so emissiveFactor can work on its own.
			Texture* fallback = i == static_cast<size_t>(TextureType::Emissive)
				? Platform::Direct3D::GetDefaultWhiteTexture()
				: Platform::Direct3D::GetDefaultBlackTexture();
			tableDescHeap->SetSRV(fallback->GetCpuHandle(), srvRegister);
		}
	}

	if (isForwardPass && ReadsScene())
	{
		tableDescHeap->SetSRV(queue->CopySceneForReading(), SRV_REGISTER::t0);
		tableDescHeap->SetSRV(queue->GetGBufferManager()->GetWorldPosSRV(), SRV_REGISTER::t1);
		tableDescHeap->SetSRV(queue->GetReflectionSRV(), SRV_REGISTER::t2);
	}
}
