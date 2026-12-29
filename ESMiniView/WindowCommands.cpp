#include "WindowCommands.hpp"

#include "Paths.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>

namespace ESMiniView
{
namespace
{

std::string TakeWord(std::string& line)
{
	const std::size_t end = line.find_first_of(" \t");
	const std::string word = line.substr(0, end);
	line = end == std::string::npos ? std::string() : Trim(line.substr(end));
	return word;
}

bool IsNumber(const std::string& word)
{
	return !word.empty() && word.size() <= 3 && word.find_first_not_of("0123456789") == std::string::npos;
}

bool IsAngle(const std::string& word)
{
	double value = 0.0;
	const char* const end = word.data() + word.size();
	const std::from_chars_result result = std::from_chars(word.data(), end, value, std::chars_format::fixed);
	return result.ec == std::errc() && result.ptr == end && std::isfinite(value);
}

} // namespace

bool ParseCommand(const std::string& line, WindowCommand& command)
{
	typedef WindowCommand::Action Action;
	command = WindowCommand();

	std::string rest = Trim(line);
	if (!rest.empty() && rest[0] == '.')
		rest.erase(0, 1);
	if (Lower(TakeWord(rest)) != "miniview")
		return false;

	std::string word = TakeWord(rest);
	const bool numbered = IsNumber(word);
	if (numbered)
	{
		command.number = std::atoi(word.c_str());
		if (command.number == 0)
			return true;
		word = TakeWord(rest);
	}

	struct Entry
	{
		const char* word;
		Action action;
		bool all;		// makes sense without a number
		bool one;		// and with one
		bool text;		// more may follow
	};
	static const Entry entries[] = {
		{ "", Action::Toggle, true, true, false },
		{ "on", Action::Show, true, true, false },
		{ "off", Action::Hide, true, true, false },
		{ "reset", Action::Reset, true, true, false },
		{ "reload", Action::Reload, true, true, false },
		{ "new", Action::New, true, false, false },
		{ "list", Action::List, true, false, false },
		{ "name", Action::Name, false, true, true },
		{ "remove", Action::Remove, false, true, false },
		{ "rotate", Action::Rotate, true, true, true },
		{ "tags", Action::Tags, true, true, true },
		{ "update", Action::Update, true, false, true },
		{ "center", Action::Center, true, true, true },
		{ "centre", Action::Center, true, true, true },
	};
	word = Lower(word);
	for (const Entry& entry : entries)
	{
		if (word != entry.word || !(numbered ? entry.one : entry.all))
			continue;
		if (entry.action == Action::Update && !rest.empty())
		{
			rest = Lower(rest);
			if (rest != "on" && rest != "off")
				return true;
		}
		if (!rest.empty() && (!entry.text || (entry.action == Action::Rotate && !IsAngle(rest))))
			return true;
		command.text = rest;
		command.action = entry.action;
	}
	return true;
}

} // namespace ESMiniView
