#pragma once

#include "Asr.hpp"
#include "Sector.hpp"
#include "Traffic.hpp"

#include <array>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

// Ground radar labels in the style of the vSMR plugin, set up by its own settings file. What
// each setting does was worked out from vSMR's documentation and from watching it run.

namespace ESMiniView
{

struct Shade
{
	unsigned char red = 0, green = 0, blue = 0, alpha = 0;
};

enum class GroundKind { Departure, Arrival, Airborne, Uncorrelated };

struct GroundStyle
{
	std::vector<std::vector<std::string>> lines;	// names of the items on each line
	Shade background, backgroundOnRunway, text;
};

typedef std::vector<GeoPoint> GroundArea;

struct GroundRunway
{
	std::string name[2];
	GroundArea area;
};

struct GroundAirport
{
	std::vector<GroundRunway> runways;
	std::vector<GroundArea> stands;		// where aircraft are shown without label or shape
};

struct GroundProfile
{
	std::string name;
	std::string font = "Arial";
	bool bold = false, italic = false;
	std::array<int, 5> sizes = { 11, 12, 13, 14, 16 };	// pixels

	int highest = 0;			// feet, 0 is no limit
	int fastest = 0;			// knots, 0 is no limit
	double range = 0.0;			// nautical miles from the airport, 0 is no limit
	bool identified = false;	// only aircraft with the right squawk get their own label
	bool anySquawk = false;		// and those with one that is not in this list
	std::vector<std::string> sharedSquawks;

	bool apart = true;			// moves labels off each other
	int leader = 50;			// pixels between aircraft and label
	bool speedForGate = false;	// the stand is kept in the assigned speed
	Shade squawkError;
	std::array<GroundStyle, 4> styles;	// by GroundKind
	bool airborneByRoute = false;

	bool shapes = true;
	Shade target;
	std::array<Shade, 3> history;		// newest first
	std::map<std::string, GroundAirport> airports;
};

struct AircraftSize
{
	double span = 0.0, length = 0.0;	// feet
};

// vSMR_Profiles.json and the aircraft sizes beside it.
class GroundSettings
{
public:
	bool Load(const std::string& path);
	std::vector<std::string> Names() const;		// in the order of the file

	// Null when there is none of that name.
	const GroundProfile* Find(const std::string& name) const;
	AircraftSize SizeOf(const Target& target) const;

private:
	std::vector<GroundProfile> m_Profiles;
	std::unordered_map<std::string, AircraftSize> m_Sizes;
};

// What a view saves for the plugin.
struct GroundOptions
{
	std::string profile;
	std::string airport;
	int fontSize = 1;			// 1 to 5
	bool type = true, sid = true, wake = true;
	bool afterglow = true;
	int groundTrail = 0, airborneTrail = 4;

	static GroundOptions Of(const AsrFile& asr);
};

struct GroundWord
{
	std::string text;
	bool error = false;		// in the colour of a squawk error
};

struct GroundLabel
{
	bool shown = false;			// false when a filter hides the aircraft
	bool labelled = false;
	bool airborne = false;
	std::vector<std::vector<GroundWord>> lines;
	Shade background, text;
};

// The rules for one view. It keeps references to what it is given.
class GroundLabels
{
public:
	GroundLabels(const GroundProfile& profile, const GroundOptions& options, const SectorData& sector,
		const std::vector<std::string>& activeRunways, int transitionAltitude);

	GroundLabel Describe(const Target& target) const;
	bool OnStand(const GeoPoint& point) const;

private:
	bool Identified(const Target& target) const;
	bool Arriving(const Target& target) const;
	bool OnRunway(const GeoPoint& point) const;
	std::vector<GroundWord> Words(const std::string& item, const Target& target, bool identified) const;

	const GroundProfile& m_Profile;
	const GroundOptions& m_Options;
	const SectorData& m_Sector;
	const GroundAirport* m_Airport = nullptr;
	const NamedPoint* m_Position = nullptr;
	std::vector<GroundArea> m_Runways;		// the ones in use
	int m_TransitionAltitude;
};

} // namespace ESMiniView
