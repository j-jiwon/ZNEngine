#pragma once

namespace ZNFramework
{
	// The lights for what is drawn after the lighting pass: water, glass. Must match cbForwardLight (b2)
	// in water.hlsli, volume.hlsli and forward_pbr_common.hlsli.
	struct ForwardLight
	{
		struct Spot
		{
			float position[3],  intensity;
			float direction[3], innerCutoff;
			float color[3],     outerCutoff;
			float constant, linear, quadratic, padding;
		};

		float sunDirection[3], sunIntensity;
		float sunColor[3],     ambient;
		float eye[3];
		int   spotCount;
		Spot  spots[2];
		float lightViewProj[16];
		float shadowBias, shadowMapWidth, shadowMapHeight;
		float time;

		// From the lights and the camera of ZNGraphicsContext. The size is 0 without a shadow map.
		static ForwardLight Current(float shadowMapSize);
	};
	static_assert(sizeof(ForwardLight) == 256);

	// The first lamps, for glass. Must match cbPointLights (b3) in forward_lit.hlsli.
	struct ForwardLamps
	{
		struct Lamp
		{
			float position[3], intensity;
			float color[3],    radius;
			float constant, linear, quadratic, padding;
		};

		int  count;
		int  padding[3];
		Lamp lamps[5];

		static ForwardLamps Current();   // those of ZNGraphicsContext
	};
	static_assert(sizeof(ForwardLamps) == 256);
}
