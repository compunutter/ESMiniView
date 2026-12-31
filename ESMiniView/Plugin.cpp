#include "Plugin.hpp"

#include "Layout.hpp"
#include "Paths.hpp"
#include "ProfileFinder.hpp"
#include "TextLines.hpp"
#include "TrafficSource.hpp"

#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>

using namespace ESMiniView;

namespace
{

// Keeps a stuck key from opening windows without end. EuroScope could take many more.
const std::size_t kMostWindows = 50;

struct Search
{
	HWND window;
};

BOOL CALLBACK VisitWindow(HWND window, LPARAM parameter)
{
	char title[64] = "";
	GetWindowTextA(window, title, sizeof(title));
	if (GetWindow(window, GW_OWNER) != NULL || !IsWindowVisible(window) || std::string(title).compare(0, 11, "EuroScope v") != 0)
		return TRUE;
	reinterpret_cast<Search*>(parameter)->window = window;
	return FALSE;
}

HWND FindMainWindow()
{
	Search search = { NULL };
	EnumThreadWindows(GetCurrentThreadId(), &VisitWindow, reinterpret_cast<LPARAM>(&search));
	return search.window;
}

// Settings are stored in lines of fields that EuroScope separates with colons.
std::string Stored(std::string text)
{
	std::replace(text.begin(), text.end(), ':', '|');
	return text;
}

std::string Restored(std::string text)
{
	std::replace(text.begin(), text.end(), '|', ':');
	return text;
}

std::string Variable(int number, const char* name)
{
	return "Window" + std::to_string(number) + name;
}

std::string MapsVariable(int number, std::size_t piece)
{
	return Variable(number, "Maps") + (piece == 0 ? std::string() : std::to_string(piece + 1));
}

} // namespace

CESMiniViewPlugin::CESMiniViewPlugin()
	: EuroScopePlugIn::CPlugIn(
		EuroScopePlugIn::COMPATIBILITY_CODE,
		"ESMiniView",
		kVersion,
		"George Complin",
		"Copyright (C) 2026 George Complin")
	, m_ActiveProfile(FindActiveProfile())
	, m_Bookmarks(PluginFiles("ESMiniView-bookmarks.txt"))
{
}

CESMiniViewPlugin::~CESMiniViewPlugin()
{
}

// EuroScope loads plugins before its window is up, so the mini windows wait for it.
void CESMiniViewPlugin::CreateWindows()
{
	m_Owner = FindMainWindow();
	if (m_Owner == NULL)
		return;
	for (const int number : LoadNumbers())
		m_Windows.push_back(std::make_unique<MiniWindow>(number, m_Owner, LoadSettings(number), *this));
	if (ChecksAtStart(NoUpdateFiles()))
		m_Update.Start();
}

std::vector<MiniWindow*> CESMiniViewPlugin::Windows()
{
	std::vector<MiniWindow*> windows;
	for (const auto& window : m_Windows)
		windows.push_back(window.get());
	return windows;
}

RECT CESMiniViewPlugin::PlaceFor(const RECT& wanted, const std::vector<RECT>& taken) const
{
	RECT client = { 0, 0, 0, 0 };
	GetClientRect(m_Owner, &client);
	return FreePlace(wanted, taken, client);
}

void CESMiniViewPlugin::NewWindow(const MiniWindow& beside)
{
	if (m_Windows.size() >= kMostWindows)
	{
		Tell("No more than " + std::to_string(kMostWindows) + " mini windows can be open");
		return;
	}

	// The lowest number that is free. The others keep theirs, because commands use them.
	int number = 1;
	auto position = m_Windows.begin();
	for (; position != m_Windows.end() && (*position)->Number() == number; ++position)
		++number;

	std::vector<RECT> taken;
	for (const auto& window : m_Windows)
		taken.push_back(window->Settings().place);
	const WindowSettings source = beside.Settings();
	WindowSettings settings;
	settings.profile = source.profile;
	settings.place = PlaceFor(source.place, taken);
	m_Windows.insert(position, std::make_unique<MiniWindow>(number, m_Owner, settings, *this));
	SettingsChanged();
	RedrawAll();
}

void CESMiniViewPlugin::RemoveWindow(MiniWindow& window)
{
	if (m_Windows.size() == 1)
	{
		Tell("The last mini window can be hidden but not removed");
		return;
	}
	const auto found = std::find_if(m_Windows.begin(), m_Windows.end(),
		[&](const std::unique_ptr<MiniWindow>& other) { return other.get() == &window; });
	if (found == m_Windows.end())
		return;
	m_Removed.push_back(std::move(*found));
	m_Windows.erase(found);
	window.Show(false);
	SettingsChanged();
	RedrawAll();
}

// The number in the title bar comes and goes with the second window.
void CESMiniViewPlugin::RedrawAll()
{
	for (const auto& window : m_Windows)
		window->Redraw();
}

void CESMiniViewPlugin::OnTimer(int Counter)
{
	(void)Counter;
	m_Removed.clear();
	if (m_Windows.empty())
		CreateWindows();
	TellUpdate();

	// Another EuroScope or a text editor may have changed them.
	if (m_Bookmarks.Refresh())
		BookmarksChanged();

	RefreshSession();

	// Position updates drive the picture. This catches what they do not announce, such as
	// aircraft that have gone and changes to a flight plan.
	RequestTraffic();
}
void CESMiniViewPlugin::OnRadarTargetPositionUpdate(EuroScopePlugIn::CRadarTarget RadarTarget)
{
	(void)RadarTarget;
	RequestTraffic();
}

void CESMiniViewPlugin::RequestTraffic()
{
	for (const auto& window : m_Windows)
	{
		if (window->WantsTraffic())
		{
			window->RequestTraffic();
			return;
		}
	}
}

void CESMiniViewPlugin::RefreshTraffic()
{
	TrafficNeeds needs;
	for (const auto& window : m_Windows)
	{
		if (!window->WantsTraffic())
			continue;
		const TrafficNeeds wanted = window->Needs();
		needs.history = std::max(needs.history, wanted.history);
		needs.ground = needs.ground || wanted.ground;
	}

	const auto start = std::chrono::steady_clock::now();
	const std::shared_ptr<const Traffic> traffic = std::make_shared<Traffic>(CollectTraffic(*this, needs));
	for (const auto& window : m_Windows)
		if (window->WantsTraffic())
			window->SetTraffic(traffic);
	m_RefreshTime = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void CESMiniViewPlugin::RefreshSession()
{
	if (std::none_of(m_Windows.begin(), m_Windows.end(), [](const std::unique_ptr<MiniWindow>& window) { return window->NeedsSession(); }))
		return;
	const Session session = CollectSession(*this);
	const std::time_t now = std::time(nullptr);
	for (const auto& window : m_Windows)
		window->SetSession(session, now);
}

// EuroScope draws, answers the mouse and talks to the network on the same thread. However
// many windows and aircraft there are, this leaves it nine tenths of the time.
UINT CESMiniViewPlugin::TrafficDelay()
{
	return static_cast<UINT>(std::min(2000.0, std::max(150.0, 9.0 * m_RefreshTime)));
}

// By flight plan where there is one: vSMR's source says that selecting by radar target does not
// work, whatever the SDK promises. Without a flight plan it is all there is to try.
void CESMiniViewPlugin::SelectAircraft(const std::string& callsign)
{
	const EuroScopePlugIn::CFlightPlan plan = FlightPlanSelect(callsign.c_str());
	const EuroScopePlugIn::CRadarTarget radar = RadarTargetSelect(callsign.c_str());
	if (plan.IsValid())
		SetASELAircraft(plan);
	else if (radar.IsValid())
		SetASELAircraft(radar);
}

// ---- commands --------------------------------------------------------------------------

bool CESMiniViewPlugin::OnCompileCommand(const char* sCommandLine)
{
	WindowCommand command;
	if (!ParseCommand(sCommandLine == NULL ? "" : sCommandLine, command))
		return false;

	if (m_Windows.empty())
		CreateWindows();
	if (m_Windows.empty())
		Tell("EuroScope's main window was not found");
	else if (command.action == WindowCommand::Action::Unknown)
		Tell("Usage: .miniview, or with on, off, reset, reload, center EGKB, rotate 90, tags AC, new, list, update. For one window .miniview 2, or with any of these but the last three, or name Tower, remove");
	else if (command.number == 0)
		Run(command);
	else
	{
		for (MiniWindow* window : Windows())
		{
			if (window->Number() == command.number)
			{
				Run(command, *window);
				return true;
			}
		}
		Tell("There is no mini window " + std::to_string(command.number));
	}
	return true;
}

// For all windows together.
void CESMiniViewPlugin::Run(const WindowCommand& command)
{
	const bool shown = std::any_of(m_Windows.begin(), m_Windows.end(),
		[](const std::unique_ptr<MiniWindow>& window) { return window->IsShown(); });
	std::vector<RECT> taken;

	switch (command.action)
	{
	case WindowCommand::Action::Toggle:
	case WindowCommand::Action::Show:
	case WindowCommand::Action::Hide:
		for (const auto& window : m_Windows)
			window->Show(command.action == WindowCommand::Action::Toggle ? !shown : command.action == WindowCommand::Action::Show);
		break;
	case WindowCommand::Action::Reset:
		for (const auto& window : m_Windows)
		{
			taken.push_back(PlaceFor(WindowSettings().place, taken));
			window->Reset(taken.back());
		}
		break;
	case WindowCommand::Action::Reload:
		for (const auto& window : m_Windows)
			window->Reload();
		break;
	case WindowCommand::Action::Rotate:
	case WindowCommand::Action::Tags:
		for (const auto& window : m_Windows)
			Run(command, *window);
		break;
	case WindowCommand::Action::Center:
	{
		const auto moved = std::count_if(m_Windows.begin(), m_Windows.end(),
			[&](const std::unique_ptr<MiniWindow>& window) { return window->GoTo(command.text); });
		if (moved == 0)
			Tell("No mini window has a bookmark, airport, navaid or fix called " + command.text);
		break;
	}
	case WindowCommand::Action::New:
		NewWindow(*m_Windows.back());
		break;
	case WindowCommand::Action::List:
		for (const auto& window : m_Windows)
			Tell(std::to_string(window->Number()) + "   " + window->Title() + (window->IsShown() ? "" : "   (hidden)"));
		break;
	case WindowCommand::Action::Update:
		RunUpdate(command.text);
		break;
	default:
		break;
	}
}

void CESMiniViewPlugin::Run(const WindowCommand& command, MiniWindow& window)
{
	std::vector<RECT> taken;

	switch (command.action)
	{
	case WindowCommand::Action::Toggle:
		window.Show(!window.IsShown());
		break;
	case WindowCommand::Action::Show:
	case WindowCommand::Action::Hide:
		window.Show(command.action == WindowCommand::Action::Show);
		break;
	case WindowCommand::Action::Reset:
		for (const auto& other : m_Windows)
			if (other.get() != &window)
				taken.push_back(other->Settings().place);
		window.Reset(PlaceFor(WindowSettings().place, taken));
		break;
	case WindowCommand::Action::Reload:
		window.Reload();
		break;
	case WindowCommand::Action::Rotate:
		if (command.text.empty())
			window.RotateAsView();
		else
			window.Rotate(ToDouble(command.text));
		break;
	case WindowCommand::Action::Tags:
		window.ChooseTags(command.text);
		break;
	case WindowCommand::Action::Center:
		if (!window.GoTo(command.text))
			Tell("Mini window " + std::to_string(window.Number()) + " has no bookmark, airport, navaid or fix called " + command.text);
		break;
	case WindowCommand::Action::Name:
		window.Rename(command.text);
		break;
	case WindowCommand::Action::Remove:
		RemoveWindow(window);
		break;
	default:
		break;
	}
}
std::string CESMiniViewPlugin::ActiveProfile()
{
	return m_ActiveProfile;
}

void CESMiniViewPlugin::Tell(const std::string& message)
{
	DisplayUserMessage("ESMiniView", "ESMiniView", message.c_str(), true, true, false, false, false);
}

// ---- updates ---------------------------------------------------------------------------

void CESMiniViewPlugin::RunUpdate(const std::string& text)
{
	if (text.empty())
	{
		m_Asked = true;
		m_Update.Start();
		return;
	}
	const bool on = text == "on";
	const std::vector<std::string> files = NoUpdateFiles();
	if (!SetChecksAtStart(files, on))
		Tell("This could not be saved in " + (files.empty() ? std::string("a file") : DirectoryOf(files.front())));
	else
		Tell(on ? "ESMiniView looks for a new version when EuroScope starts"
			: "ESMiniView no longer looks for a new version. To do it by hand: .miniview update");
}

void CESMiniViewPlugin::TellUpdate()
{
	std::string version;
	if (!m_Update.Finished(version))
		return;
	const bool asked = m_Asked;
	m_Asked = false;
	if (UpdateCheck::IsNewer(version, kVersion))
	{
		Tell("ESMiniView " + version + " is available. You have " + kVersion
			+ (asked ? ". Its page opens in your browser: " : ". Type .miniview update to open its page: ") + kReleases);
		if (asked)
			ShellExecuteA(m_Owner, "open", kReleases, NULL, NULL, SW_SHOWNORMAL);
	}
	else if (asked)
		Tell(version.empty() ? std::string("GitHub could not be reached to look for a new version")
			: std::string("ESMiniView ") + kVersion + " is the latest version");
}

// ---- settings --------------------------------------------------------------------------

void CESMiniViewPlugin::SettingsChanged()
{
	std::string numbers;
	for (const auto& window : m_Windows)
	{
		numbers += (numbers.empty() ? "" : ",") + std::to_string(window->Number());
		SaveSettings(window->Number(), window->Settings());
	}
	SaveValue("Windows", "Mini windows", numbers);
}

std::string CESMiniViewPlugin::LoadValue(const std::string& variable)
{
	const char* value = GetDataFromSettings(variable.c_str());
	return value == NULL ? std::string() : std::string(value);
}

void CESMiniViewPlugin::SaveValue(const std::string& variable, const std::string& description, const std::string& value)
{
	// Saving marks EuroScope's settings as changed, so only do it when they are.
	if (LoadValue(variable) != value)
		SaveDataToSettings(variable.c_str(), description.c_str(), value.c_str());
}

void CESMiniViewPlugin::SaveSettings(int number, const WindowSettings& settings)
{
	const std::string window = "Mini window " + std::to_string(number);
	char buffer[128];
	const RECT& place = settings.place;
	snprintf(buffer, sizeof(buffer), "%ld,%ld,%ld,%ld", place.left, place.top, place.right - place.left, place.bottom - place.top);
	SaveValue(Variable(number, "Place"), window + " position and size", buffer);
	snprintf(buffer, sizeof(buffer), "%d,%d,%d,%d,%d", settings.shown, settings.collapsed, settings.aircraft, settings.tags, settings.buttons);
	SaveValue(Variable(number, "Show"), window + " shown, collapsed, aircraft, tags, buttons", buffer);

	if (settings.position.fitted)
		snprintf(buffer, sizeof(buffer), "fit");
	else
		snprintf(buffer, sizeof(buffer), "%.6f,%.6f,%.5g", settings.position.center.lat, settings.position.center.lon, settings.position.scale);
	SaveValue(Variable(number, "Map"), window + " map centre and scale", buffer);

	// Empty when the view decides.
	snprintf(buffer, sizeof(buffer), "%.2f", settings.position.rotation);
	SaveValue(Variable(number, "Rotation"), window + " rotation", settings.position.turned ? buffer : "");
	SaveValue(Variable(number, "Tags"), window + " tags", Stored(settings.tagFamily));

	// There can be more of these than fit in a line, so they go on in "Maps2".
	const std::vector<std::string> pieces = TextOf(settings.maps);
	for (std::size_t i = 0; i < pieces.size() || !LoadValue(MapsVariable(number, i)).empty(); ++i)
		SaveValue(MapsVariable(number, i), window + " TopSky maps", i < pieces.size() ? Stored(pieces[i]) : std::string());

	SaveValue(Variable(number, "Name"), window + " name", Stored(settings.name));
	SaveValue(Variable(number, "Profile"), window + " profile", Stored(settings.profile));
	SaveValue(Variable(number, "View"), window + " view", Stored(settings.view));
}

// Which windows there are. Those of a removed window stay in the file, unused, until a new
// one takes the number. Before version 1.1 there was only window 1 and no list.
std::vector<int> CESMiniViewPlugin::LoadNumbers()
{
	std::vector<int> numbers;
	std::vector<std::string_view> fields;
	const std::string list = LoadValue("Windows");
	Split(list, ',', fields);
	for (const std::string_view field : fields)
	{
		const int number = ToInt(field);
		if (number > 0 && number < 1000)
			numbers.push_back(number);
	}
	std::sort(numbers.begin(), numbers.end());
	numbers.erase(std::unique(numbers.begin(), numbers.end()), numbers.end());
	if (numbers.size() > kMostWindows)
		numbers.resize(kMostWindows);
	if (numbers.empty())
		numbers.push_back(1);
	return numbers;
}

WindowSettings CESMiniViewPlugin::LoadSettings(int number)
{
	WindowSettings settings;
	int v[5];
	if (sscanf_s(LoadValue(Variable(number, "Place")).c_str(), "%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3]) == 4 && v[2] > 0 && v[3] > 0)
		settings.place = { v[0], v[1], v[0] + v[2], v[1] + v[3] };
	const int read = sscanf_s(LoadValue(Variable(number, "Show")).c_str(), "%d,%d,%d,%d,%d", &v[0], &v[1], &v[2], &v[3], &v[4]);
	if (read >= 4)
	{
		settings.shown = v[0] != 0;
		settings.collapsed = v[1] != 0;
		settings.aircraft = v[2] != 0;
		settings.tags = v[3] != 0;
	}
	if (read == 5)	// new in version 1.5
		settings.buttons = v[4] != 0;
	MapPosition position;
	if (sscanf_s(LoadValue(Variable(number, "Map")).c_str(), "%lf,%lf,%lf", &position.center.lat, &position.center.lon, &position.scale) == 3
		&& position.scale > 0.0)
	{
		position.fitted = false;
		settings.position = position;
	}
	const std::string rotation = LoadValue(Variable(number, "Rotation"));
	if (!rotation.empty())
	{
		settings.position.turned = true;
		settings.position.rotation = ToDouble(rotation);
	}
	settings.tagFamily = Restored(LoadValue(Variable(number, "Tags")));
	std::string piece;
	for (std::size_t i = 0; !(piece = LoadValue(MapsVariable(number, i))).empty(); ++i)
		AddChoices(Restored(piece), settings.maps);
	settings.name = Restored(LoadValue(Variable(number, "Name")));
	settings.profile = Restored(LoadValue(Variable(number, "Profile")));
	settings.view = Restored(LoadValue(Variable(number, "View")));
	return settings;
}
