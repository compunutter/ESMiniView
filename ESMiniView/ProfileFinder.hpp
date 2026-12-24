#pragma once

#include <string>

namespace ESMiniView
{

// Works out which profile EuroScope is running, which the plugin SDK does not tell. Empty
// when it cannot be found.
//
// EuroScope is given its profile once, when it starts: on its command line, or in the dialog
// it opens otherwise. It records the choice made in the dialog in the registry before it
// loads the plugins, but not a profile from the command line.
//
// A second EuroScope overwrites the registry value, so the one seen first is kept. It is
// kept in the environment of the process, where it outlives a reload of the plugin.
std::string FindActiveProfile();

} // namespace ESMiniView
