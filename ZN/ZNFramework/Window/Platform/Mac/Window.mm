#include "Window.h"
#include "ZNFramework/Window/Platform/WindowPlatform.h"
#include <cmath>
#include <stdexcept>

using namespace ZNFramework;

@interface ZNWindowDelegate : NSObject <NSWindowDelegate>
{
@public
	ZNFramework::Window* owner;
}
@end

@implementation ZNWindowDelegate
- (void)windowDidResize:(NSNotification*)notification { owner->OnResize(); }
- (void)windowDidChangeBackingProperties:(NSNotification*)notification { owner->OnResize(); }
- (void)windowDidResignKey:(NSNotification*)notification { owner->OnFocusLost(); }
- (void)windowWillClose:(NSNotification*)notification { owner->OnClose(); }
@end

namespace
{
	// By place on the keyboard, so it does not matter which language is typed.
	KEY_TYPE ToKeyType(unsigned short code)
	{
		switch (code)
		{
		case 0:  return KEY_TYPE::KEY_A;   case 11: return KEY_TYPE::KEY_B;   case 8:  return KEY_TYPE::KEY_C;
		case 2:  return KEY_TYPE::KEY_D;   case 14: return KEY_TYPE::KEY_E;   case 3:  return KEY_TYPE::KEY_F;
		case 5:  return KEY_TYPE::KEY_G;   case 4:  return KEY_TYPE::KEY_H;   case 34: return KEY_TYPE::KEY_I;
		case 38: return KEY_TYPE::KEY_J;   case 40: return KEY_TYPE::KEY_K;   case 37: return KEY_TYPE::KEY_L;
		case 46: return KEY_TYPE::KEY_M;   case 45: return KEY_TYPE::KEY_N;   case 31: return KEY_TYPE::KEY_O;
		case 35: return KEY_TYPE::KEY_P;   case 12: return KEY_TYPE::KEY_Q;   case 15: return KEY_TYPE::KEY_R;
		case 1:  return KEY_TYPE::KEY_S;   case 17: return KEY_TYPE::KEY_T;   case 32: return KEY_TYPE::KEY_U;
		case 9:  return KEY_TYPE::KEY_V;   case 13: return KEY_TYPE::KEY_W;   case 7:  return KEY_TYPE::KEY_X;
		case 16: return KEY_TYPE::KEY_Y;   case 6:  return KEY_TYPE::KEY_Z;

		case 29: return KEY_TYPE::KEY_0;   case 18: return KEY_TYPE::KEY_1;   case 19: return KEY_TYPE::KEY_2;
		case 20: return KEY_TYPE::KEY_3;   case 21: return KEY_TYPE::KEY_4;   case 23: return KEY_TYPE::KEY_5;
		case 22: return KEY_TYPE::KEY_6;   case 26: return KEY_TYPE::KEY_7;   case 28: return KEY_TYPE::KEY_8;
		case 25: return KEY_TYPE::KEY_9;

		case 123: return KEY_TYPE::KEY_LEFT;   case 124: return KEY_TYPE::KEY_RIGHT;
		case 125: return KEY_TYPE::KEY_DOWN;   case 126: return KEY_TYPE::KEY_UP;

		case 36: return KEY_TYPE::KEY_ENTER;   case 48: return KEY_TYPE::KEY_TAB;
		case 49: return KEY_TYPE::KEY_SPACE;   case 51: return KEY_TYPE::KEY_BACKSPACE;
		case 117: return KEY_TYPE::KEY_DELETE; case 115: return KEY_TYPE::KEY_HOME;
		case 119: return KEY_TYPE::KEY_END;
		case 53: return KEY_TYPE::KEY_ESC;     case 120: return KEY_TYPE::KEY_F2;
		case 43: return KEY_TYPE::KEY_COMMA;   case 47: return KEY_TYPE::KEY_PERIOD;
		case 44: return KEY_TYPE::KEY_SLASH;   case 41: return KEY_TYPE::KEY_SEMICOLON;
		default: return KEY_TYPE::KEY_UNKNOWN;
		}
	}

	// Cmd+Q is a menu entry on the Mac, so there has to be a menu.
	void AddMenu()
	{
		NSMenu* entries = [[NSMenu alloc] init];
		[entries addItemWithTitle:@"Quit" action:@selector(performClose:) keyEquivalent:@"q"];
		NSMenuItem* application = [[NSMenuItem alloc] init];
		application.submenu = entries;
		NSMenu* bar = [[NSMenu alloc] init];
		[bar addItem:application];
		NSApp.mainMenu = bar;
	}
}

ZNWindow* WindowPlatform::Create()
{
	return new Window();
}

Window::~Window()
{
	Destroy();
}

void Window::Create(uint32 inWidth, uint32 inHeight)
{
	[NSApplication sharedApplication];
	[NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
	AddMenu();
	[NSApp finishLaunching];

	// A window is measured in points, which are two pixels wide on most Macs.
	const CGFloat scale = NSScreen.mainScreen ? NSScreen.mainScreen.backingScaleFactor : 1.0;
	window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, inWidth / scale, inHeight / scale)
	                                     styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
	                                               NSWindowStyleMaskMiniaturizable | NSWindowStyleMaskResizable
	                                       backing:NSBackingStoreBuffered
	                                         defer:NO];
	if (!window)
		throw std::runtime_error("could not make a window");
	window.releasedWhenClosed = NO;
	window.acceptsMouseMovedEvents = YES;
	window.contentMinSize = NSMakeSize(160, 90);

	layer = [CAMetalLayer layer];
	const CGColorSpaceRef colors = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);   // or the display makes them stronger
	layer.colorspace = colors;
	CGColorSpaceRelease(colors);
	window.contentView.layer = layer;
	window.contentView.wantsLayer = YES;

	delegate = [[ZNWindowDelegate alloc] init];
	delegate->owner = this;
	window.delegate = delegate;

	OnResize();
	SetTitle("ZNEngine");
	[window center];
	Show();
	ZNWindowContext::GetInstance().SetWindow(this);
}

void Window::Destroy()
{
	if (!window)
		return;
	window.delegate = nil;
	[window close];
	window = nil;
	layer = nil;
	delegate = nil;
	closed = true;
}

void Window::Show()
{
	[window makeKeyAndOrderFront:nil];
	[NSApp activateIgnoringOtherApps:YES];
}

void Window::Hide()
{
	[window orderOut:nil];
}

void Window::SetTitle(const char* title)
{
	window.title = [NSString stringWithUTF8String:title];
}

bool Window::PollEvents()
{
	while (NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskAny untilDate:NSDate.distantPast inMode:NSDefaultRunLoopMode dequeue:YES])
	{
		if (HandleKey(event))
			continue;   // or the Mac beeps, as nothing in the window takes text
		HandleMouse(event);
		[NSApp sendEvent:event];
	}
	isMinimized = window.miniaturized;
	return !closed;
}

void Window::OnResize()
{
	const CGFloat scale = window.backingScaleFactor;
	const NSSize  points = window.contentView.bounds.size;
	const uint32  newWidth = static_cast<uint32>(std::lround(points.width * scale));
	const uint32  newHeight = static_cast<uint32>(std::lround(points.height * scale));
	if (newWidth == 0 || newHeight == 0 || (newWidth == width && newHeight == height))
		return;

	width = newWidth;
	height = newHeight;
	layer.contentsScale = scale;
	layer.drawableSize = CGSizeMake(width, height);
	for (const auto& [key, handler] : resizeEventHandlers)
		if (handler)
			handler(width, height);
}

void Window::OnFocusLost()
{
	// Keys let go in another window are not reported here.
	for (bool& down : keyStates)
		down = false;
}

bool Window::HandleKey(NSEvent* event)
{
	if (event.type == NSEventTypeFlagsChanged)
	{
		SetKey(KEY_TYPE::KEY_SHIFT, event.modifierFlags & NSEventModifierFlagShift, false);
		SetKey(KEY_TYPE::KEY_CONTROL, event.modifierFlags & NSEventModifierFlagControl, false);
		SetKey(KEY_TYPE::KEY_ALT, event.modifierFlags & NSEventModifierFlagOption, false);
		return false;
	}
	const bool down = event.type == NSEventTypeKeyDown;
	if (!down && event.type != NSEventTypeKeyUp)
		return false;
	if (down && (event.modifierFlags & NSEventModifierFlagCommand))
		return false;   // for the menu
	SetKey(ToKeyType(event.keyCode), down, down && event.ARepeat);
	if (down && onText)
		onText(event.characters.UTF8String);
	return true;
}

void Window::SetKey(KEY_TYPE key, bool down, bool repeated)
{
	bool& state = keyStates[static_cast<int>(key)];
	if (state == down && !repeated)
		return;
	state = down;
	const KeyboardEvent event = { key, !down ? KEY_STATE::UP : repeated ? KEY_STATE::PRESS : KEY_STATE::DOWN };
	for (const auto& [owner, handler] : keyboardEventHandlers)
		if (handler)
			handler(event);
}

void Window::HandleMouse(NSEvent* event)
{
	if (event.type == NSEventTypeScrollWheel)
	{
		const float lines = event.hasPreciseScrollingDeltas ? 0.05f : 1.0f;   // fingers scroll in points
		if (onWheel && event.window == window)
			onWheel(lines * static_cast<float>(event.scrollingDeltaX), lines * static_cast<float>(event.scrollingDeltaY));
		return;
	}

	if (event.type == NSEventTypeMagnify)
	{
		// Two fingers apart: closer, like a wheel. Twice as fast as the fingers, it can be a long way.
		constexpr double kSpeed = 2.0, kNotch = 1.25;
		if (onWheel && event.window == window && event.magnification > -0.9)
			onWheel(0.0f, static_cast<float>(kSpeed * std::log(1.0 + event.magnification) / std::log(kNotch)));
		return;
	}

	MouseEvent mouse = { MOUSE_TYPE::UNKNOWN, MOUSE_STATE::NONE, 0, 0 };
	switch (event.type)
	{
	case NSEventTypeLeftMouseDown:  mouse.type = MOUSE_TYPE::LBUTTON; mouse.state = MOUSE_STATE::DOWN; break;
	case NSEventTypeLeftMouseUp:    mouse.type = MOUSE_TYPE::LBUTTON; mouse.state = MOUSE_STATE::UP; break;
	case NSEventTypeRightMouseDown: mouse.type = MOUSE_TYPE::RBUTTON; mouse.state = MOUSE_STATE::DOWN; break;
	case NSEventTypeRightMouseUp:   mouse.type = MOUSE_TYPE::RBUTTON; mouse.state = MOUSE_STATE::UP; break;
	case NSEventTypeMouseMoved:
	case NSEventTypeLeftMouseDragged:
	case NSEventTypeRightMouseDragged: mouse.state = MOUSE_STATE::MOVE; break;
	default: return;
	}
	if (event.window != window)
		return;

	// The Mac counts from the bottom.
	const CGFloat scale = window.backingScaleFactor;
	const NSPoint at = event.locationInWindow;
	mouse.x = static_cast<int>(std::floor(at.x * scale));
	mouse.y = static_cast<int>(height) - static_cast<int>(std::ceil(at.y * scale));
	if (mouse.state == MOUSE_STATE::DOWN && (mouse.x < 0 || mouse.y < 0 || mouse.x >= static_cast<int>(width) || mouse.y >= static_cast<int>(height)))
		return;   // on the title bar
	for (const auto& [owner, handler] : mouseEventHandlers)
		if (handler)
			handler(mouse);
}
