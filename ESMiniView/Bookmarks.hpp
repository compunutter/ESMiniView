#pragma once

#include "MapView.hpp"

#include <string>
#include <vector>

namespace ESMiniView
{

struct Bookmark
{
	std::string view;	// the ViewKey of the view it was made in, or empty for one in every view
	std::string name;
	MapArea area;
};

// The folder and name of a view, "AC_S\S_Ground.asr". That stays the same when a pack is
// moved, and tells apart the views of one name that packs have.
std::string ViewKey(const std::string& path);

// The bookmarks of all views, in a text file that is saved with every change. All windows
// share them, and so do other EuroScopes that run at the same time.
//
// The name of a bookmark is its own among those of the same view. Changes to one that is no
// longer there do nothing.
class Bookmarks
{
public:
	// Where the file may be: next to the DLL, or in EuroScope's data folder for when that
	// cannot be written. The user's own is the second, so it wins when it is there.
	explicit Bookmarks(std::vector<std::string> files);

	bool Refresh();		// reads the file again if it is different now, and says whether it was

	std::vector<Bookmark> For(const std::string& view) const;	// in the order of the buttons
	bool Find(const std::string& view, const std::string& name, Bookmark& bookmark) const;

	// These return false when the change could not be saved. It is there until EuroScope ends.
	bool Add(Bookmark bookmark);		// a name that is taken gets a number
	bool Rename(const Bookmark& bookmark, const std::string& name);
	bool Replace(const Bookmark& bookmark, const MapArea& area);
	bool Move(const Bookmark& bookmark, const std::string& view, int by);	// among those of the view
	bool SetEverywhere(const Bookmark& bookmark, const std::string& view, bool everywhere);
	bool Remove(const Bookmark& bookmark);

	std::string Path() const;		// of the file in use

private:
	std::size_t IndexOf(const Bookmark& bookmark) const;
	std::string FreeName(const std::string& view, const std::string& name) const;
	void Read(const std::string& text);
	bool Save();

	std::vector<std::string> m_Files;
	std::string m_Path;				// empty until there is a file
	unsigned long long m_Stamp = 0;
	bool m_Unread = false;			// there is a file, but it could not be read
	std::vector<Bookmark> m_All;
	std::vector<std::string> m_Others;	// lines that make no sense, kept for whoever wrote them
};

} // namespace ESMiniView
