#include "ZNFramework/Audio/SoundMixer.h"
#include "ZNFramework/Core/ZNLog.h"
#include <AudioToolbox/AudioToolbox.h>

using namespace ZNFramework;

namespace
{
	class Audio : public ZNAudio
	{
	public:
		Audio()
		{
			AudioComponentDescription wanted = {};
			wanted.componentType = kAudioUnitType_Output;
			wanted.componentSubType = kAudioUnitSubType_DefaultOutput;
			wanted.componentManufacturer = kAudioUnitManufacturer_Apple;
			AudioComponent component = AudioComponentFindNext(nullptr, &wanted);

			AudioStreamBasicDescription format = {};
			format.mSampleRate = kSampleRate;
			format.mFormatID = kAudioFormatLinearPCM;
			format.mFormatFlags = kAudioFormatFlagsNativeFloatPacked;
			format.mChannelsPerFrame = 2;
			format.mBitsPerChannel = 32;
			format.mFramesPerPacket = 1;
			format.mBytesPerFrame = format.mBytesPerPacket = 2 * sizeof(float);
			AURenderCallbackStruct callback = { &Fill, &mixer };

			OSStatus result = component ? AudioComponentInstanceNew(component, &output) : -1;
			if (result == noErr)
				result = AudioUnitSetProperty(output, kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input, 0, &format, sizeof(format));
			if (result == noErr)
				result = AudioUnitSetProperty(output, kAudioUnitProperty_SetRenderCallback, kAudioUnitScope_Input, 0, &callback, sizeof(callback));
			if (result == noErr)
				result = AudioUnitInitialize(output);
			if (result == noErr)
				result = AudioOutputUnitStart(output);
			if (result != noErr)
			{
				ZNLOG_WARN(LogChannel::General, "No sound: %d", static_cast<int>(result));
				Close();
			}
		}

		~Audio() override { Close(); }

		int  AddSound(std::vector<float> samples) override { return mixer.Add(std::move(samples)); }
		void SetLoop(int sound, float volume, float pan) override
		{
			if (output)
				mixer.SetLoop(sound, volume, pan);
		}
		void SetMuffled(float amount) override { mixer.SetMuffled(amount); }
		void Play(int sound, float volume, float pan, float pitch) override
		{
			if (output)
				mixer.Play(sound, volume, pan, pitch);
		}

	private:
		static OSStatus Fill(void* mixer, AudioUnitRenderActionFlags*, const AudioTimeStamp*, UInt32, UInt32 frames, AudioBufferList* out)
		{
			static_cast<SoundMixer*>(mixer)->Fill(static_cast<float*>(out->mBuffers[0].mData), frames);
			return noErr;
		}

		void Close()
		{
			if (!output)
				return;
			AudioOutputUnitStop(output);
			AudioUnitUninitialize(output);
			AudioComponentInstanceDispose(output);
			output = nullptr;
		}

		SoundMixer    mixer;
		AudioUnit     output = nullptr;   // null without a device
	};
}

ZNAudio* ZNFramework::Platform::CreateAudio()
{
	return new Audio();
}
