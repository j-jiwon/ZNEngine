#include "ForwardLight.h"
#include "ZNFramework.h"
#include "ZNFramework/Graphics/ZNLight.h"
#include <cmath>
#include <cstring>
#include <iterator>

using namespace ZNFramework;

namespace
{
	void Set(float (&to)[3], const ZNVector3& from) { to[0] = from.x; to[1] = from.y; to[2] = from.z; }
}

ForwardLight ForwardLight::Current(float shadowMapSize)
{
	const ZNGraphicsContext& context = ZNGraphicsContext::GetInstance();
	ForwardLight result = {};
	if (const ZNDirectionalLight* sun = context.GetDirectionalLight())
	{
		Set(result.sunDirection, sun->GetDirection());
		Set(result.sunColor, sun->GetColor());
		result.sunIntensity = sun->GetIntensity();
		result.ambient = sun->GetAmbientIntensity();
		const ZNMatrix4 lightViewProj = sun->GetLightViewProjectionMatrix();
		memcpy(result.lightViewProj, lightViewProj.value, sizeof(result.lightViewProj));
	}
	if (ZNCamera* camera = context.GetCamera())
		Set(result.eye, camera->GetPosition());

	for (const ZNLight* light : context.GetSpotLights())
	{
		if (!light || light->GetType() != LightType::Spot || result.spotCount == 2)
			continue;
		const ZNSpotLight& from = static_cast<const ZNSpotLight&>(*light);
		Spot& spot = result.spots[result.spotCount++];
		Set(spot.position, from.GetPosition());
		Set(spot.direction, from.GetDirection());
		Set(spot.color, from.GetColor());
		spot.intensity = from.GetIntensity();
		spot.innerCutoff = cosf(from.GetInnerCutoffAngle() * 3.14159f / 180.0f);
		spot.outerCutoff = cosf(from.GetOuterCutoffAngle() * 3.14159f / 180.0f);
		spot.constant = from.GetConstantAttenuation();
		spot.linear = from.GetLinearAttenuation();
		spot.quadratic = from.GetQuadraticAttenuation();
	}

	if (shadowMapSize > 0.0f)
	{
		result.shadowBias = 0.005f;
		result.shadowMapWidth = result.shadowMapHeight = shadowMapSize;
	}
	result.time = context.GetWaterTime();
	return result;
}

ForwardLamps ForwardLamps::Current()
{
	ForwardLamps result = {};
	for (const ZNPointLight* light : ZNGraphicsContext::GetInstance().GetPointLights())
	{
		if (!light || result.count == static_cast<int>(std::size(result.lamps)))
			continue;
		Lamp& lamp = result.lamps[result.count++];
		Set(lamp.position, light->GetPosition());
		Set(lamp.color, light->GetColor());
		lamp.intensity = light->GetIntensity();
		lamp.radius = light->GetRadius();
		lamp.constant = light->GetConstantAttenuation();
		lamp.linear = light->GetLinearAttenuation();
		lamp.quadratic = light->GetQuadraticAttenuation();
	}
	return result;
}
