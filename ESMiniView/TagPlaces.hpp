#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace ESMiniView
{

// A tag or ground label on the map, in pixels from its corner.
struct DrawnTag
{
	std::string callsign;
	RECT box;
	POINT offset;	// from where a tag with nothing in its way would be
};

// Where tags are, and which of them the user has put somewhere else. Offsets are from the
// usual place and not from the aircraft, so that a tag keeps its line level with where it
// was put when other lines come and go.
struct TagPlaces
{
	std::unordered_map<std::string, POINT> moved;	// offsets by callsign
	std::vector<DrawnTag> drawn;					// the last one is on top

	// Null for a tag that has not been moved.
	const POINT* OffsetOf(const std::string& callsign) const
	{
		const auto found = moved.find(callsign);
		return found == moved.end() ? nullptr : &found->second;
	}
};

// The point of a box nearest to another point, where a line from there should end.
inline POINT NearestIn(const RECT& box, LONG x, LONG y)
{
	const auto within = [](LONG value, LONG low, LONG high) { return value < low ? low : value > high ? high : value; };
	return { within(x, box.left, box.right), within(y, box.top, box.bottom) };
}

} // namespace ESMiniView
