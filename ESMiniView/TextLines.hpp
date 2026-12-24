#pragma once

#include <charconv>
#include <string>
#include <string_view>
#include <vector>

namespace ESMiniView
{

// Walks a loaded file line by line without copying. Accepts LF and CRLF.
class LineReader
{
public:
	explicit LineReader(std::string_view text) : m_Rest(text) {}

	bool Next(std::string_view& line)
	{
		if (m_Rest.empty())
			return false;
		const std::size_t end = m_Rest.find('\n');
		line = m_Rest.substr(0, end);
		m_Rest = end == std::string_view::npos ? std::string_view() : m_Rest.substr(end + 1);
		if (!line.empty() && line.back() == '\r')
			line.remove_suffix(1);
		return true;
	}

private:
	std::string_view m_Rest;
};

inline bool SplitThree(std::string_view line, char separator,
	std::string_view& first, std::string_view& second, std::string_view& third)
{
	const std::size_t one = line.find(separator);
	if (one == std::string_view::npos)
		return false;
	const std::size_t two = line.find(separator, one + 1);
	if (two == std::string_view::npos)
		return false;
	first = line.substr(0, one);
	second = line.substr(one + 1, two - one - 1);
	third = line.substr(two + 1);
	return true;
}

inline void Split(std::string_view line, char separator, std::vector<std::string_view>& fields)
{
	fields.clear();
	for (;;)
	{
		const std::size_t end = line.find(separator);
		fields.push_back(line.substr(0, end));
		if (end == std::string_view::npos)
			return;
		line.remove_prefix(end + 1);
	}
}

inline double ToDouble(std::string_view text, double fallback = 0.0)
{
	while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '+'))
		text.remove_prefix(1);
	double value = fallback;
	const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), value);
	return result.ec == std::errc() ? value : fallback;
}

inline int ToInt(std::string_view text, int fallback = 0)
{
	while (!text.empty() && (text.front() == ' ' || text.front() == '\t' || text.front() == '+'))
		text.remove_prefix(1);
	int value = fallback;
	const std::from_chars_result result = std::from_chars(text.data(), text.data() + text.size(), value);
	return result.ec == std::errc() ? value : fallback;
}

} // namespace ESMiniView
