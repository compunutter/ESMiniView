#pragma once

#include "Projection.hpp"
#include "Scene.hpp"
#include "TagPlaces.hpp"
#include "Traffic.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <memory>

namespace ESMiniView
{

// Draws aircraft as a ground radar does: their shape at its real size, where they came from,
// and a label in a coloured box. The shapes are smooth and the boxes may be translucent, so
// this uses GDI+.
class GroundRenderer
{
public:
	// The map is drawn already, with its corner at the given place of the device context. The
	// options are those of the scene, but for the airport. Labels go where they were moved to,
	// and are added to those drawn.
	void Draw(HDC dc, int left, int top, const Scene& scene, const Projection& projection,
		const Traffic& traffic, const GroundProfile& profile, const GroundOptions& options, bool labels, TagPlaces& places);

	// How many past positions a view needs.
	static int HistoryOf(const GroundOptions& options);

private:
	struct Session;
	std::shared_ptr<Session> m_Session;		// GDI+ stays loaded while a window needs it
};

struct LabelPlace
{
	double left = 0.0, top = 0.0;
	double lineX = 0.0, lineY = 0.0;	// where the leader line meets the box
};

// Puts a box of this size around an aircraft at the origin of the label's leader line:
// straight above it, or when that spot is taken as near to that as there is room.
LabelPlace PlaceLabel(double x, double y, double width, double height, double leader, const std::vector<RECT>& taken);

} // namespace ESMiniView
