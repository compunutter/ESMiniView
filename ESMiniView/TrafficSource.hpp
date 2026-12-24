#pragma once

#include "Traffic.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <EuroScopePlugIn.h>

namespace ESMiniView
{

// Copies every aircraft EuroScope knows of.
Traffic CollectTraffic(EuroScopePlugIn::CPlugIn& plugin, const TrafficNeeds& needs);

} // namespace ESMiniView
