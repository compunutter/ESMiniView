#include "Profile.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace ESMiniView
{
namespace
{

struct NumberedView
{
	int order;
	std::string reference;
};

int TrailingNumber(std::string_view key)
{
	std::size_t digits = key.size();
	while (digits > 0 && key[digits - 1] >= '0' && key[digits - 1] <= '9')
		--digits;
	return std::atoi(std::string(key.substr(digits)).c_str());
}

void Append(Profile& profile, std::vector<NumberedView>& views)
{
	std::stable_sort(views.begin(), views.end(),
		[](const NumberedView& left, const NumberedView& right) { return left.order < right.order; });

	const std::string directory = DirectoryOf(profile.path);
	for (const NumberedView& view : views)
	{
		ViewReference entry;
		entry.path = ResolveReference(directory, view.reference);
		entry.name = StemOf(entry.path);
		entry.exists = FileExists(entry.path);
		const bool known = std::any_of(profile.views.begin(), profile.views.end(),
			[&](const ViewReference& other) { return Lower(other.path) == Lower(entry.path); });
		if (!known && !entry.name.empty())
			profile.views.push_back(entry);
	}
}

} // namespace

bool LoadProfile(const std::string& path, Profile& profile)
{
	profile = Profile();
	profile.path = FullPath(path);

	std::string text;
	if (!ReadWholeFile(profile.path, text))
		return false;

	const std::string directory = DirectoryOf(profile.path);
	std::vector<NumberedView> fastKeys;
	std::vector<NumberedView> recent;
	std::string topSky;		// "Plugin3", which its other lines start with
	std::vector<std::pair<std::string, std::string>> displays;	// of all plugins

	LineReader lines(text);
	std::string_view line;
	while (lines.Next(line))
	{
		std::string_view section, key, value;
		if (!SplitThree(line, '\t', section, key, value))
			continue;

		if (section == "ASRFastKeys")
			fastKeys.push_back({ TrailingNumber(key), std::string(value) });
		else if (section == "RecentFiles")
			recent.push_back({ TrailingNumber(key), std::string(value) });
		else if (section == "Plugins")
		{
			const std::string file = Lower(FileName(std::string(value)));
			if (key.find("Display") != std::string_view::npos)
				displays.emplace_back(key, Trim(std::string(value)));
			else if (file == "vsmr.dll")
				profile.ground = DirectoryOf(ResolveReference(directory, std::string(value))) + "\\vSMR_Profiles.json";
			else if (file == "topsky.dll")
			{
				profile.topSky = DirectoryOf(ResolveReference(directory, std::string(value)));
				topSky = std::string(key);
			}
		}
		else if (section == "Settings")
		{
			std::string* target = NULL;
			if (key == "sector")
				target = &profile.sector;
			else if (key == "SettingsfileSYMBOLOGY")
				target = &profile.symbology;
			else if (key == "Settingsfile")
				target = &profile.general;
			else if (key == "SettingsfileTAGS")
				target = &profile.tags;
			if (target != NULL)
				*target = ResolveReference(directory, std::string(value));
		}
	}

	for (const auto& display : displays)
		if (!topSky.empty() && display.first.compare(0, topSky.size() + 7, topSky + "Display") == 0)
			profile.topSkyDisplays.push_back(display.second);

	// The fast keys are the curated list and keep their key order. Recent files only add
	// views that have no key.
	Append(profile, fastKeys);
	Append(profile, recent);
	return true;
}

std::vector<std::string> ProfilesIn(const std::string& directory)
{
	std::vector<std::string> profiles;
	WIN32_FIND_DATAA found;
	const HANDLE search = FindFirstFileA((directory + "\\*.prf").c_str(), &found);
	if (search == INVALID_HANDLE_VALUE)
		return profiles;
	do
	{
		if ((found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
			profiles.push_back(directory + "\\" + found.cFileName);
	} while (FindNextFileA(search, &found));
	FindClose(search);

	std::sort(profiles.begin(), profiles.end(),
		[](const std::string& left, const std::string& right) { return Lower(StemOf(left)) < Lower(StemOf(right)); });
	return profiles;
}

} // namespace ESMiniView
