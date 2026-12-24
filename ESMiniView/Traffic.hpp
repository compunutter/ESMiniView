#pragma once

#include "Sector.hpp"

#include <string>
#include <vector>

namespace ESMiniView
{

enum class TargetState
{
	NonConcerned, Notified, TransferToMe, TransferFromMe, Assumed, Redundant
};

// A copy of what EuroScope knows about one aircraft, taken on the plugin thread. The
// renderer only ever sees these.
struct Target
{
	std::string callsign;
	GeoPoint position;
	std::vector<GeoPoint> history;	// newest first
	int altitude = 0;				// feet
	int flightLevel = 0;			// feet, standard pressure
	int verticalSpeed = 0;			// feet per minute
	int groundSpeed = 0;
	double track = 0.0;				// degrees true
	bool modeC = false;
	bool ident = false;
	bool primary = false;			// seen by primary radar
	bool secondary = false;			// seen by secondary radar

	// From the correlated flight plan, when there is one.
	bool correlated = false;
	TargetState state = TargetState::NonConcerned;
	std::string squawk, assignedSquawk;
	std::string type, origin, destination, runway, sid, star;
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

typedef std::vector<Target> Traffic;

} // namespace ESMiniView
