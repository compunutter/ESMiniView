#pragma once

#include "Sector.hpp"

#include <string>
#include <vector>

namespace ESMiniView
{

enum class TargetState
{
	NonConcerned, Notified, Coordinated, TransferToMe, TransferFromMe, Assumed, Redundant
};

struct PastPosition
{
	GeoPoint position;
	double heading = 0.0;			// degrees true
};

// A copy of what EuroScope knows about one aircraft, taken on the plugin thread. The
// renderer only ever sees these.
struct Target
{
	std::string callsign;
	std::string systemId;			// what an unidentified aircraft is called
	GeoPoint position;
	std::vector<PastPosition> history;	// newest first
	int altitude = 0;				// feet
	int flightLevel = 0;			// feet, standard pressure
	int verticalSpeed = 0;			// feet per minute
	int groundSpeed = 0;
	double track = 0.0;				// degrees true, the way it moves
	double heading = 0.0;			// degrees true, the way it points
	bool modeC = false;
	bool ident = false;
	bool primary = false;			// seen by primary radar
	bool secondary = false;			// seen by secondary radar
	bool modeS = false;				// and that was mode S, which sends more
	int age = 0;					// seconds since the position came in

	// From the flight plan, when there is one. EuroScope does not correlate aircraft on the
	// ground, so only ground labels may use the plan of those that are not.
	bool planned = false;
	bool correlated = false;
	TargetState state = TargetState::NonConcerned;
	std::string squawk, assignedSquawk;
	std::string type, origin, destination, runway, departureRunway, sid, star;
	std::string stand;				// assigned by the UK Controller Plugin
	std::string owner, handoffTarget, sectorIndicator, direct, scratch, groundState;
	std::string entryPoint, exitPoint;
	std::string rules;				// "I" or "V"
	int entryAltitude = 0;
	int exitAltitude = 0;
	int clearedAltitude = 0;		// 0 is none, 1 ILS approach, 2 visual approach
	int finalAltitude = 0;
	int assignedSpeed = 0, assignedMach = 0, assignedRate = 0, assignedHeading = 0;
	char wake = ' ';
	char communication = ' ';
	bool rvsm = false;
	bool cleared = false;
	bool ram = false;				// off its route
	bool clam = false;				// off its cleared level
};

struct Traffic
{
	std::vector<Target> targets;
	std::vector<std::string> activeRunways;	// "EGKK 26L", for either use
};

// Collecting takes time that EuroScope needs, so windows say what they have a use for.
struct TrafficNeeds
{
	int history = 0;			// past positions
	bool ground = false;		// what ground labels show on top of tags
};

} // namespace ESMiniView
