#pragma once

#include "Traffic.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <EuroScopePlugIn.h>

namespace ESMiniView
{

// Copies every aircraft EuroScope knows of, with up to the given number of past positions.
Traffic CollectTraffic(EuroScopePlugIn::CPlugIn& plugin, int history);

} // namespace ESMiniView
