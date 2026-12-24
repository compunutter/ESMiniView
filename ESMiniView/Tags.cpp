#include "Tags.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>

namespace ESMiniView
{
namespace
{

// TAGTYPE numbers.
const int kUntagged = 0;
const int kTagged = 1;
const int kUncorrelated = 10;

// Items this file has to know by number.
const int kNextLine = 0;
const int kCallsign = 9;
const int kDestination = 17;
const int kNextLineIfNotEmpty = 33;
const int kSquawkOrCallsign = 69;

std::string Number(const char* format, int value)
{
	char buffer[32];
	snprintf(buffer, sizeof(buffer), format, value);
	return buffer;
}

std::string Level(int feet, int transitionAltitude)
{
	return Number(feet <= transitionAltitude ? "A%02d" : "%03d", (feet + (feet < 0 ? -50 : 50)) / 100);
}

std::string Cleared(const Target& target, int transitionAltitude)
{
	switch (target.clearedAltitude)
	{
	case 0: return std::string();
	case 1: return "ILS";
	case 2: return "VA";
	default: return Level(target.clearedAltitude, transitionAltitude);
	}
}

std::string Speed(const Target& target, bool shortened)
{
	if (target.assignedSpeed > 0)
		return shortened ? Number("S%02d", target.assignedSpeed / 10) : Number("S%d", target.assignedSpeed);
	return target.assignedMach > 0 ? Number("M%02d", target.assignedMach) : std::string();
}

std::string Rate(const Target& target)
{
	return target.assignedRate != 0 ? Number("R%d", std::abs(target.assignedRate) / 100) : std::string();
}

std::string Heading(const Target& target)
{
	return target.assignedHeading > 0 ? Number("H%03d", target.assignedHeading) : target.direct;
}

std::string Owner(const Target& target)
{
	return target.owner.empty() ? "--" : target.owner;
}

std::string Communication(const Target& target)
{
	const char type = target.communication;
	return type == 'r' || type == 't' || type == 'R' || type == 'T' ? std::string("/") + type : std::string();
}

const std::string& Or(const std::string& text, const std::string& placeholder)
{
	return text.empty() ? placeholder : text;
}

// What radar alone tells. This is all that is known of an aircraft without a flight plan.
bool RadarText(int item, const Target& target, int transitionAltitude, std::string& text)
{
	switch (item)
	{
	case 2: case kSquawkOrCallsign: text = target.squawk; return true;
	// The arrows are these two characters of the EuroScope font.
	case 3: text = target.verticalSpeed > 200 ? "^" : target.verticalSpeed < -200 ? "|" : ""; return true;
	case 4:
		text = !target.modeC ? "" : Level(target.flightLevel > transitionAltitude ? target.flightLevel : target.altitude, transitionAltitude);
		return true;
	case 5: text = target.squawk == "7700" ? "EMG" : ""; return true;
	case 6: text = target.squawk == "7600" ? "RAD" : ""; return true;
	case 7: text = target.squawk == "7500" ? "HIJ" : ""; return true;
	case kCallsign: text = target.callsign; return true;
	case 12: text = std::abs(target.verticalSpeed) >= 100 ? Number("%d", (std::abs(target.verticalSpeed) + 50) / 100) : ""; return true;
	case 13: case 35: text = Number("N%03d", target.groundSpeed); return true;
	case 39: text = "TSSR"; return true;
	case 40: case 41: text = Number("%03d", target.groundSpeed); return true;
	case 70: case 71: text = Number("%02d", target.groundSpeed / 10); return true;
	default: return false;
	}
}

// The texts, placeholders included, are what EuroScope 3.2 was seen to draw for each item.
// The estimates and coordination times, which it works out itself, stay empty.
std::string PlanText(int item, const Target& target, int transitionAltitude)
{
	const std::string cleared = Cleared(target, transitionAltitude);
	const std::string final = target.finalAltitude > 0 ? Level(target.finalAltitude, transitionAltitude) : std::string();
	const std::string exit = target.exitAltitude > 0 ? Level(target.exitAltitude, transitionAltitude) : final;
	const std::string entry = target.entryAltitude > 0 ? Level(target.entryAltitude, transitionAltitude) : final;

	switch (item)
	{
	case 10: return std::string(1, target.wake);
	case 11: return Or(Communication(target), "  ");
	case 14: return target.handoffTarget;
	case 15: return Owner(target);
	case 16: case 38: return target.type;
	case kDestination: case 37: return target.destination;
	case 18: return !target.assignedSquawk.empty() && target.squawk != target.assignedSquawk ? target.squawk : "";
	case 19: return target.scratch;
	case 20: case 74: return Or(cleared, final);
	case 22: return final;
	case 23: return Or(Speed(target, false), "ASP");
	case 24: return Or(Rate(target), "ARC");
	case 25: case 92: return Or(Heading(target), "AHDG");
	case 26: case 64: return target.sectorIndicator.empty() ? Owner(target) : target.sectorIndicator;
	case 28: case 51: return Or(target.exitPoint, "COPX");
	case 29: case 52: return exit;
	case 31: return cleared.empty() ? " " + exit : exit;
	case 32: case 43: return cleared;
	case 34: return target.direct;
	case 42: return target.clam ? "CLAM" : target.ram ? "RAM" : "";
	case 44: return Speed(target, false);
	case 45: return Rate(target);
	case 46: return Heading(target);
	case 47: return target.runway;
	case 48: return Or(target.entryPoint, "COPN");
	case 49: return entry;
	case 55: return target.star;
	case 56: return target.sid;
	case 58: return target.cleared ? "\xBC" : "\xAC";
	case 59: return target.groundState;
	case 60: return target.assignedSquawk;
	case 61: return target.origin;
	case 63: return target.rules;
	case 66: return Or(target.scratch, "TXT");
	case 67: return target.clam ? "CLAM" : "";
	case 68: return target.ram ? "RAM" : "";
	case 72: return Or(Speed(target, true), "ASP");
	case 73: return Speed(target, true);
	case 75: return cleared.empty() || cleared == exit ? "" : exit;
	case 76: return std::string("/") + target.wake;
	case 77: return target.rvsm ? "" : "W";
	case 78: case 79: return target.type + "/" + target.wake;
	case 80: return Communication(target);
	case 81: return target.callsign.substr(0, 3);
	default: return std::string();
	}
}

const char* StyleOf(const TagItem& item)
{
	switch (item.type)
	{
	// Warnings stand out whatever the settings say.
	case 42: case 67: case 68: case 77: return "Datablock:information";
	default: break;
	}
	static const char* const user[] = { "Datablock:user 1", "Datablock:user 2", "Datablock:user 3",
		"Datablock:user 4", "Datablock:user 5", "Datablock:user 6" };
	return item.color >= 3 && item.color <= 8 ? user[item.color - 3] : nullptr;
}

// Another plugin's text is out of reach, but two of the items have a stand-in.
void ReplacePluginItems(std::vector<TagItem>& items)
{
	const bool named = std::any_of(items.begin(), items.end(), [](const TagItem& item)
		{ return item.plugin.empty() && (item.type == kCallsign || item.type == kSquawkOrCallsign); });
	for (TagItem& item : items)
	{
		if (item.plugin.empty())
			continue;
		if (item.anchor && !named)
		{
			// Plugins that bring their own callsign item have it hold the tag in place, just
			// as the tags that use EuroScope's callsign do.
			item.plugin.clear();
			item.type = kCallsign;
		}
		else if (item.type == 101 && item.plugin == "UK Controller Plugin")
		{
			// The UK intention code, which stands for the destination or the exit.
			item.plugin.clear();
			item.type = kDestination;
		}
	}
}

} // namespace

TagFamily& TagSettings::Add(const std::string& name)
{
	for (auto& family : m_Families)
		if (family.first == name)
			return family.second;
	m_Families.emplace_back(name, TagFamily());
	return m_Families.back().second;
}

const TagFamily* TagSettings::Find(const std::string& name) const
{
	for (const auto& family : m_Families)
		if (family.first == name)
			return &family.second;
	return nullptr;
}

std::vector<std::string> TagSettings::Names() const
{
	std::vector<std::string> names;
	for (const auto& family : m_Families)
		names.push_back(family.first);
	return names;
}

bool TagSettings::Load(const std::string& path)
{
	m_Families.clear();
	std::string text;
	if (!ReadWholeFile(path, text))
		return false;

	TagFamily* family = nullptr;
	std::vector<TagItem>* items = nullptr;
	LineReader lines(text);
	std::string_view line;
	std::vector<std::string_view> fields;
	while (lines.Next(line))
	{
		Split(line, ':', fields);
		if (fields.size() < 2)
			continue;
		if (fields[0] == "TAGFAMILY")
		{
			family = &Add(std::string(fields[1]));
			items = nullptr;
		}
		else if (family != nullptr && fields[0] == "TAGTYPE")
		{
			items = &family->m_Types[ToInt(fields[1], -1)];
			items->clear();
		}
		else if (items != nullptr && fields[0] == "TAGITEM" && fields.size() >= 13)
		{
			// TAGITEM:type:text:anchor:space:left click:right click:plugin:?:visible:plugin:plugin:colour
			TagItem item;
			item.type = ToInt(fields[1]);
			item.text = std::string(fields[2]);
			item.anchor = ToInt(fields[3]) != 0;
			item.space = ToInt(fields[4]) != 0;
			item.plugin = std::string(fields[7]);
			item.visible = ToInt(fields[9], 1) != 0;
			item.color = ToInt(fields[12], 1);
			items->push_back(item);
		}
	}
	for (auto& entry : m_Families)
		for (auto& type : entry.second.m_Types)
			ReplacePluginItems(type.second);
	return !m_Families.empty();
}

std::string TagFamily::Needs() const
{
	std::map<std::string, int> counts;	// of the plugins, and of EuroScope as the empty name
	int all = 0;
	for (const int type : { kUntagged, kTagged })
	{
		const auto found = m_Types.find(type);
		if (found == m_Types.end())
			continue;
		for (const TagItem& item : found->second)
		{
			if (!item.visible || item.type == kNextLine || item.type == kNextLineIfNotEmpty)
				continue;
			++counts[item.plugin];
			++all;
		}
	}
	if (2 * (all - counts[std::string()]) <= all)
		return std::string();
	counts.erase(std::string());
	return std::max_element(counts.begin(), counts.end(),
		[](const auto& left, const auto& right) { return left.second < right.second; })->first;
}

Tag TagFamily::Build(const Target& target, int transitionAltitude) const
{
	// EuroScope's own tag for when the settings file has none.
	static const std::vector<TagItem> fallback = {
		{ 2, "", true }, { kNextLine }, { 4 }, { 3 }
	};
	const bool tagged = target.state == TargetState::Assumed || target.state == TargetState::TransferToMe
		|| target.state == TargetState::TransferFromMe;
	const auto found = m_Types.find(!target.correlated ? kUncorrelated : tagged ? kTagged : kUntagged);
	const std::vector<TagItem>& items = found == m_Types.end() || found->second.empty() ? fallback : found->second;

	Tag tag;
	tag.lines.resize(1);
	for (const TagItem& item : items)
	{
		if (item.anchor)
			tag.anchor = tag.lines.size() - 1;
		if (!item.plugin.empty() || !item.visible)
			continue;
		if (item.type == kNextLine || item.type == kNextLineIfNotEmpty)
		{
			if (item.type == kNextLine || !tag.lines.back().empty())
				tag.lines.push_back(TagLine());
			continue;
		}

		TagRun run;
		if (item.type == 1)
			run.text = item.text;
		else if (!RadarText(item.type, target, transitionAltitude, run.text) && target.correlated)
			run.text = PlanText(item.type, target, transitionAltitude);
		if (run.text.empty())
			continue;
		if (item.space && !tag.lines.back().empty())
			run.text.insert(run.text.begin(), ' ');
		run.style = target.correlated ? StyleOf(item) : nullptr;
		tag.lines.back().push_back(run);
	}
	return tag;
}

} // namespace ESMiniView
