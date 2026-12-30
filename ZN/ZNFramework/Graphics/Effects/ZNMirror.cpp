#include "ZNMirror.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/Platform/GraphicsAPI.h"
#include "ZNFramework/Graphics/ZNPipeline.h"
#include "ZNFramework/Graphics/ZNRenderCommands.h"
#include "ZNFramework/Graphics/ZNRenderTexture.h"
#include <algorithm>

using namespace ZNFramework;

namespace
{
	// Must match mirror.hlsli.
	struct MirrorConstants
	{
		ZNMatrix4 viewProjection;
		float middle[3], padding, across[3], padding2, up[3], padding3;
	};

	void Set(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
	ZNVector3 Across(const Mirror& mirror) { return ZNVector3(mirror.normal.z, 0.0f, -mirror.normal.x) * (0.5f * mirror.width); }
}

ZNMirror::ZNMirror() : glass(Platform::CreatePipeline({ L"mirror.hlsli", TextureFormat::RGBA16F, BlendMode::None, DepthMode::Read })) {}
ZNMirror::~ZNMirror() = default;

bool ZNMirror::FindArea(const Mirror& mirror, const ZNCamera& camera, Area& area)
{
	if (mirror.width <= 0.0f || mirror.height <= 0.0f || ZNVector3::Dot(camera.GetPosition() - mirror.middle, mirror.normal) < 0.02f)
		return false;
	const ZNMatrix4 view = camera.ViewProjectionMatrix();
	const ZNVector3 across = Across(mirror), up(0.0f, 0.5f * mirror.height, 0.0f);
	area = { 1.0f, 1.0f, 0.0f, 0.0f };
	int behind = 0;
	for (int i = 0; i < 4; ++i)
	{
		const ZNVector3 at = mirror.middle + across * (i % 2 ? 1.0f : -1.0f) + up * (i / 2 ? 1.0f : -1.0f);
		const auto to = [&](int k) { return at.x * view.m[0][k] + at.y * view.m[1][k] + at.z * view.m[2][k] + view.m[3][k]; };
		const float w = to(3);
		if (w < 0.05f)
		{
			++behind;
			continue;
		}
		const float x = 0.5f + 0.5f * to(0) / w, y = 0.5f - 0.5f * to(1) / w;
		area = { (std::min)(area.left, x), (std::min)(area.top, y), (std::max)(area.right, x), (std::max)(area.bottom, y) };
	}
	if (behind == 4)
		return false;
	if (behind > 0)   // so close that part of it is beside the eye
		area = { 0.0f, 0.0f, 1.0f, 1.0f };
	area = { (std::max)(area.left, 0.0f), (std::max)(area.top, 0.0f), (std::min)(area.right, 1.0f), (std::min)(area.bottom, 1.0f) };
	return area.left < area.right && area.top < area.bottom;
}

void ZNMirror::Draw(ZNRenderCommands& commands, const Mirror& mirror, const ZNCamera& camera, ZNRenderTexture& picture,
                    ZNRenderTexture& depth, ZNRenderTexture& target)
{
	MirrorConstants constants = {};
	constants.viewProjection = camera.ViewProjectionMatrix();
	Set(constants.middle, mirror.middle + mirror.normal * 0.004f);   // before the object that is there
	Set(constants.across, Across(mirror));
	constants.up[1] = 0.5f * mirror.height;
	commands.Begin({ &target }, &depth);
	commands.SetPipeline(*glass);
	commands.SetConstants(0, &constants, sizeof(constants));
	commands.SetTexture(0, picture);
	commands.Draw(6);
	commands.End();
}
