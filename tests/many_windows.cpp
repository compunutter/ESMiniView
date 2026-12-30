// Measures what each further window costs: memory held, and time to draw its map and aircraft.
//
//   many_windows <folder>

#include "../ESMiniView/GroundRenderer.hpp"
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
			target.history.push_back({ { target.position.lat - dot * 0.004, target.position.lon }, target.track });
		traffic.targets.push_back(target);
	}
	return traffic;
}

// All of them within a mile and a half, which is worse than any airport.
Traffic OnTheGround(int count, const GeoPoint& middle, const std::string& airport)
{
	Traffic traffic = Aircraft(count, middle);
	for (Target& target : traffic.targets)
	{
		target.position = { middle.lat + (target.position.lat - middle.lat) / 50.0, middle.lon + (target.position.lon - middle.lon) / 50.0 };
		for (PastPosition& past : target.history)
			past.position = { target.position.lat - 0.0005, target.position.lon };
		target.altitude = 200;
		target.groundSpeed = 15;
		target.planned = true;
		target.assignedSquawk = target.squawk;
		target.origin = airport;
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
	GroundRenderer groundRenderer;
	bool measured = false;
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
			TagPlaces places;
			renderer.DrawTraffic(dc, *scene, projection, traffic, scene->tags.Find(scene->asr.tagFamily), places);
			GdiFlush();
			aircraft += Since(start);

			if (!measured && scene->asr.displayType.compare(0, 3, "SMR") == 0 && !scene->ground.Names().empty())
			{
				measured = true;
				const Traffic crowd = OnTheGround(150, { (scene->asr.south + scene->asr.north) / 2.0, (scene->asr.west + scene->asr.east) / 2.0 }, scene->groundOptions.airport);
				const GroundProfile& ground = *scene->ground.Find(scene->ground.Names().front());
				start = std::chrono::steady_clock::now();
				for (int i = 0; i < 10; ++i)
				{
					places.drawn.clear();
					groundRenderer.Draw(dc, 0, 0, *scene, projection, crowd, ground, scene->groundOptions, true, places);
				}
				GdiFlush();
				printf("   ground labels: %.1f ms for 150 aircraft on %s\n", Since(start) / 10.0, scene->name.c_str());
			}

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
