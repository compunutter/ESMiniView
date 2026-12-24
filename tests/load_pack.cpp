// Loads and draws every view of every profile below a folder, and lists the ones that fail.
//
//   load_pack <folder>

#include "../ESMiniView/Paths.hpp"
#include "../ESMiniView/Renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

using namespace ESMiniView;

int main(int count, char** arguments)
{
	if (count != 2)
	{
		printf("usage: load_pack <folder>\n");
		return 2;
	}

	const int width = 480;
	const int height = 360;
	const HDC screen = GetDC(NULL);
	const HDC dc = CreateCompatibleDC(screen);
	SelectObject(dc, CreateCompatibleBitmap(screen, width, height));

	int profiles = 0, views = 0, missing = 0, failed = 0, noted = 0, empty = 0, ground = 0, labelled = 0;
	double slowestLoad = 0.0, slowestDraw = 0.0;
	std::string slowLoad, slowDraw;
	std::set<std::string> done;
	std::shared_ptr<const SectorData> held;	// as an open window would
	Renderer renderer;

	for (const auto& entry : std::filesystem::recursive_directory_iterator(arguments[1]))
	{
		if (Lower(entry.path().extension().string()) != ".prf")
			continue;
		++profiles;
		Profile profile;
		if (!LoadProfile(entry.path().string(), profile))
		{
			printf("unreadable profile %s\n", entry.path().string().c_str());
			++failed;
			continue;
		}
		for (const ViewReference& view : profile.views)
		{
			++views;
			if (!view.exists)
			{
				printf("%s names a view that is not there: %s\n", FileName(profile.path).c_str(), view.path.c_str());
				++missing;
				continue;
			}
			if (!done.insert(Lower(profile.sector + profile.symbology + profile.general + profile.tags + view.path)).second)
				continue;

			std::string failure;
			const auto start = std::chrono::steady_clock::now();
			const std::shared_ptr<const Scene> scene = BuildScene(profile.path, view.path, failure);
			const auto loaded = std::chrono::steady_clock::now();
			if (scene == nullptr)
			{
				printf("%s, %s: %s\n", FileName(profile.path).c_str(), view.name.c_str(), failure.c_str());
				++failed;
				continue;
			}
			held = scene->sector;
			noted += scene->note.empty() ? 0 : 1;
			if (scene->asr.displayType.compare(0, 3, "SMR") == 0)
			{
				++ground;
				labelled += scene->ground.Names().empty() ? 0 : 1;
			}
			if (scene->lines.empty() && scene->polygons.empty() && scene->symbols.empty() && scene->texts.empty())
			{
				printf("%s, %s: nothing to draw\n", FileName(profile.path).c_str(), view.name.c_str());
				++empty;
			}

			Projection projection;
			projection.width = width;
			projection.height = height;
			projection.SetRotation(scene->asr.rotation);
			projection.Fit(scene->southWest, scene->northEast);
			renderer.DrawMap(dc, *scene, projection);
			GdiFlush();
			const auto drawn = std::chrono::steady_clock::now();
			const double load = std::chrono::duration<double, std::milli>(loaded - start).count();
			const double draw = std::chrono::duration<double, std::milli>(drawn - loaded).count();
			if (load > slowestLoad)
				slowestLoad = load, slowLoad = view.name;
			if (draw > slowestDraw)
				slowestDraw = draw, slowDraw = view.name;
		}
	}
	printf("%d profiles, %d views named, %d of those files missing, %d different ones loaded\n", profiles, views, missing, static_cast<int>(done.size()));
	printf("%d failed, %d empty, %d with a note\n", failed, empty, noted);
	printf("%d ground radar views, %d of them with ground labels\n", ground, labelled);
	printf("slowest load %.0f ms (%s), slowest %dx%d drawing %.1f ms (%s)\n", slowestLoad, slowLoad.c_str(), width, height, slowestDraw, slowDraw.c_str());
	return failed == 0 ? 0 : 1;
}
