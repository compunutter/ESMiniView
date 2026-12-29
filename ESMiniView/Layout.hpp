#pragma once

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace ESMiniView
{

// Finds a place for a window that leaves the title bars of the others free: the given one, or
// a few steps down and to the right of it, starting again at the far side when the client
// area ends.
inline RECT FreePlace(const RECT& wanted, const std::vector<RECT>& taken, const RECT& client)
{
	const LONG step = 28;
	const LONG width = wanted.right - wanted.left;
	const LONG height = wanted.bottom - wanted.top;
	const LONG roomX = std::max(1L, client.right - width + 1);
	const LONG roomY = std::max(1L, client.bottom - height + 1);

	const LONG left = std::max(0L, std::min(wanted.left, roomX - 1));
	const LONG top = std::max(0L, std::min(wanted.top, roomY - 1));

	RECT place = wanted;
	for (LONG i = 0; i < 200; ++i)
	{
		place.left = (left + i * step) % roomX;
		place.top = (top + i * step) % roomY;
		const bool free = std::none_of(taken.begin(), taken.end(), [&](const RECT& other)
			{ return std::abs(other.left - place.left) < step && std::abs(other.top - place.top) < step; });
		if (free)
			break;
	}
	place.right = place.left + width;
	place.bottom = place.top + height;
	return place;
}

struct RowSpan
{
	std::size_t first = 0;
	std::size_t count = 0;
};

// Which of a row of buttons to show when there may not be room for all: from the wished one
// on, or earlier when the ones after it leave room. The room kept free is for a button that
// leads to the others, and is only taken when it is needed. At least one is shown, however
// little of it fits.
inline RowSpan FitRow(const std::vector<int>& widths, int room, int kept, std::size_t wished)
{
	const auto fitting = [&](std::size_t from, int space)
	{
		std::size_t to = from;
		for (; to < widths.size() && widths[to] <= space; ++to)
			space -= widths[to];
		return to - from;
	};
	if (fitting(0, room) == widths.size())
		return { 0, widths.size() };
	std::size_t first = std::min(wished, widths.size() - 1);
	while (first > 0 && first - 1 + fitting(first - 1, room - kept) == widths.size())
		--first;
	return { first, std::max<std::size_t>(1, fitting(first, room - kept)) };
}

} // namespace ESMiniView
