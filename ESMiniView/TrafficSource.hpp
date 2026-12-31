#pragma once

#include "TopSky.hpp"
#include "Traffic.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <EuroScopePlugIn.h>

namespace ESMiniView
{

// Who the user is, who else is online, and the runways in use.
Session CollectSession(EuroScopePlugIn::CPlugIn& plugin);

// Copies every aircraft EuroScope knows of.
Traffic CollectTraffic(EuroScopePlugIn::CPlugIn& plugin, const TrafficNeeds& needs);

} // namespace ESMiniView
