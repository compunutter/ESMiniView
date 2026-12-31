// Loads and draws every view of every profile below a folder, and lists the ones that fail.
//
//   load_pack <folder>

#include "../ESMiniView/MapView.hpp"
#include "../ESMiniView/Paths.hpp"
#include "../ESMiniView/Places.hpp"
#include "../ESMiniView/Renderer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <set>
#include <string>
#include <vector>

using namespace ESMiniView;

// Ground labels have to be those of the airport the map is at: the one a view names when it
// is there, and any other after going to it. Returns how many airports get it wrong.
int WrongAirports(const std::shared_ptr<const Scene>& scene, int width, int height)
{
	MapView map;
	map.Resize(width, height);
	map.SetScene(scene, MapPosition());
	const std::string named = scene->groundOptions.airport;
	int wrong = 0;
	if (map.GroundAirport() != named)
	{
		Place place;
		wrong = FindPlace(*scene->sector, named, place) && Miles(map.Middle(), place.position) < 10.0 ? 1 : 0;
		printf("%s names %s but is at %s%s\n", scene->name.c_str(), named.c_str(), map.GroundAirport().c_str(), wrong != 0 ? ", wrongly" : "");
	}
	if (map.Area().width > 10.0)
		return wrong;	// too far out to be about one airport
	for (const Place& place : SearchPlaces(*scene->sector, "", map.Middle(), 1000))
	{
		if (place.name.empty())
			continue;
		map.Center(place.position);
		if (map.GroundAirport() == place.ident)
			continue;
		printf("%s at %s has the labels of %s\n", scene->name.c_str(), place.ident.c_str(), map.GroundAirport().c_str());
		++wrong;
	}
	return wrong;
}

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
	int airports = 0, wrong = 0;
	int withTopSky = 0, drawings = 0;
	double slowestLoad = 0.0, slowestDraw = 0.0, slowestSearch = 0.0, slowestTopSky = 0.0;
	std::string slowLoad, slowDraw, slowTopSky;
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
			if (!scene->groundOptions.airport.empty())
			{
				++airports;
				wrong += WrongAirports(scene, width, height);
			}
			for (const char* text : { "", "e", "egkb", "heathrow" })
			{
				const auto before = std::chrono::steady_clock::now();
				SearchPlaces(*scene->sector, text, scene->sector->center, 300);
				slowestSearch = std::max(slowestSearch, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count());
			}
			const auto searched = std::chrono::steady_clock::now();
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
			const double draw = std::chrono::duration<double, std::milli>(drawn - searched).count();
			if (load > slowestLoad)
				slowestLoad = load, slowLoad = view.name;
			if (draw > slowestDraw)
				slowestDraw = draw, slowDraw = view.name;

			// Every map of TopSky together, which nobody would want but is the most there can be.
			if (scene->topSky != nullptr)
			{
				MapChoices all;
				for (const TopSkyMap& map : scene->topSky->maps)
					all[map.Key()] = true;
				const TopSkyPicture picture = PictureOf(*scene->topSky, Session(), std::time(nullptr), all);
				drawings = 0;
				for (const TopSkyMap& map : scene->topSky->maps)
					drawings += static_cast<int>(map.drawings.size());
				const auto before = std::chrono::steady_clock::now();
				renderer.DrawMap(dc, *scene, projection, picture);
				GdiFlush();
				const double full = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - before).count();
				if (full > slowestTopSky)
					slowestTopSky = full, slowTopSky = view.name;
				++withTopSky;
			}
		}
	}
	printf("%d profiles, %d views named, %d of those files missing, %d different ones loaded\n", profiles, views, missing, static_cast<int>(done.size()));
	printf("%d failed, %d empty, %d with a note\n", failed, empty, noted);
	printf("%d ground radar views, %d of them with ground labels\n", ground, labelled);
	printf("%d views name an airport, %d times the labels were for another than the map was at\n", airports, wrong);
	printf("slowest load %.0f ms (%s), slowest %dx%d drawing %.1f ms (%s)\n", slowestLoad, slowLoad.c_str(), width, height, slowestDraw, slowDraw.c_str());
	printf("%d views have TopSky maps, %d drawings in the last of them, slowest with all maps %.1f ms (%s)\n", withTopSky, drawings, slowestTopSky, slowTopSky.c_str());
	printf("slowest search for a place %.1f ms\n", slowestSearch);
	return failed == 0 && wrong == 0 ? 0 : 1;
}
