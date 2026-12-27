#ifdef _WIN32
#include "ImGuiLayer.h"
#include "imgui.h"
#include "imgui_impl_dx12.h"
#include "imgui_impl_win32.h"
#include <filesystem>
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Graphics/Platform/Direct3D12/CommandQueue.h"

using namespace ZNFramework;
using namespace ZNFramework::Platform::Direct3D;

void ImGuiLayer::Init(HWND hwnd, ID3D12Device* device, ID3D12CommandQueue* commandQueue, int bufferCount, DXGI_FORMAT rtvFormat)
{
	D3D12_DESCRIPTOR_HEAP_DESC desc = {};
	desc.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	desc.NumDescriptors = kHeapSize;
	desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	ThrowIfFailed(device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&srvHeap)));

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
	io.ConfigWindowsMoveFromTitleBarOnly = true;
	ApplyLook();

	ImGui_ImplWin32_Init(hwnd);

	ImGui_ImplDX12_InitInfo initInfo;
	initInfo.Device           = device;
	initInfo.CommandQueue     = commandQueue;
	initInfo.NumFramesInFlight = bufferCount;
	initInfo.RTVFormat        = rtvFormat;
	initInfo.DSVFormat        = DXGI_FORMAT_UNKNOWN;
	initInfo.SrvDescriptorHeap = srvHeap.Get();
	// Two font textures exist for a moment when the font grows, so one fixed place is not enough.
	initInfo.UserData = this;
	initInfo.SrvDescriptorAllocFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE* cpu, D3D12_GPU_DESCRIPTOR_HANDLE* gpu) {
		ImGuiLayer& layer = *static_cast<ImGuiLayer*>(info->UserData);
		int own = 0;
		while (own < kHeapSize - kFirstOwn - 1 && layer.ownUsed[own])
			++own;
		layer.ownUsed[own] = true;
		const UINT size = info->Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		cpu->ptr = layer.srvHeap->GetCPUDescriptorHandleForHeapStart().ptr + static_cast<SIZE_T>(size) * (kFirstOwn + own);
		gpu->ptr = layer.srvHeap->GetGPUDescriptorHandleForHeapStart().ptr + static_cast<UINT64>(size) * (kFirstOwn + own);
	};
	initInfo.SrvDescriptorFreeFn = [](ImGui_ImplDX12_InitInfo* info, D3D12_CPU_DESCRIPTOR_HANDLE cpu, D3D12_GPU_DESCRIPTOR_HANDLE) {
		ImGuiLayer& layer = *static_cast<ImGuiLayer*>(info->UserData);
		const UINT size = info->Device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
		layer.ownUsed[(cpu.ptr - layer.srvHeap->GetCPUDescriptorHandleForHeapStart().ptr) / size - kFirstOwn] = false;
	};
	ImGui_ImplDX12_Init(&initInfo);
}

// Dark and flat, with one color for what is on, and the font of Windows.
void ImGuiLayer::ApplyLook()
{
	ImGui::StyleColorsDark();
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowPadding = ImVec2(14.0f, 12.0f);
	style.FramePadding = ImVec2(10.0f, 3.0f);
	style.ItemSpacing = ImVec2(8.0f, 6.0f);
	style.CellPadding = ImVec2(4.0f, 2.0f);
	style.WindowRounding = style.PopupRounding = 8.0f;
	style.FrameRounding = style.GrabRounding = style.ChildRounding = 5.0f;
	style.WindowBorderSize = style.PopupBorderSize = 0.0f;
	style.GrabMinSize = 4.0f;
	style.ScrollbarSize = 10.0f;

	const ImVec4 back(0.090f, 0.098f, 0.114f, 0.95f), field(0.165f, 0.180f, 0.208f, 1.0f), over(0.230f, 0.250f, 0.290f, 1.0f), lit(0.184f, 0.435f, 0.816f, 1.0f);
	ImVec4* color = style.Colors;
	color[ImGuiCol_Text] = ImVec4(0.90f, 0.91f, 0.92f, 1.0f);
	color[ImGuiCol_TextDisabled] = ImVec4(0.60f, 0.63f, 0.67f, 1.0f);
	color[ImGuiCol_WindowBg] = back;
	color[ImGuiCol_PopupBg] = ImVec4(0.137f, 0.149f, 0.173f, 0.98f);
	color[ImGuiCol_ChildBg] = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
	color[ImGuiCol_TitleBg] = color[ImGuiCol_TitleBgActive] = back;
	color[ImGuiCol_FrameBg] = color[ImGuiCol_Button] = color[ImGuiCol_Header] = color[ImGuiCol_TableHeaderBg] = field;
	color[ImGuiCol_FrameBgHovered] = color[ImGuiCol_FrameBgActive] = color[ImGuiCol_ButtonHovered] = color[ImGuiCol_HeaderHovered] = over;
	color[ImGuiCol_ButtonActive] = color[ImGuiCol_HeaderActive] = color[ImGuiCol_CheckboxSelectedBg] = lit;
	color[ImGuiCol_CheckMark] = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
	color[ImGuiCol_SliderGrab] = ImVec4(0.45f, 0.66f, 0.96f, 1.0f);
	color[ImGuiCol_SliderGrabActive] = ImVec4(0.75f, 0.86f, 1.0f, 1.0f);
	color[ImGuiCol_PlotHistogram] = ImVec4(lit.x, lit.y, lit.z, 0.6f);   // what is filled
	color[ImGuiCol_Separator] = over;

	wchar_t windows[MAX_PATH] = {};
	GetWindowsDirectoryW(windows, MAX_PATH);
	const std::filesystem::path font = std::filesystem::path(windows) / L"Fonts" / L"segoeui.ttf";
	std::error_code none;
	ImGuiIO& io = ImGui::GetIO();
	if (!std::filesystem::exists(font, none) || !io.Fonts->AddFontFromFileTTF(font.string().c_str(), 20.0f))
		io.Fonts->AddFontDefault();
}

void ImGuiLayer::BeginFrame()
{
	ImGui_ImplDX12_NewFrame();
	ImGui_ImplWin32_NewFrame();
	ImGui::NewFrame();
}

void ImGuiLayer::EndFrame()
{
	ImGui::Render();
	CommandQueue* cmdQueue = ZNGraphicsContext::GetInstance().GetAs<CommandQueue>();
	ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cmdQueue->CommandList());
}

ImTextureID ImGuiLayer::AllocateTexture(ID3D12Device* device, D3D12_CPU_DESCRIPTOR_HANDLE srcSrv)
{
	UINT descriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	D3D12_CPU_DESCRIPTOR_HANDLE destCpu = srvHeap->GetCPUDescriptorHandleForHeapStart();
	destCpu.ptr += (SIZE_T)(descriptorSize * nextTextureSlot);
	device->CopyDescriptorsSimple(1, destCpu, srcSrv, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = srvHeap->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)(descriptorSize * nextTextureSlot);

	nextTextureSlot++;
	return (ImTextureID)gpuHandle.ptr;
}

ImTextureID ImGuiLayer::AllocateGrayscaleTexture(ID3D12Device* device, ID3D12Resource* resource, DXGI_FORMAT format)
{
	UINT descriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	D3D12_CPU_DESCRIPTOR_HANDLE destCpu = srvHeap->GetCPUDescriptorHandleForHeapStart();
	destCpu.ptr += (SIZE_T)(descriptorSize * nextTextureSlot);

	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = format;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = 1;
	// Replicate R channel into G and B so single-channel textures display as grayscale
	srvDesc.Shader4ComponentMapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 0, 0, D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1);
	device->CreateShaderResourceView(resource, &srvDesc, destCpu);

	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = srvHeap->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)(descriptorSize * nextTextureSlot);

	nextTextureSlot++;
	return (ImTextureID)gpuHandle.ptr;
}

ImTextureID ImGuiLayer::SetTexture(ID3D12Device* device, D3D12_CPU_DESCRIPTOR_HANDLE srcSrv, int slot)
{
	UINT descriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	D3D12_CPU_DESCRIPTOR_HANDLE destCpu = srvHeap->GetCPUDescriptorHandleForHeapStart();
	destCpu.ptr += (SIZE_T)(descriptorSize * slot);
	device->CopyDescriptorsSimple(1, destCpu, srcSrv, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = srvHeap->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)(descriptorSize * slot);
	return (ImTextureID)gpuHandle.ptr;
}

ImTextureID ImGuiLayer::SetGrayscaleTexture(ID3D12Device* device, ID3D12Resource* resource, DXGI_FORMAT format, int slot)
{
	UINT descriptorSize = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	D3D12_CPU_DESCRIPTOR_HANDLE destCpu = srvHeap->GetCPUDescriptorHandleForHeapStart();
	destCpu.ptr += (SIZE_T)(descriptorSize * slot);
	D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
	srvDesc.Format = format;
	srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
	srvDesc.Texture2D.MipLevels = 1;
	srvDesc.Shader4ComponentMapping = D3D12_ENCODE_SHADER_4_COMPONENT_MAPPING(0, 0, 0, D3D12_SHADER_COMPONENT_MAPPING_FORCE_VALUE_1);
	device->CreateShaderResourceView(resource, &srvDesc, destCpu);
	D3D12_GPU_DESCRIPTOR_HANDLE gpuHandle = srvHeap->GetGPUDescriptorHandleForHeapStart();
	gpuHandle.ptr += (UINT64)(descriptorSize * slot);
	return (ImTextureID)gpuHandle.ptr;
}

void ImGuiLayer::Shutdown()
{
	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();
}
#endif
