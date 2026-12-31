#include "Asr.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

#include <unordered_set>

namespace ESMiniView
{
namespace
{

bool IsItemType(std::string_view type)
{
	static const std::unordered_set<std::string_view> types = {
		"Airports", "Low airways", "High airways", "Fixes", "Sids", "Stars",
		"ARTCC high boundary", "ARTCC boundary", "ARTCC low boundary",
		"Geo", "VORs", "NDBs", "Runways", "Regions", "Free Text"
	};
	return types.count(type) != 0;
}

// Two editions of the plugin are about: "vSMR" and "vSMR Vatsim UK".
bool IsGroundPlugin(std::string_view name)
{
	return name.substr(0, 4) == "vSMR";
}

} // namespace

bool LoadAsr(const std::string& path, AsrFile& asr)
{
	asr = AsrFile();
	asr.path = path;

	std::string text;
	if (!ReadWholeFile(path, text))
		return false;

	std::unordered_set<std::string_view> seen;
	LineReader lines(text);
	std::string_view line;
	std::vector<std::string_view> fields;
	while (lines.Next(line))
	{
		const std::size_t colon = line.find(':');
		if (colon == std::string_view::npos)
			continue;
		const std::string_view key = line.substr(0, colon);
		const std::string_view value = line.substr(colon + 1);

		if (IsItemType(key))
		{
			// Some views list the same item many times over. One copy draws all of it.
			const std::size_t last = value.rfind(':');
			if (last == std::string_view::npos || !seen.insert(line).second)
				continue;
			asr.items.push_back({ std::string(key), std::string(value.substr(0, last)), std::string(value.substr(last + 1)) });
		}
		else if (key == "WINDOWAREA")
		{
			Split(value, ':', fields);
			if (fields.size() < 4)
				continue;
			asr.south = ToDouble(fields[0]);
			asr.west = ToDouble(fields[1]);
			asr.north = ToDouble(fields[2]);
			asr.east = ToDouble(fields[3]);
			asr.hasArea = asr.north > asr.south && asr.east > asr.west;
		}
		else if (key == "PLUGIN")
		{
			std::string_view plugin, option, setting;
			if (!SplitThree(value, ':', plugin, option, setting))
				continue;
			if (IsGroundPlugin(plugin))
				asr.ground[std::string(option)] = Trim(std::string(setting));
			else if (plugin == "TopSky plugin")
				asr.topSky[std::string(option)] = Trim(std::string(setting));
		}
		else if (key == "DisplayTypeName")
			asr.displayType = std::string(value);
		else if (key == "SECTORFILE")
			asr.sectorFile = Trim(std::string(value));
		else if (key == "TAGFAMILY")
			asr.tagFamily = std::string(value);
		else if (key == "DisplayRotation")
			asr.rotation = ToDouble(value);
		else if (key == "BELOW")
			asr.below = ToInt(value);
		else if (key == "ABOVE")
			asr.above = ToInt(value);
		else if (key == "LEADER")
			asr.leader = ToInt(value);
		else if (key == "SHOWLEADER")
			asr.showLeader = ToInt(value) != 0;
		else if (key == "SHOWSB")
			asr.showStandby = ToInt(value) != 0;
		else if (key == "HISTORY_DOTS")
			asr.historyDots = ToInt(value);
	}
	return true;
}

} // namespace ESMiniView
