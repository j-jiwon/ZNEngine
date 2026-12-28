#include "Panorama.h"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <thread>

using namespace ZNFramework;

namespace
{
	// Where each side of a cube texture looks. A place on it, from -1 to 1, is in the direction
	// dir + u * right + v * up. The same as when a scene is drawn into the sides of a cube.
	struct Side { float dir[3], right[3], up[3]; };
	const Side kSides[6] = {
		{ { 1,  0,  0}, { 0, 0, -1}, {0, 1,  0} },
		{ {-1,  0,  0}, { 0, 0,  1}, {0, 1,  0} },
		{ { 0,  1,  0}, { 1, 0,  0}, {0, 0, -1} },
		{ { 0, -1,  0}, { 1, 0,  0}, {0, 0,  1} },
		{ { 0,  0,  1}, { 1, 0,  0}, {0, 1,  0} },
		{ { 0,  0, -1}, {-1, 0,  0}, {0, 1,  0} },
	};

	// Calls work(0) to work(count - 1), on every core.
	template <typename Work>
	void ForEach(uint32 count, const Work& work)
	{
		std::atomic<uint32> next = 0;
		const auto run = [&] {
			for (uint32 i = next++; i < count; i = next++)
				work(i);
		};
		std::vector<std::thread> threads(std::max<uint32>(std::thread::hardware_concurrency(), 1) - 1);
		for (std::thread& thread : threads)
			thread = std::thread(run);
		run();
		for (std::thread& thread : threads)
			thread.join();
	}

	// Blends the four nearest pixels. Goes around at the left and right, and stops at the poles.
	void Sample(const uint8* picture, int width, int height, float u, float v, uint8* color)
	{
		u -= floorf(u);
		v = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
		const float fx = u * width - 0.5f, fy = v * height - 0.5f;
		const int   x = static_cast<int>(floorf(fx)), y = static_cast<int>(floorf(fy));
		const float tx = fx - x, ty = fy - y;

		const auto pixel = [&](int px, int py) {
			px = (px % width + width) % width;
			py = py < 0 ? 0 : (py >= height ? height - 1 : py);
			return picture + (static_cast<size_t>(py) * width + px) * 4;
		};
		const uint8 *a = pixel(x, y), *b = pixel(x + 1, y), *c = pixel(x, y + 1), *d = pixel(x + 1, y + 1);
		for (int i = 0; i < 4; ++i)
		{
			const float top = a[i] * (1 - tx) + b[i] * tx;
			const float bottom = c[i] * (1 - tx) + d[i] * tx;
			color[i] = static_cast<uint8>(top * (1 - ty) + bottom * ty + 0.5f);
		}
	}
}

std::vector<uint8> ZNFramework::PanoramaToCube(const std::vector<uint8>& panorama, uint32 width, uint32 height, uint32 sideSize)
{
	constexpr float kPi = 3.14159265359f;
	const size_t rowBytes = static_cast<size_t>(sideSize) * 4;
	std::vector<uint8> cube(rowBytes * sideSize * 6);
	ForEach(sideSize * 6, [&](uint32 row)
	{
		const Side& side = kSides[row / sideSize];
		const float v = 1.0f - 2.0f * (row % sideSize + 0.5f) / sideSize;   // the first row is at the top
		uint8* pixel = cube.data() + row * rowBytes;
		for (uint32 x = 0; x < sideSize; ++x, pixel += 4)
		{
			const float u = 2.0f * (x + 0.5f) / sideSize - 1.0f;
			float to[3];
			for (int i = 0; i < 3; ++i)
				to[i] = side.dir[i] + u * side.right[i] + v * side.up[i];
			const float length = sqrtf(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
			const float longitude = atan2f(to[2] / length, to[0] / length);
			const float latitude = asinf(std::clamp(to[1] / length, -1.0f, 1.0f));
			Sample(panorama.data(), static_cast<int>(width), static_cast<int>(height),
			       longitude / (2.0f * kPi) + 0.5f, 0.5f - latitude / kPi, pixel);
		}
	});
	return cube;
}

void ZNFramework::LinearFromSRGB(std::vector<uint8>& picture)
{
	uint8 linear[256];
	for (int i = 0; i < 256; ++i)
	{
		const float value = i / 255.0f;
		linear[i] = static_cast<uint8>(255.0f * (value <= 0.04045f ? value / 12.92f : powf((value + 0.055f) / 1.055f, 2.4f)) + 0.5f);
	}
	for (size_t i = 0; i < picture.size(); ++i)
		if (i % 4 != 3)
			picture[i] = linear[picture[i]];
}
