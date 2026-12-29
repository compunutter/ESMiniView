#pragma once

#include "Symbology.hpp"

#include <cmath>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ESMiniView
{

struct GeoPoint
{
	double lat = 0.0;
	double lon = 0.0;
};

// Nautical miles over the ground, for points that are not too far apart.
inline double Miles(const GeoPoint& a, const GeoPoint& b)
{
	const double radians = 3.14159265358979323846 / 180.0;
	const double north = (a.lat - b.lat) * 60.0;
	const double east = (a.lon - b.lon) * 60.0 * std::cos(a.lat * radians);
	return std::sqrt(north * north + east * east);
}

const Color kNoColor = 0xFFFFFFFF;	// use the symbology colour of the category

struct NamedPoint
{
	GeoPoint position;
	std::string frequency;
};

struct Segment
{
	GeoPoint from;
	GeoPoint to;
	Color color = kNoColor;
};

struct Polygon
{
	Color color = 0;
	std::vector<GeoPoint> points;
};

struct Label
{
	GeoPoint position;
	Color color = kNoColor;
};

struct Runway
{
	std::string ident[2];
	GeoPoint threshold[2];
};

// Looks names up exactly first, then ignoring case and repeated blanks.
template <typename Value>
class NameMap
{
public:
	Value& operator[](const std::string& name) { return m_Values[name]; }

	const Value* Find(const std::string& name) const
	{
		auto found = m_Values.find(name);
		if (found == m_Values.end())
		{
			const auto loose = m_Loose.find(Fold(name));
			if (loose == m_Loose.end())
				return nullptr;
			found = m_Values.find(loose->second);
		}
		return found == m_Values.end() ? nullptr : &found->second;
	}

	void BuildIndex()
	{
		for (const auto& entry : m_Values)
			m_Loose.emplace(Fold(entry.first), entry.first);
	}

	std::size_t Size() const { return m_Values.size(); }
	const std::unordered_map<std::string, Value>& All() const { return m_Values; }

private:
	static std::string Fold(const std::string& name)
	{
		std::string folded;
		for (const char character : name)
		{
			if (character == ' ' || character == '\t')
			{
				if (!folded.empty() && folded.back() != ' ')
					folded.push_back(' ');
			}
			else
				folded.push_back(character >= 'A' && character <= 'Z' ? static_cast<char>(character + 32) : character);
		}
		while (!folded.empty() && folded.back() == ' ')
			folded.pop_back();
		return folded;
	}

	std::unordered_map<std::string, Value> m_Values;
	std::unordered_map<std::string, std::string> m_Loose;
};

typedef std::vector<Segment> LineGroup;

struct SectorData
{
	std::string path;
	double nmPerLat = 60.0;
	double nmPerLon = 36.0;
	GeoPoint center;

	NameMap<NamedPoint> airports, vors, ndbs, fixes;
	NameMap<Runway> runways;		// "EGLL London Heathrow 09L-27R"
	std::unordered_map<std::string, std::string> airportNames;	// of those with a runway, by ident
	NameMap<LineGroup> geo, sids, stars, artcc, artccHigh, artccLow, lowAirways, highAirways;

	std::vector<Polygon> polygons;					// in file order, which is painting order
	NameMap<std::vector<std::size_t>> regions;		// indexes into polygons

	std::unordered_map<std::string, std::vector<Label>> labels;		// SCT [LABELS], by text
	std::unordered_map<std::string, std::vector<Label>> freeText;	// ESE [FREETEXT], by GROUP\TEXT
};

// Parses the .sct and, when there is one, the .ese beside it.
std::shared_ptr<const SectorData> LoadSector(const std::string& path);

// The same, but shared: windows that use the same sector file use one copy of it. Safe to
// call from any thread.
std::shared_ptr<const SectorData> SharedSector(const std::string& path);

// "N051.08.53.000" to degrees. Exposed for the tests.
bool ParseCoordinate(std::string_view text, double& degrees);

} // namespace ESMiniView
