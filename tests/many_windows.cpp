// Measures what each further window costs: memory held, and time to draw its map and aircraft.
//
//   many_windows <folder>

#include "../ESMiniView/Paths.hpp"
#include "../ESMiniView/Renderer.hpp"

#include <psapi.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

using namespace ESMiniView;

namespace
{

double PrivateMegabytes()
{
	PROCESS_MEMORY_COUNTERS_EX counters = {};
	counters.cb = sizeof(counters);
	K32GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters), sizeof(counters));
	return counters.PrivateUsage / 1048576.0;
}

// Spread over some 80 by 100 nautical miles.
Traffic Aircraft(int count, const GeoPoint& middle)
{
	Traffic traffic;
	for (int i = 0; i < count; ++i)
	{
		Target target;
		target.callsign = "TST" + std::to_string(100 + i);
		target.position = { middle.lat - 0.7 + std::fmod(i * 0.618034, 1.0) * 1.4, middle.lon - 1.4 + std::fmod(i * 0.754878, 1.0) * 2.8 };
		target.altitude = target.flightLevel = 2000 + i * 200;
		target.groundSpeed = 300;
		target.track = i * 37 % 360;
		target.squawk = "1234";
		target.modeC = target.primary = target.secondary = target.correlated = true;
		target.destination = "EGKK";
		target.origin = "LEMG";
		target.type = "A320";
		target.finalAltitude = 36000;
		for (int dot = 1; dot <= 5; ++dot)
			target.history.push_back({ target.position.lat - dot * 0.004, target.position.lon });
		traffic.push_back(target);
	}
	return traffic;
}

double Since(std::chrono::steady_clock::time_point start)
{
	return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

} // namespace

int main(int count, char** arguments)
{
	if (count != 2)
	{
		printf("usage: many_windows <folder>\n");
		return 2;
	}

	const int width = 480;
	const int height = 380;
	const HDC screen = GetDC(NULL);
	Renderer renderer;
	std::vector<std::shared_ptr<const Scene>> scenes;
	double map = 0.0;
	double aircraft = 0.0;
	printf("start: %.1f MB\n", PrivateMegabytes());

	for (const auto& entry : std::filesystem::recursive_directory_iterator(arguments[1]))
	{
		Profile profile;
		if (Lower(entry.path().extension().string()) != ".prf" || !LoadProfile(entry.path().string(), profile))
			continue;
		for (const ViewReference& view : profile.views)
		{
			std::string failure;
			const std::shared_ptr<const Scene> scene = BuildScene(profile.path, view.path, failure);
			if (scene == nullptr)
				continue;
			scenes.push_back(scene);

			const HDC dc = CreateCompatibleDC(screen);
			SelectObject(dc, CreateCompatibleBitmap(screen, width, height));
			Projection projection;
			projection.width = width;
			projection.height = height;
			projection.SetRotation(scene->asr.rotation);
			projection.Fit(scene->southWest, scene->northEast);
			const Traffic traffic = Aircraft(150, { (scene->asr.south + scene->asr.north) / 2.0, (scene->asr.west + scene->asr.east) / 2.0 });
			auto start = std::chrono::steady_clock::now();
			renderer.DrawMap(dc, *scene, projection);
			GdiFlush();
			map += Since(start);
			start = std::chrono::steady_clock::now();
			renderer.DrawTraffic(dc, *scene, projection, traffic, scene->tags.Find(scene->asr.tagFamily));
			GdiFlush();
			aircraft += Since(start);

			const std::size_t held = scenes.size();
			if (held == 1 || held % 10 == 0)
				printf("%2u windows: %.1f MB, %.1f ms for all maps, %.1f ms for 150 aircraft in all of them\n",
					static_cast<unsigned>(held), PrivateMegabytes(), map, aircraft);
			if (held == 50)
				return 0;
		}
	}
	return 0;
}
