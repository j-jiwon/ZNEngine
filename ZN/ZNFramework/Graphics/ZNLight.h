#pragma once

namespace ZNFramework
{
	// Forward declarations
	class ZNVector3;
	class ZNMatrix4;
	struct LightData;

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
