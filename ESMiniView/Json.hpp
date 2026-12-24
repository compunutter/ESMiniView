#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ESMiniView
{

// A value of a JSON file. Looking up something that is not there gives an empty value, so
// that a settings file with parts missing needs no checks on the way down.
class Json
{
public:
	enum class Kind { Null, Boolean, Number, Text, List, Object };

	// False when the text is not valid JSON.
	static bool Parse(std::string_view text, Json& value);

	Kind GetKind() const { return m_Kind; }
	const Json& operator[](const char* name) const;
	const std::vector<Json>& Items() const { return m_Items; }
	const std::vector<std::pair<std::string, Json>>& Members() const { return m_Members; }

	bool Boolean(bool fallback) const { return m_Kind == Kind::Boolean ? m_Number != 0.0 : fallback; }
	double Number(double fallback) const { return m_Kind == Kind::Number ? m_Number : fallback; }
	int Whole(int fallback) const;
	std::string Text(const std::string& fallback = std::string()) const { return m_Kind == Kind::Text ? m_Text : fallback; }

private:
	friend class JsonReader;

	Kind m_Kind = Kind::Null;
	double m_Number = 0.0;
	std::string m_Text;		// UTF-8
	std::vector<Json> m_Items;
	std::vector<std::pair<std::string, Json>> m_Members;
};

} // namespace ESMiniView
