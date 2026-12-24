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

} // namespace ESMiniView
