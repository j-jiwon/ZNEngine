#pragma once
#include "ZNFramework/Audio/ZNAudio.h"
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <wrl/client.h>
#include <xaudio2.h>

namespace ZNFramework
{
	class Audio : public ZNAudio
	{
	public:
		Audio();
		~Audio() override;

		int  AddSound(std::vector<float> samples) override;
		void Play(int sound, float volume, float pan, float pitch) override;
		void SetLoop(int sound, float volume, float pan) override;
		void SetMuffled(float amount) override;

	private:
		HRESULT CreateVoice(IXAudio2SourceVoice*& voice);
		void    Place(IXAudio2SourceVoice* voice, float volume, float pan);
		HRESULT Submit(IXAudio2SourceVoice* voice, int sound, uint32_t times);

		Microsoft::WRL::ComPtr<IXAudio2>       engine;            // null without a device
		IXAudio2MasteringVoice*                output = nullptr;  // these belong to the engine
		IXAudio2SubmixVoice*                   mix = nullptr;     // all sounds go through its filter
		std::array<IXAudio2SourceVoice*, 24>   voices = {};       // each plays one sound at a time
		std::map<int, IXAudio2SourceVoice*>    loops;             // by sound, made when first needed
		std::vector<std::unique_ptr<std::vector<float>>> sounds;  // must stay where they are while they play
	};
}
