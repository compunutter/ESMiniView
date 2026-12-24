#pragma once

#include "Traffic.hpp"

#include <string>
#include <unordered_map>
#include <vector>

namespace ESMiniView
{

// One TAGITEM line of the tag settings file.
struct TagItem
{
	int type = 0;			// the SDK's TAG_ITEM_TYPE_* number
	std::string text;		// for static strings
	bool anchor = false;	// its line stays level with the aircraft
	bool space = false;		// a blank goes in front
	bool visible = true;
	std::string plugin;		// provided by another plugin, which cannot be asked for it
	int color = 1;
};

struct TagRun
{
	std::string text;
	const char* style = nullptr;	// symbology entry, or null for the colour of the aircraft
};

typedef std::vector<TagRun> TagLine;

struct Tag
{
	std::vector<TagLine> lines;
	std::size_t anchor = 0;		// index of the line level with the aircraft
};

class TagFamily
{
public:
	bool Load(const std::string& path, const std::string& family);
	Tag Build(const Target& target, int transitionAltitude) const;

private:
	std::unordered_map<int, std::vector<TagItem>> m_Types;
};

} // namespace ESMiniView
