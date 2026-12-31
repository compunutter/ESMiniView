#pragma once

#include "Asr.hpp"
#include "GroundLabels.hpp"
#include "Profile.hpp"
#include "Projection.hpp"
#include "Sector.hpp"
#include "Symbology.hpp"
#include "Tags.hpp"
#include "TopSky.hpp"

#include <memory>
#include <string>
#include <vector>

namespace ESMiniView
{

struct SceneLine
{
	WorldPoint from;
	WorldPoint to;
};

struct LineBatch
{
	Color color = 0;
	int style = 0;
	int width = 0;
	std::vector<SceneLine> lines;
};

struct ScenePolygon
{
	Color color = 0;
	WorldPoint low;
	WorldPoint high;
	std::vector<WorldPoint> points;
};

struct SceneSymbol
{
	WorldPoint at;
	int shape = 0;
	Color color = 0;
};

struct SceneText
{
	WorldPoint at;
	std::string text;
	Color color = 0;
	double size = 0.0;
	int align = 7;
	int lead = 0;	// blank pixels in front of the text
};

// Everything one view needs: the settings of its files, and the sector file elements it
// switches on, already coloured and projected to world coordinates. Read only once built,
// so it can be made on another thread and handed over.
struct Scene
{
	std::string name;
	AsrFile asr;
	Symbology symbology;
	TagSettings tags;
	GroundSettings ground;
	GroundOptions groundOptions;
	std::shared_ptr<const SectorData> sector;
	std::shared_ptr<const TopSkyData> topSky;	// null for views that TopSky does not draw on
	std::vector<bool> topSkyFilters;		// which of its filters let the view show something
	std::string note;		// something the user should know, such as a substituted file

	std::vector<ScenePolygon> polygons;
	std::vector<LineBatch> lines;
	std::vector<SceneSymbol> symbols;
	std::vector<SceneText> texts;

	WorldPoint southWest;
	WorldPoint northEast;
	std::size_t missing = 0;	// items the sector file does not have

	WorldPoint ToWorld(const GeoPoint& point) const
	{
		return { point.lon * sector->nmPerLon, point.lat * sector->nmPerLat };
	}

	// A displacement in true nautical miles. The two [INFO] factors hold only at the latitude
	// the sector file was drawn up for, and EuroScope measures distances on the ground.
	WorldPoint Displacement(const GeoPoint& from, double east, double north) const
	{
		const double perLon = 60.0 * std::cos(from.lat * 3.14159265358979323846 / 180.0);
		return { east * sector->nmPerLon / std::max(0.01, perLon), north * sector->nmPerLat / 60.0 };
	}
};

// Loads a view as the given profile would show it. Returns null and sets the reason when it
// cannot be shown at all.
std::shared_ptr<const Scene> BuildScene(const std::string& profilePath, const std::string& asrPath, std::string& failure);

} // namespace ESMiniView
