#include "ProfileFinder.hpp"

#include "Paths.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ESMiniView
{

std::string FindActiveProfile()
{
	const std::string given = CommandLineProfile();
	if (!given.empty())
		return given;

	const char* name = "ESMINIVIEW_PROFILE";
	char buffer[2048];
	const DWORD length = GetEnvironmentVariableA(name, buffer, sizeof(buffer));
	std::string recorded;
	if (length > 0 && length < sizeof(buffer))
		recorded.assign(buffer, length);
	else
	{
		recorded = RegistryProfile();
		SetEnvironmentVariableA(name, recorded.c_str());
	}
	return FileExists(recorded) ? recorded : std::string();
}

} // namespace ESMiniView
