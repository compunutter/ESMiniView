#include "Bookmarks.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

namespace ESMiniView
{
namespace
{

const char* const kHeader[] = {
	"; Bookmarks of ESMiniView, in the order of their buttons:",
	"; view | name | latitude, longitude | nautical miles across, and high | degrees turned, if it was",
	"; The view * means every view.",
};
const char kEverywhere[] = "*";
const std::size_t kLongestName = 40;

std::string CleanName(std::string name)
{
	for (char& character : name)
	{
		if (character == '|')
			character = '/';
		else if (static_cast<unsigned char>(character) < ' ')
			character = ' ';
	}
	name = Trim(name);
	return Trim(name.substr(0, kLongestName));
}

bool TwoNumbers(std::string_view text, double& first, double& second)
{
	std::vector<std::string_view> parts;
	Split(text, ',', parts);
	if (parts.size() != 2)
		return false;
	first = ToDouble(parts[0], 1e9);
	second = ToDouble(parts[1], 1e9);
	return first != 1e9 && second != 1e9 && std::isfinite(first) && std::isfinite(second);
}

bool ReadLine(std::string_view line, Bookmark& bookmark)
{
	std::vector<std::string_view> fields;
	Split(line, '|', fields);
	if (fields.size() < 4 || fields.size() > 5)
		return false;
	bookmark = Bookmark();
	bookmark.view = Trim(std::string(fields[0]));
	bookmark.name = CleanName(std::string(fields[1]));
	MapArea& area = bookmark.area;
	if (bookmark.view.empty() || bookmark.name.empty()
		|| !TwoNumbers(fields[2], area.center.lat, area.center.lon) || !TwoNumbers(fields[3], area.width, area.height)
		|| std::fabs(area.center.lat) > 90.0 || std::fabs(area.center.lon) > 180.0 || area.width <= 0.0 || area.height <= 0.0)
		return false;
	if (bookmark.view == kEverywhere)
		bookmark.view.clear();
	const std::string turned = fields.size() < 5 ? std::string() : Trim(std::string(fields[4]));
	if (!turned.empty())
	{
		area.rotation = ToDouble(turned, 1e9);
		area.turned = std::fabs(area.rotation) <= 360.0;
		if (!area.turned)
			return false;
	}
	return true;
}

std::string LineOf(const Bookmark& bookmark)
{
	const MapArea& area = bookmark.area;
	char numbers[160];
	snprintf(numbers, sizeof(numbers), " | %.6f, %.6f | %.6g, %.6g |", area.center.lat, area.center.lon, area.width, area.height);
	std::string line = (bookmark.view.empty() ? kEverywhere : bookmark.view) + " | " + bookmark.name + numbers;
	if (area.turned)
	{
		snprintf(numbers, sizeof(numbers), " %.2f", area.rotation);
		line += numbers;
	}
	return line;
}

bool Same(const std::string& left, const std::string& right)
{
	return Lower(left) == Lower(right);
}

bool ShownIn(const Bookmark& bookmark, const std::string& view)
{
	return bookmark.view.empty() || Same(bookmark.view, view);
}

} // namespace

std::string ViewKey(const std::string& path)
{
	const std::string folder = FileName(DirectoryOf(path));
	return folder.empty() ? FileName(path) : folder + "\\" + FileName(path);
}

Bookmarks::Bookmarks(std::vector<std::string> files)
	: m_Files(std::move(files))
{
	Refresh();
}

std::string Bookmarks::Path() const
{
	return !m_Path.empty() ? m_Path : m_Files.empty() ? std::string() : m_Files.front();
}

bool Bookmarks::Refresh()
{
	std::string path;
	for (const std::string& file : m_Files)
		if (FileExists(file))
			path = file;
	const unsigned long long stamp = path.empty() ? 0 : FileStamp(path);
	if (path == m_Path && stamp == m_Stamp && !m_Unread)
		return false;

	// It may be in use by another program right now, or not be here yet when it is on a
	// shared drive. What was read before stays, and nothing is written over it.
	std::string text;
	m_Unread = !path.empty() && !ReadWholeFile(path, text);
	m_Path = path;
	if (m_Unread)
		return false;
	m_Stamp = stamp;
	Read(text);
	return true;
}

void Bookmarks::Read(const std::string& text)
{
	m_All.clear();
	m_Others.clear();
	LineReader lines(text);
	std::string_view line;
	while (lines.Next(line))
	{
		Bookmark bookmark;
		if (ReadLine(line, bookmark))
		{
			// The name tells them apart, so a second one of the same name could not be used.
			if (IndexOf(bookmark) == m_All.size())
				m_All.push_back(std::move(bookmark));
		}
		else if (!Trim(std::string(line)).empty() && std::find(std::begin(kHeader), std::end(kHeader), line) == std::end(kHeader))
			m_Others.emplace_back(line);
	}
}

bool Bookmarks::Save()
{
	if (m_Unread)
		return false;
	std::string text;
	for (const char* const line : kHeader)
		text += std::string(line) + "\r\n";
	for (const Bookmark& bookmark : m_All)
		text += LineOf(bookmark) + "\r\n";
	for (const std::string& line : m_Others)
		text += line + "\r\n";

	std::vector<std::string> files = m_Files;
	if (!m_Path.empty())
		files.insert(files.begin(), m_Path);
	for (const std::string& file : files)
	{
		if (!WriteWholeFile(file, text))
			continue;
		m_Path = file;
		m_Stamp = FileStamp(file);
		return true;
	}
	return false;
}

std::vector<Bookmark> Bookmarks::For(const std::string& view) const
{
	std::vector<Bookmark> found;
	std::copy_if(m_All.begin(), m_All.end(), std::back_inserter(found), [&](const Bookmark& bookmark) { return ShownIn(bookmark, view); });
	return found;
}

bool Bookmarks::Find(const std::string& view, const std::string& name, Bookmark& bookmark) const
{
	const std::string wanted = CleanName(name);
	const auto found = std::find_if(m_All.begin(), m_All.end(),
		[&](const Bookmark& other) { return ShownIn(other, view) && Same(other.name, wanted); });
	if (found == m_All.end())
		return false;
	bookmark = *found;
	return true;
}

std::size_t Bookmarks::IndexOf(const Bookmark& bookmark) const
{
	return static_cast<std::size_t>(std::find_if(m_All.begin(), m_All.end(),
		[&](const Bookmark& other) { return Same(other.view, bookmark.view) && Same(other.name, bookmark.name); }) - m_All.begin());
}

std::string Bookmarks::FreeName(const std::string& view, const std::string& name) const
{
	Bookmark other;
	std::string free = name;
	for (int number = 2; Find(view, free, other); ++number)
	{
		const std::string end = " " + std::to_string(number);
		free = Trim(name.substr(0, kLongestName - end.size())) + end;
	}
	return free;
}

bool Bookmarks::Add(Bookmark bookmark)
{
	Refresh();
	bookmark.name = CleanName(bookmark.name);
	if (bookmark.name.empty())
		return true;
	bookmark.name = FreeName(bookmark.view, bookmark.name);
	m_All.push_back(std::move(bookmark));
	return Save();
}

bool Bookmarks::Rename(const Bookmark& bookmark, const std::string& name)
{
	Refresh();
	const std::size_t index = IndexOf(bookmark);
	const std::string clean = CleanName(name);
	if (index == m_All.size() || clean.empty() || clean == m_All[index].name)
		return true;
	m_All[index].name.clear();		// so that it is not in its own way
	m_All[index].name = FreeName(bookmark.view, clean);
	return Save();
}

bool Bookmarks::Replace(const Bookmark& bookmark, const MapArea& area)
{
	Refresh();
	const std::size_t index = IndexOf(bookmark);
	if (index == m_All.size())
		return true;
	m_All[index].area = area;
	return Save();
}

bool Bookmarks::Move(const Bookmark& bookmark, const std::string& view, int by)
{
	Refresh();
	const std::size_t index = IndexOf(bookmark);
	if (index == m_All.size())
		return true;
	const int step = by < 0 ? -1 : 1;
	for (int at = static_cast<int>(index) + step; at >= 0 && at < static_cast<int>(m_All.size()); at += step)
	{
		if (!ShownIn(m_All[at], view))
			continue;
		std::swap(m_All[index], m_All[at]);
		return Save();
	}
	return true;
}

bool Bookmarks::SetEverywhere(const Bookmark& bookmark, const std::string& view, bool everywhere)
{
	Refresh();
	const std::size_t index = IndexOf(bookmark);
	const std::string wanted = everywhere ? std::string() : view;
	if (index == m_All.size() || Same(m_All[index].view, wanted))
		return true;
	Bookmark changed = m_All[index];
	changed.view = wanted;
	const std::string name = changed.name;
	for (int number = 2; IndexOf(changed) != m_All.size(); ++number)
		changed.name = name + " " + std::to_string(number);
	m_All[index] = changed;
	return Save();
}

bool Bookmarks::Remove(const Bookmark& bookmark)
{
	Refresh();
	const std::size_t index = IndexOf(bookmark);
	if (index == m_All.size())
		return true;
	m_All.erase(m_All.begin() + index);
	return Save();
}

} // namespace ESMiniView
