#pragma once

#include "Sector.hpp"

#include <string>
#include <vector>

namespace ESMiniView
{

enum class PlaceKind { Airport, Vor, Ndb, Fix };

// Something in the sector file that a map can be centred on.
struct Place
{
	PlaceKind kind = PlaceKind::Airport;
	std::string ident;
	std::string name;			// of an airport, may be empty
	GeoPoint position;
	double distance = 0.0;		// nautical miles from where the search started
};

// The one with exactly this ident, as EuroScope's own .center finds it.
bool FindPlace(const SectorData& sector, const std::string& ident, Place& place);

// What a user may mean by the start of an ident or a name, best first. Without any text these
// are the airports, nearest first.
std::vector<Place> SearchPlaces(const SectorData& sector, const std::string& text, const GeoPoint& from, std::size_t most);

// A short name for a point: the ident of what is there, or empty.
std::string NameOfPoint(const SectorData& sector, const GeoPoint& point);

// The airport that a ground view is about. Small airports share a view that names one of
// them, so once it has been moved to another this is that one. The reach is how far the
// window shows around its middle, in nautical miles.
std::string AirportInView(const SectorData& sector, const std::string& named, const GeoPoint& middle, double reach);

} // namespace ESMiniView
