#pragma once

#include "Projection.hpp"
#include "Scene.hpp"
#include "TagPlaces.hpp"
#include "Traffic.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace ESMiniView
{

// Draws the way EuroScope does: plain GDI, whole pixels, no smoothing of lines. It keeps
// only fonts between calls and knows nothing about windows or the plugin SDK.
class Renderer
{
public:
	Renderer() = default;
	~Renderer();
	Renderer(const Renderer&) = delete;
	Renderer& operator=(const Renderer&) = delete;

	// The map. Slow enough to be worth keeping in a bitmap until the view moves.
	// TopSky's maps go on top of it, for a view that has them.
	void DrawMap(HDC dc, const Scene& scene, const Projection& projection, const TopSkyPicture& topSky = TopSkyPicture());

	// The aircraft, drawn over the map. Without tags when there is no family for them. Tags go
	// where they were moved to, and are added to those drawn.
	void DrawTraffic(HDC dc, const Scene& scene, const Projection& projection, const Traffic& traffic, const TagFamily* tags, TagPlaces& places,
		const TopSkyPicture& topSky = TopSkyPicture());

	// Text height in pixels for a symbology size.
	static int FontHeight(double size);

private:
	HFONT Font(const std::string& face, int height, int weight = FW_NORMAL, bool italic = false);
	HFONT MapFont(double size);
	HFONT TagFont(double size);
	void DrawPolygons(HDC dc, const Scene& scene, const Projection& projection);
	void DrawLines(HDC dc, const Scene& scene, const Projection& projection);
	void DrawTexts(HDC dc, const Scene& scene, const Projection& projection);
	void DrawTopSky(HDC dc, const Scene& scene, const Projection& projection, const TopSkyPicture& topSky);
	void DrawMapLines(HDC dc, const Scene& scene, const Projection& projection, const MapDrawing& drawing);
	void DrawMapArea(HDC dc, const Scene& scene, const Projection& projection, const MapDrawing& drawing, const TopSkyPicture& topSky);
	void DrawMapText(HDC dc, const Scene& scene, const Pixel& at, const MapDrawing& drawing);
	void DrawTarget(HDC dc, const Scene& scene, const Projection& projection, const Target& target, const TagFamily* tags, TagPlaces& places,
		const TopSkyPicture& topSky);
	int DrawTagLine(HDC dc, const Scene& scene, const TagLine& line, int left, int top, Color color);	// returns its right end

	std::map<std::tuple<std::string, int, int, bool>, HFONT> m_Fonts;
	std::vector<POINT> m_Points;
	std::vector<DWORD> m_Counts;
};

// One symbol from the symbology file, centred on a pixel. The pen and brush are the caller's.
void DrawShape(HDC dc, const SymbolShape& shape, int x, int y, Color color);

} // namespace ESMiniView
