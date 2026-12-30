#pragma once
#import <Cocoa/Cocoa.h>
#import <QuartzCore/CAMetalLayer.h>
#include "ZNFramework/Window/ZNInputDef.h"
#include "ZNFramework/Window/ZNWindow.h"

@class ZNWindowDelegate;

namespace ZNFramework
{
	// For .mm files only. Sizes and mouse positions are in pixels, as on Windows.
	class Window : public ZNWindow
	{
	public:
		Window() = default;
		~Window();

		void Create(uint32 width, uint32 height) override;
		void Destroy() override;
		void Show() override;
		void Hide() override;

		uint32 Width() const override  { return width; }
		uint32 Height() const override { return height; }
		void*  PlatformHandle() const override { return (__bridge void*)window; }
		bool   IsKeyDown(int key) const override { return key >= 0 && key < 256 && keyStates[key]; }

		void SetTitle(const char* title);
		// Hands out what happened since the last call. False once the window was closed.
		bool PollEvents();
		bool HasFocus() const { return window.keyWindow; }
		// What was typed, and how far the wheel or two fingers scrolled, in lines. Fingers that move apart count as
		// a wheel too. For ImGui.
		std::function<void(const char*)>  onText;
		std::function<void(float, float)> onWheel;
		// Where Metal draws.
		CAMetalLayer* GetLayer() const { return layer; }

		// Called by the delegate.
		void OnResize();
		void OnFocusLost();
		void OnClose() { closed = true; }

	private:
		bool HandleKey(NSEvent* event);   // true if it was for the engine
		void HandleMouse(NSEvent* event);
		void SetKey(KEY_TYPE key, bool down, bool repeated);

		NSWindow*         window = nil;
		CAMetalLayer*     layer = nil;
		ZNWindowDelegate* delegate = nil;
		uint32 width = 0, height = 0;
		bool   keyStates[256] = {};   // by KEY_TYPE, which are the Windows numbers
		bool   closed = false;
	};
}
