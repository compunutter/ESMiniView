#pragma once

#include "GroundRenderer.hpp"
#include "Renderer.hpp"

#include <memory>
#include <string>
#include <vector>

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

// A place and how much around it to show, for windows of any size.
struct MapArea
{
	GeoPoint center;
	double width = 0.0;		// nautical miles, as the sector file counts them
	double height = 0.0;
	bool turned = false;	// otherwise it has the rotation of the view
	double rotation = 0.0;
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
	void SetTraffic(std::shared_ptr<const Traffic> traffic);

	void Resize(int width, int height);
	void Pan(int dx, int dy);
	void Zoom(int x, int y, double steps);
	void Fit();
	void Rotate(double degrees);
	void RotateAsView();
	bool Turned() const { return m_Turned; }
	double Rotation() const { return m_Rotation; }
	MapPosition Position() const;

	// Places. Centring keeps the zoom and the rotation, showing an area sets them.
	GeoPoint Middle() const;
	void Center(const GeoPoint& point);
	MapArea Area() const;			// what the window shows now
	void Show(const MapArea& area);
	bool IsAt(const MapArea& area) const;	// whether showing it would change nothing

	// Draws at the given corner of the device context.
	void Draw(HDC dc, int left, int top);

	// Tags as they were last drawn, by the callsign of their aircraft. One that is moved keeps
	// its distance from the aircraft until that is gone.
	std::string TagAt(int x, int y) const;	// empty when there is none
	void MoveTag(const std::string& callsign, int dx, int dy);
	bool HasMovedTags() const { return !m_Tags.moved.empty(); }
	void PutTagsBack() { m_Tags.moved.clear(); }

	bool aircraft = true;
	bool tags = true;

	// What to use instead of the tags the view asks for, or empty. This is the name of a tag
	// family, or "vSMR" and the name of one of that plugin's profiles.
	std::string tagFamily;

	std::vector<std::string> TagChoices() const;
	std::string TagsOfView() const;
	std::string GroundLabelsOfView() const;	// empty when the profile has none
	std::string TagsInUse() const;		// the choice, unless this profile does not have it
	TrafficNeeds Needs() const;
	std::string GroundAirport() const;	// what ground labels take as home, empty when the view names none

private:
	Projection For(const MapArea& area) const;
	const GroundProfile* Ground(const std::string& name) const;
	void Release();
	void SetRotation(double degrees);

	std::shared_ptr<const Scene> m_Scene;
	std::shared_ptr<const Traffic> m_Traffic;
	Projection m_Projection;
	Renderer m_Renderer;
	GroundRenderer m_GroundRenderer;
	TagPlaces m_Tags;
	HBITMAP m_Bitmap = NULL;
	int m_BitmapWidth = 0;
	int m_BitmapHeight = 0;
	bool m_Fitted = true;
	bool m_Turned = false;
	double m_Rotation = 0.0;
	bool m_Stale = true;
};

} // namespace ESMiniView
