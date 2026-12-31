#include "Symbology.hpp"

#include "Paths.hpp"
#include "TextLines.hpp"

namespace ESMiniView
{

bool ParseStep(std::string_view text, char separator, SymbolStep& step)
{
	std::size_t end = text.find(separator);
	const std::string_view command = text.substr(0, end);
	std::size_t needed = 0;
	if (command == "MOVETO") { step.kind = SymbolStep::MoveTo; needed = 2; }
	else if (command == "LINETO") { step.kind = SymbolStep::LineTo; needed = 2; }
	else if (command == "SETPIXEL") { step.kind = SymbolStep::SetPixel; needed = 2; }
	else if (command == "ARC") { step.kind = SymbolStep::Arc; needed = 5; }
	else if (command == "FILLARC") { step.kind = SymbolStep::FillArc; needed = 5; }
	else if (command == "POLYGON") { step.kind = SymbolStep::Polygon; needed = 4; }
	else
		return false;

	step.values.clear();
	while (end != std::string_view::npos)
	{
		text.remove_prefix(end + 1);
		end = text.find(separator);
		const std::string_view number = text.substr(0, end);
		if (!number.empty())
			step.values.push_back(ToInt(number));
	}
	return step.values.size() >= needed;
}

Symbology::Symbology()
{
	m_Styles["Sector:inactive sector background"].color = 0;
}

bool Symbology::Load(const std::string& path)
{
	std::string text;
	if (!ReadWholeFile(path, text))
		return false;

	int symbol = -1;
	LineReader lines(text);
	std::string_view line;
	std::vector<std::string_view> fields;
	while (lines.Next(line))
	{
		Split(line, ':', fields);
		if (fields.size() < 2)
			continue;
		if (fields[0] == "SYMBOL")
		{
			symbol = ToInt(fields[1], -1);
			m_Shapes[symbol].clear();
		}
		else if (fields[0] == "SYMBOLITEM")
		{
			SymbolStep step;
			if (symbol >= 0 && ParseStep(fields[1], ' ', step))
				m_Shapes[symbol].push_back(step);
		}
		else if (fields[0] == "m_ClipArea")
			clipArea = ToInt(fields[1]);
		else if (fields.size() >= 7)
		{
			Style& style = m_Styles[std::string(fields[0]) + ":" + std::string(fields[1])];
			style.color = static_cast<Color>(ToInt(fields[2])) & 0x00FFFFFF;
			style.size = ToDouble(fields[3], 3.5);
			style.lineStyle = ToInt(fields[4]);
			style.lineWidth = ToInt(fields[5]);
			style.align = ToInt(fields[6], 7);
		}
	}
	return true;
}

bool Symbology::LoadGeneral(const std::string& path)
{
	std::string text;
	if (!ReadWholeFile(path, text))
		return false;

	LineReader lines(text);
	std::string_view line;
	while (lines.Next(line))
	{
		const std::size_t colon = line.find(':');
		if (colon == std::string_view::npos)
			continue;
		const std::string_view key = line.substr(0, colon);
		const std::string_view value = line.substr(colon + 1);
		if (key == "m_CenterlineDme") centerline.start = ToDouble(value);
		else if (key == "m_CenterlineLength") centerline.length = ToDouble(value);
		else if (key == "m_CenterlineTickDme") centerline.tickStart = ToDouble(value);
		else if (key == "m_CenterlineTickInterval") centerline.tickInterval = ToDouble(value);
		else if (key == "m_CenterlineTickLength") centerline.tickLength = ToDouble(value);
		else if (key == "m_CenterlineMarkerInterval") centerline.markerInterval = ToDouble(value);
		else if (key == "m_CenterlineMarkerLength") centerline.markerLength = ToDouble(value);
		else if (key == "m_CenterlineVectorDme") centerline.vectorStart = ToDouble(value);
		else if (key == "m_CenterlineVectorLength") centerline.vectorLength = ToDouble(value);
		else if (key == "m_CenterlineVectorAngle") centerline.vectorAngle = ToDouble(value);
		else if (key == "m_CenterlineVectorBase") centerline.vectorBase = ToDouble(value);
		else if (key == "m_ZoomCenterUnderMouse") zoomUnderMouse = ToInt(value) != 0;
		else if (key == "m_TransitionAltitude") transitionAltitude = ToInt(value, 6000);
	}
	return true;
}

const Style& Symbology::Get(const std::string& item) const
{
	const auto found = m_Styles.find(item);
	return found == m_Styles.end() ? m_Default : found->second;
}

const SymbolShape& Symbology::Shape(int number) const
{
	const auto found = m_Shapes.find(number);
	return found == m_Shapes.end() ? m_Empty : found->second;
}

} // namespace ESMiniView
