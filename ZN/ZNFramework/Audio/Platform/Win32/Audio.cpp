#include "Audio.h"
#include "ZNFramework/Core/ZNLog.h"
#include <algorithm>
#include <cmath>

using namespace ZNFramework;

ZNAudio* ZNFramework::Platform::CreateAudio()
{
	return new Audio();
}

Audio::Audio()
{
	HRESULT result = XAudio2Create(&engine);
	if (SUCCEEDED(result))
		result = engine->CreateMasteringVoice(&output, 2);
	if (SUCCEEDED(result))
		result = engine->CreateSubmixVoice(&mix, 2, kSampleRate, XAUDIO2_VOICE_USEFILTER);
	for (IXAudio2SourceVoice*& voice : voices)
		if (SUCCEEDED(result))
			result = CreateVoice(voice);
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

HRESULT Audio::CreateVoice(IXAudio2SourceVoice*& voice)
{
	WAVEFORMATEX format = {};
	format.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
	format.nChannels = 1;
	format.nSamplesPerSec = kSampleRate;
	format.wBitsPerSample = 32;
	format.nBlockAlign = sizeof(float);
	format.nAvgBytesPerSec = kSampleRate * sizeof(float);
	XAUDIO2_SEND_DESCRIPTOR toMix = { 0, mix };
	const XAUDIO2_VOICE_SENDS sends = { 1, &toMix };
	return engine->CreateSourceVoice(&voice, &format, 0, 8.0f, nullptr, &sends);
}

void Audio::Place(IXAudio2SourceVoice* voice, float volume, float pan)
{
	// Equally loud wherever it is.
	constexpr float kQuarter = 0.785398f;
	const float angle = (std::clamp(pan, -1.0f, 1.0f) + 1.0f) * kQuarter;
	const float sides[2] = { std::cos(angle), std::sin(angle) };
	voice->SetOutputMatrix(mix, 1, 2, sides);
	voice->SetVolume(std::clamp(volume, 0.0f, 1.0f));
}

HRESULT Audio::Submit(IXAudio2SourceVoice* voice, int sound, uint32_t times)
{
	XAUDIO2_BUFFER buffer = {};
	buffer.Flags = XAUDIO2_END_OF_STREAM;
	buffer.AudioBytes = static_cast<UINT32>(sounds[sound]->size() * sizeof(float));
	buffer.pAudioData = reinterpret_cast<const BYTE*>(sounds[sound]->data());
	buffer.LoopCount = times;
	return voice->SubmitSourceBuffer(&buffer);
}

void Audio::SetLoop(int sound, float volume, float pan)
{
	if (!engine || sound < 0 || sound >= static_cast<int>(sounds.size()) || sounds[sound]->empty())
		return;
	const auto found = loops.find(sound);
	if (volume <= 0.0f)
	{
		if (found != loops.end())
		{
			found->second->DestroyVoice();
			loops.erase(found);
		}
		return;
	}
	if (found != loops.end())
	{
		Place(found->second, volume, pan);
		return;
	}
	IXAudio2SourceVoice* voice = nullptr;
	if (FAILED(CreateVoice(voice)))
		return;
	Place(voice, volume, pan);
	if (SUCCEEDED(Submit(voice, sound, XAUDIO2_LOOP_INFINITE)) && SUCCEEDED(voice->Start()))
		loops[sound] = voice;
	else
		voice->DestroyVoice();
}

int Audio::AddSound(std::vector<float> samples)
{
	sounds.push_back(std::make_unique<std::vector<float>>(std::move(samples)));
	return static_cast<int>(sounds.size()) - 1;
}

void Audio::SetMuffled(float amount)
{
	if (!engine)
		return;
	// Only the low part of a sound is left under water. At kClear the filter lets everything through.
	constexpr float kClear = kSampleRate / 6.0f, kUnderWater = 450.0f, kPi = 3.1415927f;
	const float hertz = kClear * std::pow(kUnderWater / kClear, std::clamp(amount, 0.0f, 1.0f));
	const XAUDIO2_FILTER_PARAMETERS filter = { LowPassFilter, (std::min)(1.0f, 2.0f * std::sin(kPi * hertz / kSampleRate)), 1.0f };
	mix->SetFilterParameters(&filter);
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
		Place(voice, volume, pan);
		voice->SetFrequencyRatio(std::clamp(pitch, 0.1f, 8.0f));
		if (SUCCEEDED(Submit(voice, sound, 0)))
			voice->Start();
		return;
	}
	// All busy: one more would not be heard among them.
}
