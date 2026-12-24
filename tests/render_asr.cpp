// Renders a view without EuroScope, and optionally compares it with a bitmap of the same
// view that EuroScope drew.
//
//   render_asr <profile.prf> <view.asr> <width> <height> <out.bmp> [reference.bmp] [diff.bmp]
//
// The comparison counts pixels that differ from the background in one image and have nothing
// like them within a pixel in the other.

#include "../ESMiniView/Renderer.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace ESMiniView;

namespace
{

struct Image
{
	int width = 0;
	int height = 0;
	std::vector<unsigned int> pixels;
	unsigned int At(int x, int y) const { return pixels[static_cast<std::size_t>(y) * width + x] & 0x00FFFFFF; }
};

bool Save(const char* path, const Image& image)
{
	BITMAPFILEHEADER file = {};
	BITMAPINFOHEADER info = {};
	info.biSize = sizeof(info);
	info.biWidth = image.width;
	info.biHeight = -image.height;
	info.biPlanes = 1;
	info.biBitCount = 32;
	file.bfType = 0x4D42;
	file.bfOffBits = sizeof(file) + sizeof(info);
	file.bfSize = file.bfOffBits + static_cast<DWORD>(image.pixels.size() * 4);
	FILE* output = fopen(path, "wb");
	if (output == NULL)
		return false;
	fwrite(&file, sizeof(file), 1, output);
	fwrite(&info, sizeof(info), 1, output);
	fwrite(image.pixels.data(), 4, image.pixels.size(), output);
	fclose(output);
	return true;
}

bool Load(const char* path, Image& image)
{
	FILE* input = fopen(path, "rb");
	if (input == NULL)
		return false;
	BITMAPFILEHEADER file;
	BITMAPINFOHEADER info;
	bool ok = fread(&file, sizeof(file), 1, input) == 1 && fread(&info, sizeof(info), 1, input) == 1 && info.biBitCount == 32;
	if (ok)
	{
		image.width = info.biWidth;
		image.height = std::abs(info.biHeight);
		image.pixels.resize(static_cast<std::size_t>(image.width) * image.height);
		fseek(input, file.bfOffBits, SEEK_SET);
		ok = fread(image.pixels.data(), 4, image.pixels.size(), input) == image.pixels.size();
	}
	fclose(input);
	return ok;
}

int Distance(unsigned int a, unsigned int b)
{
	int total = 0;
	for (int shift = 0; shift < 24; shift += 8)
		total += std::abs(static_cast<int>((a >> shift) & 255) - static_cast<int>((b >> shift) & 255));
	return total;
}

// Pixels of one image that are drawn on and have no near match in the other.
int Unmatched(const Image& image, const Image& other, unsigned int background, int reach, Image* marks, unsigned int mark, int& drawn)
{
	int count = 0;
	drawn = 0;
	for (int y = 0; y < image.height; ++y)
		for (int x = 0; x < image.width; ++x)
		{
			const unsigned int color = image.At(x, y);
			if (Distance(color, background) < 12)
				continue;
			++drawn;
			bool matched = false;
			for (int dy = -reach; dy <= reach && !matched; ++dy)
				for (int dx = -reach; dx <= reach && !matched; ++dx)
				{
					const int ox = x + dx;
					const int oy = y + dy;
					matched = ox >= 0 && oy >= 0 && ox < other.width && oy < other.height && Distance(color, other.At(ox, oy)) < 48;
				}
			if (!matched)
			{
				++count;
				if (marks != NULL)
					marks->pixels[static_cast<std::size_t>(y) * marks->width + x] |= mark;
			}
		}
	return count;
}

double Milliseconds(std::chrono::steady_clock::time_point since)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - since).count();
}

} // namespace

int main(int argc, char** argv)
{
	if (argc < 6)
	{
		printf("render_asr <profile.prf> <view.asr> <width> <height> <out.bmp> [reference.bmp] [diff.bmp]\n");
		return 2;
	}

	auto start = std::chrono::steady_clock::now();
	std::string failure;
	const std::shared_ptr<const Scene> scene = BuildScene(argv[1], argv[2], failure);
	if (scene == nullptr)
	{
		printf("failed: %s\n", failure.c_str());
		return 1;
	}
	const double loading = Milliseconds(start);

	std::size_t lineCount = 0, vertexCount = 0;
	for (const LineBatch& batch : scene->lines)
		lineCount += batch.lines.size();
	for (const ScenePolygon& polygon : scene->polygons)
		vertexCount += polygon.points.size();
	printf("%s: load %.0f ms, %zu lines, %zu polygons (%zu points), %zu symbols, %zu texts, %zu items not in sector%s%s\n",
		scene->name.c_str(), loading, lineCount, scene->polygons.size(), vertexCount, scene->symbols.size(),
		scene->texts.size(), scene->missing, scene->note.empty() ? "" : ", ", scene->note.c_str());

	Image image;
	image.width = std::atoi(argv[3]);
	image.height = std::atoi(argv[4]);
	BITMAPINFO info = {};
	info.bmiHeader.biSize = sizeof(info.bmiHeader);
	info.bmiHeader.biWidth = image.width;
	info.bmiHeader.biHeight = -image.height;
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	void* bits = NULL;
	const HDC dc = CreateCompatibleDC(NULL);
	const HBITMAP bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
	const HGDIOBJ old = SelectObject(dc, bitmap);

	Projection projection;
	projection.width = image.width;
	projection.height = image.height;
	projection.SetRotation(scene->asr.rotation);
	projection.Fit(scene->southWest, scene->northEast);

	Renderer renderer;
	renderer.DrawMap(dc, *scene, projection);
	GdiFlush();
	start = std::chrono::steady_clock::now();
	for (int i = 0; i < 5; ++i)
		renderer.DrawMap(dc, *scene, projection);
	GdiFlush();
	printf("  map drawn in %.1f ms\n", Milliseconds(start) / 5.0);

	image.pixels.assign(static_cast<unsigned int*>(bits), static_cast<unsigned int*>(bits) + static_cast<std::size_t>(image.width) * image.height);
	Save(argv[5], image);
	SelectObject(dc, old);
	DeleteObject(bitmap);
	DeleteDC(dc);

	if (argc < 7)
		return 0;
	Image reference;
	if (!Load(argv[6], reference) || reference.width != image.width || reference.height != image.height)
	{
		printf("  reference does not match in size\n");
		return 1;
	}
	Image marks;
	marks.width = image.width;
	marks.height = image.height;
	marks.pixels.assign(image.pixels.size(), 0);
	const Color back = scene->symbology.Get("Sector:inactive sector background").color;
	const unsigned int background = ((back & 0xFF) << 16) | (back & 0xFF00) | ((back >> 16) & 0xFF);
	for (int reach = 0; reach < 2; ++reach)
	{
		int ours = 0, theirs = 0;
		const int extra = Unmatched(image, reference, background, reach, reach == 1 ? &marks : NULL, 0x00FF0000, ours);
		const int absent = Unmatched(reference, image, background, reach, reach == 1 ? &marks : NULL, 0x0000FF00, theirs);
		printf("  within %d px: EuroScope drew %d px, %d not matched (%.2f%%); we drew %d px, %d extra (%.2f%%)\n",
			reach, theirs, absent, 100.0 * absent / std::max(1, theirs), ours, extra, 100.0 * extra / std::max(1, ours));
	}
	if (argc > 7)
		Save(argv[7], marks);
	return 0;
}
