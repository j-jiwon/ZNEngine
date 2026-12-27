#include "ImGuiLayer.h"
#include "ZNFramework/Graphics/Platform/Metal/MetalUtils.h"
#include "ZNFramework/UI/ImGuiSetup.h"
#include "ZNFramework/Window/Platform/Mac/Window.h"
#include <imgui.h>
#include <imgui_impl_metal.h>
#include <algorithm>
#include <string>

using namespace ZNFramework;

namespace
{
	ImGuiKey ToImGui(KEY_TYPE key)
	{
		if (key >= KEY_TYPE::KEY_A && key <= KEY_TYPE::KEY_Z)
			return static_cast<ImGuiKey>(ImGuiKey_A + static_cast<int>(key) - static_cast<int>(KEY_TYPE::KEY_A));
		if (key >= KEY_TYPE::KEY_0 && key <= KEY_TYPE::KEY_9)
			return static_cast<ImGuiKey>(ImGuiKey_0 + static_cast<int>(key) - static_cast<int>(KEY_TYPE::KEY_0));
		switch (key)
		{
		case KEY_TYPE::KEY_LEFT:      return ImGuiKey_LeftArrow;
		case KEY_TYPE::KEY_RIGHT:     return ImGuiKey_RightArrow;
		case KEY_TYPE::KEY_UP:        return ImGuiKey_UpArrow;
		case KEY_TYPE::KEY_DOWN:      return ImGuiKey_DownArrow;
		case KEY_TYPE::KEY_TAB:       return ImGuiKey_Tab;
		case KEY_TYPE::KEY_ENTER:     return ImGuiKey_Enter;
		case KEY_TYPE::KEY_SPACE:     return ImGuiKey_Space;
		case KEY_TYPE::KEY_BACKSPACE: return ImGuiKey_Backspace;
		case KEY_TYPE::KEY_DELETE:    return ImGuiKey_Delete;
		case KEY_TYPE::KEY_HOME:      return ImGuiKey_Home;
		case KEY_TYPE::KEY_END:       return ImGuiKey_End;
		case KEY_TYPE::KEY_ESC:       return ImGuiKey_Escape;
		case KEY_TYPE::KEY_F2:        return ImGuiKey_F2;
		case KEY_TYPE::KEY_SHIFT:     return ImGuiMod_Shift;
		case KEY_TYPE::KEY_CONTROL:   return ImGuiMod_Ctrl;
		case KEY_TYPE::KEY_ALT:       return ImGuiMod_Alt;
		default:                      return ImGuiKey_None;
		}
	}

	const char* GetClipboard(ImGuiContext*)
	{
		static std::string text;
		NSString* content = [NSPasteboard.generalPasteboard stringForType:NSPasteboardTypeString];
		text = content ? content.UTF8String : "";
		return text.c_str();
	}

	void SetClipboard(ImGuiContext*, const char* text)
	{
		[NSPasteboard.generalPasteboard clearContents];
		[NSPasteboard.generalPasteboard setString:[NSString stringWithUTF8String:text] forType:NSPasteboardTypeString];
	}
}

void ImGuiLayer::Init(Window& inWindow)
{
	window = &inWindow;
	SetUpImGui("/System/Library/Fonts/Supplemental/Arial.ttf");
	ImGui::GetIO().BackendPlatformName = "ZNEngine Mac window";
	ImGui::GetPlatformIO().Platform_GetClipboardTextFn = GetClipboard;
	ImGui::GetPlatformIO().Platform_SetClipboardTextFn = SetClipboard;
	ImGui_ImplMetal_Init(GetMetalDevice());

	window->AddEventHandler(this, nullptr,
		[](MouseEvent event)
		{
			ImGuiIO& io = ImGui::GetIO();
			io.AddMousePosEvent(static_cast<float>(event.x), static_cast<float>(event.y));
			if (event.type == MOUSE_TYPE::LBUTTON || event.type == MOUSE_TYPE::RBUTTON)
				io.AddMouseButtonEvent(event.type == MOUSE_TYPE::LBUTTON ? ImGuiMouseButton_Left : ImGuiMouseButton_Right,
				                       event.state == MOUSE_STATE::DOWN);
		},
		[](KeyboardEvent event)
		{
			const ImGuiKey key = ToImGui(event.type);
			if (key != ImGuiKey_None)
				ImGui::GetIO().AddKeyEvent(key, event.state != KEY_STATE::UP);
		});
	window->onText = [](const char* text) { ImGui::GetIO().AddInputCharactersUTF8(text); };
	window->onWheel = [](float x, float y) { ImGui::GetIO().AddMouseWheelEvent(x, y); };
}

void ImGuiLayer::Shutdown()
{
	window->RemoveEventHandler(this);
	window->onText = nullptr;
	window->onWheel = nullptr;
	ImGui_ImplMetal_Shutdown();
	ImGui::DestroyContext();
}

void ImGuiLayer::SetTarget(id<MTLCommandBuffer> inFrame, id<MTLTexture> target)
{
	frame = inFrame;
	pass = [MTLRenderPassDescriptor renderPassDescriptor];
	pass.colorAttachments[0].texture = target;
	pass.colorAttachments[0].loadAction = MTLLoadActionLoad;
	pass.colorAttachments[0].storeAction = MTLStoreActionStore;
}

void ImGuiLayer::BeginFrame()
{
	ImGuiIO& io = ImGui::GetIO();
	io.DisplaySize = ImVec2(static_cast<float>(window->Width()), static_cast<float>(window->Height()));
	const double now = NSProcessInfo.processInfo.systemUptime;
	io.DeltaTime = lastTime > 0.0 ? std::max(1e-4f, static_cast<float>(now - lastTime)) : 1.0f / 60.0f;
	lastTime = now;
	if (focused != window->HasFocus())   // or keys that are let go elsewhere stay down
	{
		focused = !focused;
		io.AddFocusEvent(focused);
	}

	ImGui_ImplMetal_NewFrame(pass);
	ImGui::NewFrame();
}

void ImGuiLayer::EndFrame()
{
	ImGui::Render();
	id<MTLRenderCommandEncoder> commands = [frame renderCommandEncoderWithDescriptor:pass];
	ImGui_ImplMetal_RenderDrawData(ImGui::GetDrawData(), frame, commands);
	[commands endEncoding];
	frame = nil;
	pass = nil;
}
