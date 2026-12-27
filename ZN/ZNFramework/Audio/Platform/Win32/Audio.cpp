#include "Audio.h"
#include "../../../ZNLog.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

ZNAudio* ZNFramework::Platform::CreateAudio()
{
	return new Audio();
}

Audio::Audio()
{
	WAVEFORMATEX format = {};
	format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
	format.nChannels = 1;
	format.nSamplesPerSec = kSampleRate;
	format.wBitsPerSample = 32;
	format.nBlockAlign = sizeof(float);
	format.nAvgBytesPerSec = kSampleRate * sizeof(float);

	HRESULT result = XAudio2Create(&engine);
	if (SUCCEEDED(result))
		result = engine->CreateMasteringVoice(&output, 2);
	for (IXAudio2SourceVoice*& voice : voices)
		if (SUCCEEDED(result))
			result = engine->CreateSourceVoice(&voice, &format, 0, 8.0f);
	if (FAILED(result))
	{
		ZNLOG_WARN(LogChannel::General, "No sound: 0x%08X", static_cast<unsigned>(result));
		engine.Reset();
	}
}

Audio::~Audio()
{
	engine.Reset();   // stops everything before the samples go away
}

int Audio::AddSound(std::vector<float> samples)
{
	sounds.push_back(std::make_unique<std::vector<float>>(std::move(samples)));
	return static_cast<int>(sounds.size()) - 1;
}

void Audio::Play(int sound, float volume, float pan, float pitch)
{
	if (!engine || sound < 0 || sound >= static_cast<int>(sounds.size()) || sounds[sound]->empty())
		return;
	for (IXAudio2SourceVoice* voice : voices)
	{
		XAUDIO2_VOICE_STATE state;
		voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);
		if (state.BuffersQueued > 0)
			continue;
		// Equally loud wherever it is.
		constexpr float kQuarter = 0.785398f;
		const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * kQuarter;
		const float sides[2] = { std::cos(angle), std::sin(angle) };
		XAUDIO2_BUFFER buffer = {};
		buffer.Flags = XAUDIO2_END_OF_STREAM;
		buffer.AudioBytes = static_cast<UINT32>(sounds[sound]->size() * sizeof(float));
		buffer.pAudioData = reinterpret_cast<const BYTE*>(sounds[sound]->data());
		voice->SetOutputMatrix(output, 1, 2, sides);
		voice->SetVolume(std::clamp(volume, 0.0f, 1.0f));
		voice->SetFrequencyRatio(std::clamp(pitch, 0.1f, 8.0f));
		if (SUCCEEDED(voice->SubmitSourceBuffer(&buffer)))
			voice->Start();
		return;
	}
	// All busy: one more would not be heard among them.
}
