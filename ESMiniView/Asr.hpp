#pragma once

#include <map>
#include <string>
#include <vector>

namespace ESMiniView
{

// The display items of a view, grouped by what they switch on. Names are kept exactly as
// written because EuroScope matches them exactly ("10" and "10 " are different labels).
struct AsrItem
{
	std::string type;		// "Fixes", "Geo", "Free Text", ...
	std::string name;		// "ABBEW", "EGLL Heathrow", "GROUP\TEXT", ...
	std::string attribute;	// "symbol", "name", "polygon", "" ...
};

struct AsrFile
{
	std::string path;
	std::string displayType;
	std::string sectorFile;
	std::string tagFamily;

	// WINDOWAREA: south west corner, then north east corner.
	double south = 0.0, west = 0.0, north = 0.0, east = 0.0;
	bool hasArea = false;

	double rotation = 0.0;		// degrees, turns the map clockwise
	int below = 0;				// hide aircraft below this many feet, 0 is off
	int above = 0;				// hide aircraft above this many feet, 0 is off
	int leader = 0;				// nautical miles ahead of the aircraft, negative or 0 is off
	bool showLeader = false;
	bool showStandby = false;
	int historyDots = 0;
	std::map<std::string, std::string> ground;	// what the vSMR plugin saved in the view
	std::map<std::string, std::string> topSky;	// what the TopSky plugin saved there

	std::vector<AsrItem> items;
};

bool LoadAsr(const std::string& path, AsrFile& asr);

} // namespace ESMiniView
