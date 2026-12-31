#pragma once

#include <string>
#include <vector>

namespace ESMiniView
{

struct ViewReference
{
	std::string name;	// file name without the extension
	std::string path;
	bool exists = false;
};

// The parts of a .prf that decide how a view looks. Session lines, which hold the user's
// VATSIM details, are skipped and never stored.
struct Profile
{
	std::string path;
	std::string sector;
	std::string symbology;
	std::string general;
	std::string tags;
	std::string ground;		// settings of the vSMR plugin, when the profile loads that
	std::string topSky;		// folder of the TopSky plugin, when the profile loads that
	std::vector<std::string> topSkyDisplays;	// the display types it draws on
	std::vector<ViewReference> views;
};

bool LoadProfile(const std::string& path, Profile& profile);

// Every .prf in a folder, by name.
std::vector<std::string> ProfilesIn(const std::string& directory);

} // namespace ESMiniView
