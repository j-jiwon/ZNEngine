#pragma once
#include "ZNFramework/Graphics/ZNShader.h"
#include "D3D12Utils.h"

using namespace std;

namespace ZNFramework
{
	class Shader : public ZNShader
	{
	public:
		void Load(const std::filesystem::path& path) override;
		void Bind() override;
		// The one that is never shown as wires.
		ID3D12PipelineState* GetFilledState();

		void SetRenderTargetFormats(uint32 numRenderTargets, const DXGI_FORMAT* formats);
		void DisableDepthTest() override;
		void DisableDepthWrite() override;
		void HideBackFaces() override;
		void TargetSceneColor() override;
		void ReadScene() override { readsScene = true; }
		bool ReadsScene() const override { return readsScene; }
		void EnableAlphaBlend() override;
		// Pure additive (src + dst), ignoring alpha — used to combine bloom mip levels.
		void EnableAdditiveBlend() override;

	private:
		ComPtr<ID3DBlob> CompileShader(const wstring& path, const string& name, const string& version);
		ComPtr<ID3D12PipelineState> CreateWireframePSO();
		void RebuildPSO();   // (re)create the main + wireframe PSO from pipelineDesc

	private:
		ComPtr<ID3DBlob> vsBlob;
		ComPtr<ID3DBlob> psBlob;
		ComPtr<ID3D12PipelineState>	pipelineState;
		ComPtr<ID3D12PipelineState>	pipelineStateWireframe;
		D3D12_GRAPHICS_PIPELINE_STATE_DESC pipelineDesc = {};
		std::string sourcePath;
		bool readsScene = false;

		// Store input layout descriptors to keep them valid
		std::vector<D3D12_INPUT_ELEMENT_DESC> inputElementDescs;
	};
}
