#include "Places.hpp"

#include "Paths.hpp"

#include <algorithm>
#include <tuple>

namespace ESMiniView
{
namespace
{

// Nautical miles.
const double kOnAirport = 1.5;		// the middle of the map is on this airport
const double kNearAirport = 5.0;	// it may be at the far end of a large one
const double kNameReach = 3.0;		// how far from an airport a point is still named after it
const double kPointReach = 1.0;		// the same for a navaid or fix

const int kNoMatch = 100;

std::string AirportName(const SectorData& sector, const std::string& ident)
{
	const auto found = sector.airportNames.find(ident);
	return found == sector.airportNames.end() ? std::string() : found->second;
}

bool StartsWith(const std::string& text, const std::string& start, std::size_t at = 0)
{
	return text.size() >= at + start.size() && text.compare(at, start.size(), start) == 0;
}

// Whether a word in it starts like this.
bool HasWord(const std::string& text, const std::string& start)
{
	for (std::size_t at = 0; at < text.size(); ++at)
		if ((at == 0 || text[at - 1] == ' ' || text[at - 1] == '/' || text[at - 1] == '-') && StartsWith(text, start, at))
			return true;
	return false;
}

// All of these are lower case. Lower ranks come first.
int Rank(PlaceKind kind, const std::string& ident, const std::string& name, const std::string& text)
{
	if (ident == text)
		return 0;
	if (StartsWith(ident, text))
		return 1;
	if (kind != PlaceKind::Airport)
		return kNoMatch;
	if (ident.size() == 4 && StartsWith(ident, text, 2))	// "kb" for EGKB
		return 1;
	if (HasWord(name, text))
		return 1;
	return text.size() > 1 && name.find(text) != std::string::npos ? 2 : kNoMatch;
}

template <typename Visit>
void ForEach(const SectorData& sector, Visit visit)
{
	static const std::pair<PlaceKind, const NameMap<NamedPoint> SectorData::*> kinds[] = {
		{ PlaceKind::Airport, &SectorData::airports }, { PlaceKind::Vor, &SectorData::vors },
		{ PlaceKind::Ndb, &SectorData::ndbs }, { PlaceKind::Fix, &SectorData::fixes } };
	for (const auto& kind : kinds)
		for (const auto& entry : (sector.*kind.second).All())
			visit(kind.first, entry.first, entry.second.position);
}

} // namespace

bool FindPlace(const SectorData& sector, const std::string& ident, Place& place)
{
	const std::string wanted = Lower(Trim(ident));
	bool found = false;
	if (!wanted.empty())
		ForEach(sector, [&](PlaceKind kind, const std::string& name, const GeoPoint& position)
		{
			if (found || Lower(name) != wanted)
				return;
			found = true;
			place = Place();
			place.kind = kind;
			place.ident = name;
			place.name = kind == PlaceKind::Airport ? AirportName(sector, name) : std::string();
			place.position = position;
		});
	return found;
}

std::vector<Place> SearchPlaces(const SectorData& sector, const std::string& text, const GeoPoint& from, std::size_t most)
{
	const std::string wanted = Lower(Trim(text));
	std::vector<std::pair<int, Place>> found;
	ForEach(sector, [&](PlaceKind kind, const std::string& ident, const GeoPoint& position)
	{
		const std::string name = kind == PlaceKind::Airport ? AirportName(sector, ident) : std::string();
		const int rank = !wanted.empty() ? Rank(kind, Lower(ident), Lower(name), wanted) : kind == PlaceKind::Airport ? 0 : kNoMatch;
		if (rank == kNoMatch)
			return;
		Place place;
		place.kind = kind;
		place.ident = ident;
		place.name = name;
		place.position = position;
		place.distance = Miles(from, position);
		found.emplace_back(rank, std::move(place));
	});
	std::sort(found.begin(), found.end(), [](const std::pair<int, Place>& a, const std::pair<int, Place>& b)
	{
		return std::tie(a.first, a.second.kind, a.second.distance, a.second.ident) < std::tie(b.first, b.second.kind, b.second.distance, b.second.ident);
	});
	std::vector<Place> places;
	for (std::size_t i = 0; i < std::min(most, found.size()); ++i)
		places.push_back(std::move(found[i].second));
	return places;
}

std::string NameOfPoint(const SectorData& sector, const GeoPoint& point)
{
	std::string airport, other;
	double nearestAirport = kNameReach, nearestOther = kPointReach;
	ForEach(sector, [&](PlaceKind kind, const std::string& ident, const GeoPoint& position)
	{
		const double distance = Miles(point, position);
		std::string& name = kind == PlaceKind::Airport ? airport : other;
		double& nearest = kind == PlaceKind::Airport ? nearestAirport : nearestOther;
		if (distance < nearest)
			nearest = distance, name = ident;
	});
	return airport.empty() ? other : airport;
}

std::string AirportInView(const SectorData& sector, const std::string& named, const GeoPoint& middle, double reach)
{
	const NamedPoint* const own = sector.airports.Find(named);
	const double toOwn = own == nullptr ? 1e9 : Miles(middle, own->position);
	if (reach > kNearAirport && toOwn < reach)
		return named;	// zoomed out from it, with others around

	// Only airports with a runway. The sector file has helipads and the like as well.
	std::string nearest;
	double distance = 1e9;
	for (const auto& airport : sector.airports.All())
	{
		const double miles = Miles(middle, airport.second.position);
		if (miles < distance && sector.airportNames.count(airport.first) != 0)
			distance = miles, nearest = airport.first;
	}
	if (distance <= kOnAirport)
		return nearest;
	if (toOwn <= kNearAirport)
		return named;
	return distance <= std::max(kNearAirport, reach) ? nearest : named;
}

} // namespace ESMiniView
