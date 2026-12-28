#pragma once
#include <memory>

namespace ZNFramework
{
	class ZNCubeTexture;
	class ZNPipeline;
	class ZNRenderCommands;
	class ZNRenderTexture;

	// The light that arrives from everywhere around: made once from a cube texture of the surroundings
	// (split sum, Karis 2013). Without surroundings all of it is black.
	class ZNImageLight
	{
	public:
		ZNImageLight();
		~ZNImageLight();

		// What does not depend on the surroundings. Once, before anything is read.
		void Prepare(ZNRenderCommands& commands);
		// Every frame, null without surroundings. Only does something when they are others than before.
		void Update(ZNRenderCommands& commands, const ZNCubeTexture* surroundings);

		const ZNCubeTexture& GetIrradiance() const;    // for matte surfaces, by normal
		const ZNCubeTexture& GetPrefiltered() const;   // for reflections, a mip per roughness
		ZNRenderTexture&     GetTable() const { return *table; }   // how much is reflected, by angle and roughness

	private:
		std::unique_ptr<ZNPipeline>      fillTable, spread, blur;
		std::unique_ptr<ZNRenderTexture> table;
		std::unique_ptr<ZNCubeTexture>   irradiance, prefiltered, black;
		const ZNCubeTexture* source = nullptr;   // of the two cubes
		bool active = false;
	};
}
