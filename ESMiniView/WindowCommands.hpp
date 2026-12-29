#pragma once

#include <string>

namespace ESMiniView
{

struct WindowCommand
{
	enum class Action { Unknown, Toggle, Show, Hide, Reset, Reload, New, List, Name, Remove, Rotate, Tags, Update, Center };

	Action action = Action::Unknown;
	int number = 0;		// the window it is for, or 0 for all of them
	std::string text;	// the new name, the degrees, the tags, the place, or on or off
};

// Reads ".miniview [number] [action] [text]". False when the line is not meant for this
// plugin; a line that is but makes no sense gives Action::Unknown.
bool ParseCommand(const std::string& line, WindowCommand& command);

} // namespace ESMiniView
