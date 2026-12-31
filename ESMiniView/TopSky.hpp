#pragma once

#include "Sector.hpp"
#include "Symbology.hpp"
#include "Traffic.hpp"

#include <ctime>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace ESMiniView
{

// What EuroScope knows that decides which maps show by themselves. Taken on the plugin thread.
struct Session
{
	std::string callsign;					// how the user is logged in, or empty
	std::string position;					// the ID of that position in the sector file, or empty
	std::vector<std::string> online;		// IDs of all positions that are staffed
	std::vector<std::string> arrivals;		// active runways: "EGLL27R"
	std::vector<std::string> departures;

	bool operator==(const Session& other) const
	{
		return callsign == other.callsign && position == other.position && online == other.online
			&& arrivals == other.arrivals && departures == other.departures;
	}
};

// One ACTIVE or AND_ACTIVE line of a map.
struct MapCondition
{
	enum class Kind { Always, Never, Schedule, Runways, Positions };
	Kind kind = Kind::Never;
	bool also = false;		// AND_ACTIVE: holds only together with the line above

	// Schedule, in UTC. A window that ends at or before its start runs into the next day.
	int firstDate = 0, lastDate = 0;	// 1231, or 20261231 for one year only
	std::string weekdays;				// "12345", or "0" for all the time from the first date to the last
	int start = 0, end = 0;				// minutes after midnight

	// Runways: arrivals, not arrivals, departures, not departures.
	// Positions: mine, not mine, online, not online.
	std::vector<std::string> lists[4];

	bool Holds(const Session& session, std::time_t now) const;
};

// How something in a map is drawn. Colours are numbers in TopSkyData::colors, or -1.
struct MapLook
{
	int line = -1;
	int fill = -1;
	int back = -1;			// behind a fill that lets some of it through
	int style = 0;			// GDI pen style
	int width = 1;
	std::vector<unsigned long> dashes;	// instead of the style
	double zoom = 0.0;		// shows from this many pixels per nautical mile
	int filter = -1;		// number in TopSkyData::filters: only for views that ask for it
	int fontSize = 0;		// pixels
	int fontWeight = 0;
	bool italic = false;
	int column = 1, row = 1;	// of the text at its point: 0 left or top, 1 middle, 2 right or bottom

	bool operator==(const MapLook& other) const;
};

struct MapDrawing
{
	enum class Kind { Lines, Area, Symbol, Text };
	Kind kind = Kind::Lines;
	std::size_t look = 0;
	std::vector<GeoPoint> points;
	std::vector<std::size_t> counts;	// Lines: how many points each of them has
	int percent = 100;					// Area: how much of it is filled
	std::size_t shape = 0;				// Symbol: number in TopSkyData::shapes
	std::string text;					// Symbol and Text
	int dx = 0, dy = 0;					// pixels from the point to the text
};

struct TopSkyMap
{
	std::string name;
	std::string folder;
	int layer = 0;						// lower ones are drawn first
	std::vector<MapCondition> active;	// none: shows only when the user asks for it
	std::vector<MapDrawing> drawings;

	std::string Key() const { return folder + "\\" + name; }
	bool IsActive(const Session& session, std::time_t now) const;
};

// The colours and fonts of TopSkySettings.txt. Some hold only for certain logins.
class TopSkySettings
{
public:
	bool Load(const std::string& path);	// adds to what is there, later values win
	std::string Get(const std::string& name, const std::string& callsign) const;	// empty when not set
	bool FindColor(const std::string& name, const std::string& callsign, Color& color) const;
	Color MapColor(const std::string& name, const std::string& callsign) const;	// or TopSky's default

private:
	struct Entry
	{
		std::string login;	// part of the callsign it is for, empty for all
		std::string value;
	};
	std::unordered_map<std::string, std::vector<Entry>> m_Entries;	// by name in lower case
};

// What the files in the folder of the TopSky plugin say, with places looked up in a sector
// file. Read only once loaded.
struct TopSkyData
{
	std::shared_ptr<const SectorData> sector;
	TopSkySettings settings;
	std::string font;
	std::vector<std::string> colors;		// names, as used by the maps
	std::unordered_map<std::string, Color> defined;	// colours of the maps file, by name in lower case
	std::vector<MapLook> looks;
	std::vector<std::vector<std::string>> filters;
	std::vector<SymbolShape> shapes;		// those used by the maps
	std::vector<TopSkyMap> maps;
	std::map<std::string, SymbolShape> symbols;	// TopSkySymbols.txt: "PRIMARY", "DAPS", ...

	std::vector<Color> Colors(const std::string& callsign) const;	// of the names above

	// For each of the filters, whether a view shows what is under it. Takes the options that the
	// plugin saved in the view.
	std::vector<bool> FiltersOf(const std::map<std::string, std::string>& options) const;

	// The symbol for an aircraft. Null when the pack leaves those to EuroScope.
	const SymbolShape* SymbolOf(const Target& target) const;
};

// Null when there is neither a maps nor a symbols file.
std::shared_ptr<const TopSkyData> LoadTopSky(const std::string& folder, const std::shared_ptr<const SectorData>& sector);

// The same, but shared by all windows that use the same files. Safe to call from any thread.
std::shared_ptr<const TopSkyData> SharedTopSky(const std::string& folder, const std::shared_ptr<const SectorData>& sector);

// The colours of aircraft, which go by who controls them.
enum class TrackColor { Unconcerned, Concerned, Coordination, Assumed, Redundant };
TrackColor TrackColorOf(const Target& target);

// What TopSky adds to a window now. Changes with the time, the runways and who is online.
struct TopSkyPicture
{
	std::vector<std::size_t> maps;	// numbers in TopSkyData::maps, in the order they are drawn
	std::vector<Color> colors;		// for TopSkyData::colors
	std::vector<Color> tracks;		// by TrackColor, kNoColor where the settings do not say

	bool operator==(const TopSkyPicture& other) const { return maps == other.maps && colors == other.colors && tracks == other.tracks; }
};

// Maps the user shows (true) or hides whatever TopSky would do, by TopSkyMap::Key.
typedef std::map<std::string, bool> MapChoices;

// As text for EuroScope's settings, in pieces that are not too long for a line there.
std::vector<std::string> TextOf(const MapChoices& choices);
void AddChoices(const std::string& text, MapChoices& choices);

// Maps show as TopSky would have it, except for the choices.
TopSkyPicture PictureOf(const TopSkyData& data, const Session& session, std::time_t now, const MapChoices& choices);

} // namespace ESMiniView
