#include "ZNApplicationContext.h"
#include "ZNFramework/Graphics/ZNGraphicsContext.h"
#include "ZNFramework/Scene/ZNCamera.h"
#include "ZNFramework/Scene/ZNScene.h"
#include "ZNFramework/Window/ZNWindow.h"
#include <imgui.h>
#include <utility>

using namespace ZNFramework;

void ZNApplicationContext::SetScene(ZNScene* scene)
{
	if (currentScene && currentScene != scene)
		currentScene->Leave();
	currentScene = scene;
	ZNScene::SetActiveScene(scene);
	if (!scene)
		return;

	// What there is only one of has to be set again for the scene that is shown.
	ZNGraphicsContext::GetInstance().SetSoftCorners(scene->GetSoftCorners());
	ZNGraphicsContext::GetInstance().SetUnderWater({});
	ZNGraphicsContext::GetInstance().SetStyleDoors({});
	ZNGraphicsContext::GetInstance().SetDrawingMarks({});
	ZNGraphicsContext::GetInstance().SetLittleWeather({});
	ZNGraphicsContext::GetInstance().SetMarks({});
	ZNGraphicsContext::GetInstance().SetSelectedObject(nullptr);

	if (const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow())
		FitCamera(window->Width(), window->Height());
}

void ZNApplicationContext::FitCamera(uint32 width, uint32 height)
{
	ZNCamera* camera = currentScene ? currentScene->GetCamera() : nullptr;
	if (camera && width > 0 && height > 0)
		camera->SetPerspective(camera->GetFieldOfView(), static_cast<float>(width) / static_cast<float>(height), camera->GetNearest(), camera->GetFarthest());
}

void ZNApplicationContext::OnMouseEvent(MouseEvent event)
{
	if (!currentScene || ImGui::GetIO().WantCaptureMouse)
		return;

	if (ZNCamera* camera = currentScene->GetCamera())
		camera->ProcessMouse(event);
	currentScene->OnMouseEvent(event);
}

void ZNApplicationContext::OnKeyboardEvent(KeyboardEvent event)
{
	// Only typing blocks hotkeys. WantCaptureKeyboard is also set while any panel merely has focus,
	// which would leave them dead after every button click.
	if (!currentScene || ImGui::GetIO().WantTextInput)
		return;

	currentScene->OnKeyboardEvent(event);
}

void ZNApplicationContext::UpdateScene(float seconds)
{
	if (beforeNextFrame)
		std::exchange(beforeNextFrame, nullptr)();
	if (!currentScene)
		return;

	// The camera moves while keys are held: asked once per frame, so that it does not depend on how fast
	// the system repeats keys, and two keys go together. Not while ImGui has the keyboard.
	ZNCamera*       camera = currentScene->GetCamera();
	const ZNWindow* window = ZNWindowContext::GetInstance().GetWindow();
	if (camera && window && currentScene->CameraMovesFreely() && !ImGui::GetIO().WantCaptureKeyboard)
	{
		const auto axis = [window](KEY_TYPE more, KEY_TYPE less) {
			return (window->IsKeyDown(static_cast<int>(more)) ? 1.0f : 0.0f) - (window->IsKeyDown(static_cast<int>(less)) ? 1.0f : 0.0f);
		};
		camera->ProcessMovement(ZNVector3(axis(KEY_TYPE::KEY_D, KEY_TYPE::KEY_A), axis(KEY_TYPE::KEY_E, KEY_TYPE::KEY_Q),
		                                  axis(KEY_TYPE::KEY_W, KEY_TYPE::KEY_S)), seconds);
	}

	currentScene->Update(seconds);
}
