#pragma once
#include "ZNFramework/Math/ZNVector3.h"
#include <vector>

namespace ZNFramework
{
	class ZNMesh;

	// What a drawn world adds to someone who moves, never over them. Echoes and speed lines are only seen where the
	// style is Comic (see StyleDoors), words also where it is Sketch: in English and in Korean.
	struct DrawingMarks
	{
		// Where they were a moment ago, in one flat color.
		struct Echo
		{
			const ZNMesh* mesh = nullptr;
			ZNVector3     at;
			float         heading = 0.0f;   // radians, 0 looks along +z
			float         age = 0.0f;       // 0 new, 1 gone
			int           color = 0;        // 0 cyan, 1 pink, 2 yellow
		};
		// The order must match Tools/make_sound_words.py.
		enum class Sound { Tap = 0, Thud = 1, Bam = 2, Roar = 3 };
		struct Word
		{
			Sound     sound = Sound::Tap;
			ZNVector3 at;
			float     size = 0.1f;          // height of a letter, m
			float     tilt = 0.0f;          // radians
			float     age = 0.0f;           // s
			float     lasts = 0.6f;         // s
		};
		std::vector<Echo> echoes;
		std::vector<Word> words;
		ZNVector3 feet;                     // of the person
		ZNVector3 way = ZNVector3(0.0f, 0.0f, 1.0f);   // they go, of length 1
		float     rush = 0.0f;              // speed lines: 0 none, 1 many
	};
}
