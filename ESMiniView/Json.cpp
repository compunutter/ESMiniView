#include "Json.hpp"

#include <charconv>
#include <cmath>

namespace ESMiniView
{
namespace
{

const int kDeepest = 100;	// levels, so that a broken file cannot use up the stack

void AppendUtf8(std::string& text, unsigned code)
{
	if (code < 0x80)
		text.push_back(static_cast<char>(code));
	else if (code < 0x800)
	{
		text.push_back(static_cast<char>(0xC0 | (code >> 6)));
		text.push_back(static_cast<char>(0x80 | (code & 0x3F)));
	}
	else if (code < 0x10000)
	{
		text.push_back(static_cast<char>(0xE0 | (code >> 12)));
		text.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
		text.push_back(static_cast<char>(0x80 | (code & 0x3F)));
	}
	else
	{
		text.push_back(static_cast<char>(0xF0 | (code >> 18)));
		text.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
		text.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
		text.push_back(static_cast<char>(0x80 | (code & 0x3F)));
	}
}

} // namespace

class JsonReader
{
public:
	explicit JsonReader(std::string_view text) : m_Rest(text) {}

	bool Whole(Json& value)
	{
		if (m_Rest.substr(0, 3) == "\xEF\xBB\xBF")
			m_Rest.remove_prefix(3);
		if (!Value(value, 0))
			return false;
		Blanks();
		return m_Rest.empty();
	}

private:
	void Blanks()
	{
		const std::size_t start = m_Rest.find_first_not_of(" \t\r\n");
		m_Rest.remove_prefix(start == std::string_view::npos ? m_Rest.size() : start);
	}

	bool Take(char character)
	{
		Blanks();
		if (m_Rest.empty() || m_Rest.front() != character)
			return false;
		m_Rest.remove_prefix(1);
		return true;
	}

	bool Word(std::string_view word)
	{
		if (m_Rest.substr(0, word.size()) != word)
			return false;
		m_Rest.remove_prefix(word.size());
		return true;
	}

	bool Value(Json& value, int depth)
	{
		Blanks();
		if (m_Rest.empty() || depth > kDeepest)
			return false;
		switch (m_Rest.front())
		{
		case '{': return Object(value, depth);
		case '[': return List(value, depth);
		case '"':
			value.m_Kind = Json::Kind::Text;
			return Text(value.m_Text);
		case 't':
			value.m_Kind = Json::Kind::Boolean;
			value.m_Number = 1.0;
			return Word("true");
		case 'f':
			value.m_Kind = Json::Kind::Boolean;
			return Word("false");
		case 'n': return Word("null");
		default: break;
		}
		value.m_Kind = Json::Kind::Number;
		const char* const end = m_Rest.data() + m_Rest.size();
		const std::from_chars_result result = std::from_chars(m_Rest.data(), end, value.m_Number);
		if (result.ec != std::errc() || !std::isfinite(value.m_Number))
			return false;
		m_Rest.remove_prefix(result.ptr - m_Rest.data());
		return true;
	}

	bool Object(Json& value, int depth)
	{
		value.m_Kind = Json::Kind::Object;
		Take('{');
		if (Take('}'))
			return true;
		do
		{
			value.m_Members.emplace_back();
			Blanks();
			if (!Text(value.m_Members.back().first) || !Take(':') || !Value(value.m_Members.back().second, depth + 1))
				return false;
		} while (Take(','));
		return Take('}');
	}

	bool List(Json& value, int depth)
	{
		value.m_Kind = Json::Kind::List;
		Take('[');
		if (Take(']'))
			return true;
		do
		{
			value.m_Items.emplace_back();
			if (!Value(value.m_Items.back(), depth + 1))
				return false;
		} while (Take(','));
		return Take(']');
	}

	bool Hex(unsigned& code)
	{
		if (m_Rest.size() < 4)
			return false;
		const std::from_chars_result result = std::from_chars(m_Rest.data(), m_Rest.data() + 4, code, 16);
		if (result.ec != std::errc() || result.ptr != m_Rest.data() + 4)
			return false;
		m_Rest.remove_prefix(4);
		return true;
	}

	bool Text(std::string& text)
	{
		if (m_Rest.empty() || m_Rest.front() != '"')
			return false;
		m_Rest.remove_prefix(1);
		for (;;)
		{
			const std::size_t plain = m_Rest.find_first_of("\"\\");
			if (plain == std::string_view::npos || plain + 1 >= m_Rest.size() + (m_Rest[plain] == '"' ? 1 : 0))
				return false;
			text.append(m_Rest.substr(0, plain));
			const char stop = m_Rest[plain];
			m_Rest.remove_prefix(plain + 1);
			if (stop == '"')
				return true;

			const char escape = m_Rest.front();
			m_Rest.remove_prefix(1);
			switch (escape)
			{
			case 'n': text.push_back('\n'); break;
			case 't': text.push_back('\t'); break;
			case 'r': text.push_back('\r'); break;
			case 'b': text.push_back('\b'); break;
			case 'f': text.push_back('\f'); break;
			case '"':
			case '\\':
			case '/': text.push_back(escape); break;
			case 'u':
			{
				unsigned code = 0, low = 0;
				if (!Hex(code))
					return false;
				if (code >= 0xD800 && code < 0xDC00)
				{
					if (!Word("\\u") || !Hex(low) || low < 0xDC00 || low > 0xDFFF)
						return false;
					code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
				}
				AppendUtf8(text, code);
				break;
			}
			default: return false;
			}
		}
	}

	std::string_view m_Rest;
};

bool Json::Parse(std::string_view text, Json& value)
{
	value = Json();
	if (JsonReader(text).Whole(value))
		return true;
	value = Json();
	return false;
}

const Json& Json::operator[](const char* name) const
{
	static const Json none;
	for (const auto& member : m_Members)
		if (member.first == name)
			return member.second;
	return none;
}

int Json::Whole(int fallback) const
{
	return m_Kind == Kind::Number && std::fabs(m_Number) < 1.0e9 ? static_cast<int>(std::lround(m_Number)) : fallback;
}

} // namespace ESMiniView
