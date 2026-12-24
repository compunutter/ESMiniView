#pragma once

#include <algorithm>
#include <cmath>

namespace ESMiniView
{

// World coordinates are nautical miles: longitude and latitude times the two factors in the
// sector file's [INFO] section. EuroScope's own projection is exactly this and nothing more.
struct WorldPoint
{
	double x = 0.0;		// east
	double y = 0.0;		// north
};

struct Pixel
{
	long x = 0;
	long y = 0;
};

// The same direction, from 0 up to 360.
inline double WholeTurn(double degrees)
{
	const double rest = std::fmod(degrees, 360.0);
	return rest < 0.0 ? rest + 360.0 : rest;
}

// The rotation a number of steps on, by way of the multiples of the step. That way any
// rotation leads back to north up.
inline double StepRotation(double degrees, double step, int steps)
{
	const double at = degrees / step;
	return WholeTurn(((steps > 0 ? std::floor(at + 1e-6) : std::ceil(at - 1e-6)) + steps) * step);
}

struct Projection
{
	WorldPoint center;
	double scale = 1.0;		// pixels per nautical mile
	int width = 1;
	int height = 1;

	// Turns the map clockwise.
	void SetRotation(double degrees)
	{
		const double radians = degrees * 3.14159265358979323846 / 180.0;
		m_Sin = std::sin(radians);
		m_Cos = std::cos(radians);
	}

	// Shows the whole area. The axis with room to spare is widened around the centre.
	void Fit(const WorldPoint& southWest, const WorldPoint& northEast)
	{
		center.x = (southWest.x + northEast.x) / 2.0;
		center.y = (southWest.y + northEast.y) / 2.0;
		const double spanX = std::max(1e-6, northEast.x - southWest.x);
		const double spanY = std::max(1e-6, northEast.y - southWest.y);
		scale = std::min(std::max(1, width - 1) / spanX, std::max(1, height - 1) / spanY);
	}

	// Screen position before it is cut to whole pixels.
	WorldPoint ToScreen(const WorldPoint& point) const
	{
		const double east = (point.x - center.x) * scale;
		const double north = (point.y - center.y) * scale;
		return { (width - 1) / 2.0 + east * m_Cos + north * m_Sin, (height - 1) / 2.0 + east * m_Sin - north * m_Cos };
	}

	Pixel ToPixel(const WorldPoint& point) const
	{
		const WorldPoint screen = ToScreen(point);
		return { Whole(screen.x), Whole(screen.y) };
	}

	WorldPoint ToWorld(double x, double y) const
	{
		const double right = (x - (width - 1) / 2.0) / scale;
		const double up = ((height - 1) / 2.0 - y) / scale;
		WorldPoint point;
		point.x = center.x + right * m_Cos - up * m_Sin;
		point.y = center.y + right * m_Sin + up * m_Cos;
		return point;
	}

	// Half the diagonal, in world units: nothing further than this from the centre can show.
	double Reach() const
	{
		return std::sqrt(static_cast<double>(width) * width + static_cast<double>(height) * height) / 2.0 / scale;
	}

private:
	// GDI misbehaves with coordinates beyond 27 bits.
	static long Whole(double value)
	{
		return static_cast<long>(std::floor(std::max(-1.0e8, std::min(1.0e8, value))));
	}

	double m_Sin = 0.0;
	double m_Cos = 1.0;
};

} // namespace ESMiniView
