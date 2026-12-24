#pragma once

#include "Traffic.hpp"

#include <string>
#include <unordered_map>
#include <utility>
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
	Tag Build(const Target& target, int transitionAltitude) const;

	// The plugin most of the tag comes from, or empty when EuroScope supplies most of it.
	std::string Needs() const;

private:
	friend class TagSettings;
	std::unordered_map<int, std::vector<TagItem>> m_Types;
};

// All the families of a tag settings file.
class TagSettings
{
public:
	bool Load(const std::string& path);
	std::vector<std::string> Names() const;		// in the order of the file

	// The names must match exactly, as in EuroScope. Null when there is no such family.
	const TagFamily* Find(const std::string& name) const;

private:
	TagFamily& Add(const std::string& name);

	std::vector<std::pair<std::string, TagFamily>> m_Families;
};

} // namespace ESMiniView
