#pragma once
#include "ZNFramework/Core/ZNTypes.h"
#include "ZNFramework/Math/ZNMatrix4.h"
#include "ZNFramework/Math/ZNVector3.h"

namespace ZNFramework
{
	// Light data for shader (cbLight : register(b2))
	struct LightData
	{
		// Primary light (can be any type)
		ZNVector3 position = ZNVector3(0.0f, 0.0f, 0.0f); // Light position (for point/spot)
		int lightType = 0; // 0=Directional, 1=Point, 2=Spot

		ZNVector3 direction = ZNVector3(0.0f, -1.0f, 0.0f); // Light direction (world space)
		float intensity = 1.0f;

		ZNVector3 color = ZNVector3(1.0f, 1.0f, 1.0f); // Light color
		float ambientIntensity = 0.2f; // Ambient light intensity

		ZNVector3 cameraPos = ZNVector3(0.0f, 0.0f, 0.0f); // Camera position for specular
		float cutoffAngle = 0.0f; // Spot light inner cutoff angle (cosine)

		// Attenuation for point/spot lights
		float constant = 1.0f;
		float linear = 0.09f;
		float quadratic = 0.032f;
		float outerCutoffAngle = 0.0f; // Spot light outer cutoff angle (cosine)

		// Secondary directional light (always active)
		ZNVector3 dirLightDirection = ZNVector3(0.0f, -1.0f, 0.0f); // Directional light direction
		float dirLightIntensity = 0.0f; // 0 = disabled

		ZNVector3 dirLightColor = ZNVector3(1.0f, 1.0f, 1.0f); // Directional light color
		float dirLightPadding = 0.0f; // Padding for 16-byte alignment
	};

	enum class LightType
	{
		Directional,
		Point,
		Spot
	};

	class ZNLight
	{
	public:
		ZNLight() = default;
		virtual ~ZNLight() = default;

		virtual LightType GetType() const = 0;
		virtual LightData GetLightData() const = 0;

		// Common properties
		virtual void SetIntensity(float intensity) = 0;
		virtual void SetColor(const ZNVector3& color) = 0;
		virtual void SetAmbientIntensity(float ambient) = 0;

		virtual float GetIntensity() const = 0;
		virtual ZNVector3 GetColor() const = 0;
		virtual float GetAmbientIntensity() const = 0;

		void SetEnabled(bool enabled) { this->enabled = enabled; }
		bool IsEnabled() const { return enabled; }
		
	protected:
		bool enabled = true;
	};

	// Directional Light
	class ZNDirectionalLight : public ZNLight
	{
	public:
		ZNDirectionalLight() = default;
		virtual ~ZNDirectionalLight() = default;

		virtual void SetDirection(const ZNVector3& direction) = 0;
		virtual ZNVector3 GetDirection() const = 0;

		// Shadow mapping
		static constexpr uint32 kShadowMapSize = 4096;   // points across
		virtual void SetShadowFocusPoint(const ZNVector3& focusPoint) = 0;
		virtual void SetShadowBounds(float orthoSize, float nearPlane, float farPlane) = 0;
		virtual ZNMatrix4 GetLightViewProjectionMatrix() const = 0;
	};

	// Spot Light
	class ZNSpotLight : public ZNLight
	{
	public:
		ZNSpotLight() = default;
		virtual ~ZNSpotLight() = default;

		virtual void SetPosition(const ZNVector3& position) = 0;
		virtual void SetDirection(const ZNVector3& direction) = 0;
		virtual void SetCutoffAngle(float innerAngle, float outerAngle) = 0;
		virtual void SetAttenuation(float constant, float linear, float quadratic) = 0;

		virtual ZNVector3 GetPosition() const = 0;
		virtual ZNVector3 GetDirection() const = 0;
		virtual float GetInnerCutoffAngle() const = 0;
		virtual float GetOuterCutoffAngle() const = 0;
		virtual float GetConstantAttenuation() const = 0;
		virtual float GetLinearAttenuation() const = 0;
		virtual float GetQuadraticAttenuation() const = 0;

		// 0 at first: no shadows, and no end to its light. Otherwise what is in the way casts shadows, and the
		// light fades out at this many metres. For cones of up to about 80 degrees to each side.
		void  SetShadowRange(float metres) { shadowRange = metres; }
		float GetShadowRange() const { return shadowRange; }

	private:
		float shadowRange = 0.0f;
	};

	// Point Light — omnidirectional, with distance attenuation
	class ZNPointLight : public ZNLight
	{
	public:
		ZNPointLight() = default;
		virtual ~ZNPointLight() = default;

		virtual void SetPosition(const ZNVector3& position) = 0;
		virtual void SetRadius(float radius) = 0;

		// Off at first. For lamps that rarely move: a shadow is only drawn again when something changes.
		void SetCastShadow(bool value) { castShadow = value; }
		bool GetCastShadow() const { return castShadow; }
		virtual void SetAttenuation(float constant, float linear, float quadratic) = 0;

		virtual ZNVector3 GetPosition() const = 0;
		virtual float GetRadius() const = 0;
		virtual float GetConstantAttenuation() const = 0;
		virtual float GetLinearAttenuation() const = 0;
		virtual float GetQuadraticAttenuation() const = 0;

	private:
		bool castShadow = false;
	};
}
