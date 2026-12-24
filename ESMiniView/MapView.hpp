#pragma once

#include "Renderer.hpp"

#include <memory>
#include <string>

namespace ESMiniView
{

// Where the user has panned, zoomed and turned to. While it is fitted the map shows the area
// saved in the view, whatever the size of the window. Until it is turned it has the rotation
// saved there.
struct MapPosition
{
	bool turned = false;
	double rotation = 0.0;	// degrees clockwise
	bool fitted = true;
	GeoPoint center;
	double scale = 0.0;		// pixels per nautical mile
};

// A scene with a position and the current traffic. The map is kept in a bitmap, so that new
// aircraft positions cost no more than a copy and the aircraft themselves.
class MapView
{
public:
	MapView() = default;
	~MapView();
	MapView(const MapView&) = delete;
	MapView& operator=(const MapView&) = delete;

	void SetScene(std::shared_ptr<const Scene> scene, const MapPosition& position);
	const Scene* GetScene() const { return m_Scene.get(); }
	void SetTraffic(std::shared_ptr<const Traffic> traffic) { m_Traffic = std::move(traffic); }

	void Resize(int width, int height);
	void Pan(int dx, int dy);
	void Zoom(int x, int y, double steps);
	void Fit();
	void Rotate(double degrees);
	void RotateAsView();
	bool Turned() const { return m_Turned; }
	double Rotation() const { return m_Rotation; }
	MapPosition Position() const;

	// Draws at the given corner of the device context.
	void Draw(HDC dc, int left, int top);

	bool aircraft = true;
	bool tags = true;
	std::string tagFamily;	// instead of the one the view asks for, or empty

	// The family chosen, unless this profile does not have it.
	std::string TagsInUse() const;

private:
	void Release();
	void SetRotation(double degrees);

	std::shared_ptr<const Scene> m_Scene;
	std::shared_ptr<const Traffic> m_Traffic;
	Projection m_Projection;
	Renderer m_Renderer;
	HBITMAP m_Bitmap = NULL;
	int m_BitmapWidth = 0;
	int m_BitmapHeight = 0;
	bool m_Fitted = true;
	bool m_Turned = false;
	double m_Rotation = 0.0;
	bool m_Stale = true;
};

} // namespace ESMiniView
