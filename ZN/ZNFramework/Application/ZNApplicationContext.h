#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include <functional>

namespace ZNFramework
{
	class ZNWindow;
	class ZNGraphicsDevice;
	class ZNScene;
	struct MouseEvent;
	struct KeyboardEvent;

	// Runs the frames of an application: takes the input, moves the scene on and has it drawn.
	class ZNApplicationContext
	{
	public:
		ZNApplicationContext() = default;
		virtual ~ZNApplicationContext() = default;

		virtual void Initialize(ZNWindow* window, ZNGraphicsDevice* device) = 0;
		virtual int MessageLoop() = 0;

		void SetScene(ZNScene* scene);
		ZNScene* GetScene() const { return currentScene; }

		// Called every frame once the scene is drawn, for the panels.
		void SetUI(std::function<void()> draw) { drawUI = std::move(draw); }

		// Called once, before the next frame. For what cannot be done while a frame is drawn.
		void DoBeforeNextFrame(std::function<void()> action) { beforeNextFrame = std::move(action); }

	protected:
		// For the platform to call. Input over a panel does not reach the scene.
		void OnMouseEvent(MouseEvent event);
		void OnKeyboardEvent(KeyboardEvent event);
		void UpdateScene(float seconds);
		void FitCamera(uint32 width, uint32 height);

		ZNScene* currentScene = nullptr;
		std::function<void()> drawUI;
		std::function<void()> beforeNextFrame;
	};
}
