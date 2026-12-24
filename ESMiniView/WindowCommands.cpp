#include "WindowCommands.hpp"

#include "Paths.hpp"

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
	};
	static const Entry entries[] = {
		{ "", Action::Toggle, true, true },
		{ "on", Action::Show, true, true },
		{ "off", Action::Hide, true, true },
		{ "reset", Action::Reset, true, true },
		{ "reload", Action::Reload, true, true },
		{ "new", Action::New, true, false },
		{ "list", Action::List, true, false },
		{ "name", Action::Name, false, true },
		{ "remove", Action::Remove, false, true },
	};
	word = Lower(word);
	for (const Entry& entry : entries)
	{
		if (word != entry.word || !(numbered ? entry.one : entry.all))
			continue;
		if (entry.action == Action::Name)
			command.text = rest;
		else if (!rest.empty())
			return true;
		command.action = entry.action;
	}
	return true;
}

} // namespace ESMiniView
