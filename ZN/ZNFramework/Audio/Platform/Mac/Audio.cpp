#include "ZNFramework/Audio/ZNAudio.h"

using namespace ZNFramework;

namespace
{
	// Not written for the Mac yet: silent, as without a sound device.
	class Audio : public ZNAudio
	{
	public:
		int  AddSound(std::vector<float>) override { return count++; }
		void Play(int, float, float, float) override {}
		void SetMuffled(float) override {}

	private:
		int count = 0;
	};
}

ZNAudio* ZNFramework::Platform::CreateAudio()
{
	return new Audio();
}
