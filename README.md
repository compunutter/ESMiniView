# ESMiniView

EuroScope plugin that shows more radar views in small windows inside the main one.

Each window can be moved, resized, collapsed, panned and zoomed. It draws any view (`.asr` file) of any profile (`.prf` file), whichever views EuroScope itself has open.

![A Gatwick radar view in EuroScope with three mini windows on top: the Gatwick and Heathrow ground views and the Gatwick approach](docs/overview.png)

*A radar view with three mini windows. The traffic in all pictures here is made up.*

## Choosing a view

1. The first window starts with the profiles in the folder of the profile EuroScope is running, which is marked *in use*. **Browse for another profile...** opens one from anywhere else.
2. Choosing a profile lists the views it names. A view whose file is missing is greyed out.
3. Choosing a view draws it. The menu button at the top left goes back to the list.

![The list of profiles, and the list of views after choosing one](docs/choose-view.png)

## Using a window

| Action | Effect |
|---|---|
| Drag the title bar | Move |
| Drag an edge or corner | Resize |
| Double click the title bar, or the arrow button | Collapse to the title bar, and back |
| Drag the map | Pan |
| Drag a tag | [Move it](#moving-and-clicking-tags) |
| Click a tag | Select the aircraft in EuroScope |
| Mouse wheel | Zoom |
| Shift + mouse wheel | Turn the map, 5 degrees at a time |
| **Go to...** | Move the map to an [airport, navaid or fix](#going-to-a-place) |
| **+** | [Bookmark](#bookmarks) what the window shows |
| Close button | Hide the window. It keeps its view and place |
| Click anywhere in it | Bring it in front of the other mini windows |
| Right click | Menu with these and the choices below |

The menu can also reset pan and zoom, choose another view, and turn aircraft and tags on or off. For views of a profile with TopSky it has [TopSky's maps](#topsky-maps).

**Rotate** in the menu puts north, east, south or west at the top. A view starts with the rotation saved in it, and **As the view asks** goes back to that. Choosing another view does too.

**Tags** in the menu lists the tag families in the profile's tag settings, to use in this window instead of the one the view asks for. The choice stays when the window shows another view. Where the profile of that view has no such family, the view's own is used. Families that are *mostly left out* are made of items from another plugin, which cannot be read, so little more than the callsign and level remains of them.

![The right-click menu with the Tags list open](docs/tags-menu.png)

### Moving and clicking tags

Drag a tag or a ground label with the left mouse button to put it somewhere else. It keeps that distance from the aircraft, with a line between the two, until the aircraft is gone, another view is chosen or EuroScope is closed. Other ground labels make room for it. Each window has its own arrangement, and nothing moves in EuroScope itself.

**Put moved tags back** under **Tags** in the right-click menu undoes this for the whole window.

A click on a tag makes its aircraft the selected one (ASEL) in EuroScope, so that what you type or press next is for that aircraft.

## Going to a place

Many packs have one ground view for all their smaller airports, to be moved to the one you want with `.center`. In a mini window the row under the title bar does that.

**Go to...** opens a field to type in, and lists what it finds: airports by ICAO code or name, and navaids and fixes by name. Without any text it lists the airports, nearest first. Choose with the mouse, or with the arrow keys and Enter. Escape goes back. The map moves there and keeps its zoom and rotation.

![Typing the name of an airport in a shared ground view](docs/go-to.png)

[Ground labels](#ground-labels) follow the map: the stands, arrivals and departures are those of the airport it is at, not of the one the view names.

`.miniview 2 center EGKB` does the same from EuroScope's command line. Without a name it goes back to where the view starts.

### Bookmarks

The **+** button bookmarks the place, zoom and rotation that the window shows, under a name you choose. Each bookmark becomes a button in the row, and a click brings back what was saved. In a window of another size the whole of it is shown. The button of the place you are at is underlined.

![A shared ground view with buttons for a few airports](docs/bookmarks.png)

Right click a button to rename it, change it to what is shown now, move it left or right, or delete it. When there are more than fit, turn the mouse wheel over the row, or use the **»** button for a list of them all.

A bookmark belongs to the view it was made in, so a ground view and a radar view each have their own. **Show in every view** in that menu makes it appear in all of them. All mini windows share the bookmarks.

**Bookmarks** in the right-click menu of the window lists them too, and **Show the buttons** there hides the row for more room.

They are kept in `ESMiniView-bookmarks.txt` next to the DLL, so whoever makes a pack can include some. If the plugin may not write there, or there is such a file in `%APPDATA%\EuroScope` already, it uses that one instead. It is a plain text file that can be edited, also while EuroScope is running.

## Ground labels

A ground view made for vSMR (display type *SMR radar display*) shows aircraft the way vSMR does: the outline of the aircraft in its real size, where it has been, and a coloured label.

![A ground view of Gatwick: departures with blue labels, arrivals with red ones that also show the stand](docs/ground-labels.png)

The settings are vSMR's own, so there is nothing to set up:

- `vSMR_Profiles.json`, from the folder of the vSMR plugin that the EuroScope profile loads, for the label contents, colours, filters, stand areas and runway areas.
- `aircraft-data.csv` beside it, for the size of each aircraft type.
- The view, for the vSMR profile, the font size and which of type, SID and wake category to show. The airport is the one the map is at, or the one the view names when there is none.

The vSMR profiles are at the end of the **Tags** menu, so another one can be chosen for a window, or ground labels for an ordinary view, or a tag family for a ground view. `.miniview tags vsmr` goes back to the vSMR profile the view asks for.

The assigned stand is the one UK Controller Plugin has given the aircraft. The colour for an occupied runway is used on the runways that are active in EuroScope.

Where aircraft are close together their labels are spread out around them, so the arrangement can differ from vSMR's.

These parts of vSMR are not there: runway alerts, acquiring and releasing targets by hand, its own small windows and lists, and separate colours for push, taxi and departure.

## TopSky maps

A view that TopSky draws on in EuroScope has TopSky's maps in a mini window too: airspace bases, extended centrelines, radar gates, reporting points and whatever else the pack has. It also has TopSky's aircraft symbols, in TopSky's colours. In profiles that leave EuroScope's own symbols blank, those are the only sign of where an aircraft is.

There is nothing to set up. The profile says which TopSky folder is in use, and the plugin reads these files in it:

- `TopSkyMaps.txt` and `TopSkyMapsLocal.txt` for the maps
- `TopSkySymbols.txt` for the symbols
- `TopSkySettings.txt` and `TopSkySettingsLocal.txt` for the colours and the font, including those that go with your callsign

Maps come and go by TopSky's own rules: the position you are logged in as, who else is online, the arrival and departure runways set in EuroScope, and the time. A view can leave out some parts, such as centrelines or fix names, and that is respected. Some maps show details only when you are zoomed in far enough, as they do in TopSky.

**TopSky maps** in the right-click menu lists all maps by folder, with a tick for each that shows. Click one to show or hide it in this window, whatever TopSky's rules say. The choice stays when the window shows another view. **Those TopSky shows by itself** forgets all choices.

What is ticked or unticked in TopSky's own Maps Window cannot be read. Nor can what TopSky knows about danger areas, NOTAMs and the airspace use plan, so maps that show by those rules have to be switched on by hand.

## More windows

**New window** in the right-click menu opens another one, ready to choose a view of the same profile. **Windows** in that menu lists them all, hidden ones too, and shows or hides the one you choose. **Remove this window** is for good. The last window can only be hidden.

Every window has a number, which is in its title bar when there is more than one. It keeps that number when others are removed, so it is safe to use in an alias.

| Command | Effect |
|---|---|
| `.miniview` | Hide all windows, or show them all when none is showing |
| `.miniview on` / `.miniview off` | Show or hide all |
| `.miniview new` | Open another window |
| `.miniview list` | List the windows in the `ESMiniView` chat tab |
| `.miniview reset` | Show all windows at their first size, staggered from the top left |
| `.miniview reload` | Read the profiles, views, sector and settings files again |
| `.miniview center EGKB` | Go to this bookmark, airport, navaid or fix in all windows. Without a name, to where each view starts |
| `.miniview rotate 90` | Turn all maps to 90 degrees clockwise from north up. Without a number, as each view asks |
| `.miniview tags NOVA 9000` | Use this tag family in all windows. Without a name, the one each view asks for |
| `.miniview tags vsmr` | Use vSMR's ground labels in all windows. `.miniview tags vSMR Easy/Observer` picks one of its profiles |
| `.miniview 2` | Show or hide window 2. `on`, `off`, `reset`, `reload`, `center`, `rotate` and `tags` work here too |
| `.miniview 2 name Tower` | Give window 2 a name for its title bar. Without a name, take it away |
| `.miniview 2 remove` | Remove window 2 |
| `.miniview update` | Look for a new version, and open its page in your browser if there is one |
| `.miniview update off` / `.miniview update on` | Whether to look when EuroScope starts |

The place, size, view, pan, zoom, rotation, tag family and chosen TopSky maps of every window are kept with the profile's plug-in settings. EuroScope asks to save those when it closes.

### How many

There is a limit of 50, only to stop a stuck key. With the UK pack the first window takes about 10 MB of memory and each further one about 2 MB.

What costs time is drawing the aircraft again when they move, which happens on the thread EuroScope itself runs on. The plugin measures it and keeps to about a tenth of that thread, by updating less often when there is more to draw. A few windows follow EuroScope within a fraction of a second. Twenty windows with 150 aircraft took 8 to 11 % of one processor core, which by that rule means an update about every 0.6 seconds. One window with ground labels for 150 aircraft on one airfield took 8 %.

## What is drawn

EuroScope has no way for a plugin to ask it for another radar picture, so the plugin reads the same files and draws the picture itself: sector lines, regions, labels, free text, airports, runways, fixes, navaids, airways, extended centrelines and rotation, in the colours and fonts of the profile's symbology.

Aircraft come from the running session, with the symbols, history dots, leader lines, altitude filter and tag family the view asks for, unless you choose another family. Where TopSky draws, its symbols go on top. Ground views use [ground labels](#ground-labels) instead.

If a view or profile names a sector file that is not there, the newest one of the same name is used and a line in the `ESMiniView` chat tab says so. This happens when a new AIRAC cycle has been installed but the profiles still name the old one.

### Differences from a real EuroScope view

- What other plugins draw is not there, such as TopSky's menus, lists, tags and active danger areas. [TopSky's maps](#topsky-maps) and aircraft symbols and vSMR's ground labels are the exceptions.
- Tag items supplied by other plugins cannot be read. The callsign and the UK intention code are replaced by EuroScope's callsign and destination. The others are left out.
- A click on a tag selects the aircraft, whichever item it is on. The items have no functions of their own, and there is no detailed tag.
- Arrival times in tags are left empty.
- The background of active sectors and the centrelines that follow the active arrival runway are not drawn.
- Changes made in EuroScope's symbology or tag dialogs appear after they are saved and `.miniview reload` is given.

## Install

Download `ESMiniView.dll` from the [latest release](https://github.com/compunutter/ESMiniView/releases/latest), or [build it](#build). Keep it in a folder where it can stay.

Other SET → Plug-ins → Load, and select `ESMiniView.dll`. The window is not part of a radar screen, so there are no display types to allow.

If EuroScope will not load it, right click the DLL, choose Properties and tick **Unblock** if it is there.

To update, close EuroScope and replace the DLL.

### New versions

When EuroScope starts, the plugin asks GitHub in the background which version is the latest, and says so in the `ESMiniView` chat tab if there is a newer one. It downloads and replaces nothing by itself, and sends nothing about you or your EuroScope. If GitHub cannot be reached, it says nothing.

`.miniview update off` stops that for all profiles. It puts a file `ESMiniView-no-update-check.txt` next to the DLL, so whoever makes a pack can turn it off for everyone who gets it. If the plugin may not write there, the file goes in `%APPDATA%\EuroScope` instead.

## Build

Requires Visual Studio 2022 or 2026 with the C++ desktop workload. The EuroScope plugin header and import library are already in [ESMiniView/sdk](ESMiniView/sdk).

Open [ESMiniView.sln](ESMiniView.sln), choose **Release** and **Win32**, and build. Do not build x64: EuroScope will not load it.

## Tests

`tests\build.ps1` builds four programs into `tests\bin`. None of them needs EuroScope.

| Program | Purpose |
|---|---|
| `unit_tests` | Checks the file readers, tags, ground labels, TopSky maps, projection, places, bookmarks, commands, window placement, background loading and version numbers |
| `load_pack <folder>` | Loads and draws every view of every profile below a folder, also with all TopSky maps at once, and goes to every airport in its ground views |
| `render_asr <prf> <asr> <width> <height> <out.bmp> [reference.bmp]` | Draws one view, and compares it with a picture of the same view in EuroScope |
| `many_windows <folder>` | Measures the memory and drawing time of up to 50 views at once, with 150 aircraft, and of ground labels |
