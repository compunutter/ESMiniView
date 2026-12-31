#pragma once

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace ESMiniView
{

typedef unsigned long Color;	// COLORREF: red + green * 256 + blue * 65536

struct Style
{
	Color color = 0x00808080;
	double size = 3.5;		// text size
	int lineStyle = 0;		// GDI pen style: solid, dash, dot, dash dot, dash dot dot
	int lineWidth = 0;
	int align = 7;			// see PlaceText in Renderer.cpp
};

struct SymbolStep
{
	enum Kind { MoveTo, LineTo, SetPixel, Arc, FillArc, Polygon };
	Kind kind = MoveTo;
	std::vector<int> values;
};

typedef std::vector<SymbolStep> SymbolShape;

// One step of a symbol, such as "LINETO 3 -3". EuroScope separates with blanks, TopSky with colons.
bool ParseStep(std::string_view text, char separator, SymbolStep& step);

// Extended centreline measurements, in nautical miles from the threshold.
struct CenterlineSetup
{
	double start = 1.0;
	double length = 14.0;
	double tickStart = 1.0;
	double tickInterval = 1.0;
	double tickLength = 0.3;
	double markerInterval = 5.0;
	double markerLength = 0.5;
	double vectorStart = 5.0;
	double vectorLength = 0.0;
	double vectorAngle = 30.0;
	double vectorBase = 0.0;
};

class Symbology
{
public:
	Symbology();

	bool Load(const std::string& path);
	bool LoadGeneral(const std::string& path);

	const Style& Get(const std::string& item) const;	// "Fixes:name"
	const SymbolShape& Shape(int number) const;

	CenterlineSetup centerline;
	bool zoomUnderMouse = false;
	int transitionAltitude = 6000;
	int clipArea = 0;

private:
	std::unordered_map<std::string, Style> m_Styles;
	std::unordered_map<int, SymbolShape> m_Shapes;
	Style m_Default;
	SymbolShape m_Empty;
};

} // namespace ESMiniView
