// Checks of everything that does not need a window. Run without arguments; the files it needs
// are written to the temporary folder and removed again.

#include "../ESMiniView/Asr.hpp"
#include "../ESMiniView/Layout.hpp"
#include "../ESMiniView/Paths.hpp"
#include "../ESMiniView/Profile.hpp"
#include "../ESMiniView/ProfileFinder.hpp"
#include "../ESMiniView/Scene.hpp"
#include "../ESMiniView/SceneLoader.hpp"
#include "../ESMiniView/Tags.hpp"
#include "../ESMiniView/WindowCommands.hpp"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

using namespace ESMiniView;

namespace
{

int s_Checks = 0;
int s_Failures = 0;

void Check(bool ok, const char* what, int line)
{
	++s_Checks;
	if (ok)
		return;
	++s_Failures;
	printf("line %d failed: %s\n", line, what);
}

#define CHECK(condition) Check((condition), #condition, __LINE__)

bool Near(double left, double right, double tolerance = 1e-6)
{
	return std::fabs(left - right) <= tolerance;
}

struct Folder
{
	std::filesystem::path root;

	Folder() : root(std::filesystem::temp_directory_path() / ("esminiview_test_" + std::to_string(GetCurrentProcessId())))
	{
		std::filesystem::create_directories(root);
	}
	~Folder()
	{
		std::error_code ignored;
		std::filesystem::remove_all(root, ignored);
	}
	std::string Write(const std::string& name, const std::string& text) const
	{
		const std::filesystem::path path = root / name;
		std::filesystem::create_directories(path.parent_path());
		std::ofstream(path, std::ios::binary) << text;
		return std::filesystem::path(path).make_preferred().string();
	}
	std::string At(const std::string& name) const { return (root / name).string(); }
};

const char kSector[] =
	"#define COLOR_Coast 255\r\n[INFO]\r\nTest\r\nTEST_CTR\r\nEGKK\r\nN051.00.00.000\r\nW001.00.00.000\r\n60\r\n36\r\n0\r\n1\r\n"
	"[AIRPORT]\r\nEGKK 124.225 N051.08.53.000 W000.11.25.000 D\r\n"
	"[FIXES]\r\nABBEW N050.30.11.880 W003.28.33.640\r\n"
	"[GEO]\r\nCoast                      N051.00.00.000 W001.00.00.000 N051.30.00.000 W000.30.00.000 COLOR_Coast\r\n";

void TestPaths(const Folder& folder)
{
	const std::string sector = folder.Write("Pack/Data/Sector/UK_2026_09.sct", "x");
	const std::string newer = folder.Write("Pack/Data/Sector/UK_2026_12.sct", "x");
	folder.Write("Pack/Data/Sector/Other_2027_01.sct", "x");
	folder.Write("Pack/Gatwick/Gatwick.prf", "x");

	CHECK(ResolveReference(folder.At("Pack\\Gatwick"), "\\..\\Data\\Sector\\UK_2026_09.sct") == sector);
	CHECK(ResolveReference(folder.At("Pack\\Gatwick"), "Pack\\Data\\Sector\\UK_2026_09.sct") == sector);
	CHECK(ResolveReference(folder.At("Pack\\Gatwick"), sector) == sector);
	CHECK(ResolveReference(folder.At("Pack\\Gatwick"), "").empty());
	CHECK(NewestSectorLike(folder.At("Pack\\Data\\Sector\\UK_2026_10.sct")) == newer);
	CHECK(NewestSectorLike(folder.At("Pack\\Data\\Sector\\Nothing_01.sct")).empty());
	CHECK(StemOf("C:\\a.b\\Gatwick Radar_1.asr") == "Gatwick Radar_1");
	CHECK(SamePath("C:\\Dev\\..\\dev\\x.PRF", "c:\\DEV\\X.prf"));
}

// The command line of this program names no profile, so the recorded one counts.
void TestProfileFinder(const Folder& folder)
{
	const std::string path = folder.Write("F/Test.prf", "x");
	SetEnvironmentVariableA("ESMINIVIEW_PROFILE", path.c_str());
	CHECK(FindActiveProfile() == path);
	SetEnvironmentVariableA("ESMINIVIEW_PROFILE", folder.At("F\\Gone.prf").c_str());
	CHECK(FindActiveProfile().empty());
}

void TestProfile(const Folder& folder)
{
	folder.Write("P/ASR/One.asr", "x");
	folder.Write("P/ASR/Two.asr", "x");
	const std::string path = folder.Write("P/Test/Test.prf",
		"Settings\tsector\t\\..\\Sector\\UK.sct\r\n"
		"RecentFiles\tRecent1\t\\..\\ASR\\Two.asr\r\n"
		"RecentFiles\tRecent2\t\\..\\ASR\\Gone.asr\r\n"
		"ASRFastKeys\t2\t\\..\\ASR\\Two.asr\r\n"
		"ASRFastKeys\t1\t\\..\\ASR\\One.asr\r\n"
		"broken line\r\n");
	Profile profile;
	CHECK(LoadProfile(path, profile));
	CHECK(profile.sector == folder.At("P\\Sector\\UK.sct"));
	CHECK(profile.views.size() == 3);
	if (profile.views.size() == 3)
	{
		CHECK(profile.views[0].name == "One" && profile.views[0].exists);
		CHECK(profile.views[1].name == "Two" && profile.views[1].exists);
		CHECK(profile.views[2].name == "Gone" && !profile.views[2].exists);
	}
	CHECK(!LoadProfile(folder.At("P\\Test\\None.prf"), profile));

	folder.Write("P/Test/another.prf", "");
	folder.Write("P/Test/Test SMR.prf", "");
	folder.Write("P/Test/notes.txt", "");
	const std::vector<std::string> found = ProfilesIn(folder.At("P\\Test"));
	CHECK(found.size() == 3 && StemOf(found[0]) == "another" && StemOf(found[1]) == "Test" && StemOf(found[2]) == "Test SMR");
	CHECK(ProfilesIn(folder.At("P\\Nowhere")).empty());
}

void TestScene(const Folder& folder)
{
	folder.Write("S/Sector/T_2026_12.sct", kSector);
	const std::string profile = folder.Write("S/Test/Test.prf", "Settings\tsector\t\\..\\Sector\\T_2026_10.sct\r\n");
	const std::string view = folder.Write("S/ASR/View.asr",
		"DisplayTypeName:Standard ES radar screen\r\nAirports:EGKK:symbol\r\nAirports:EGKK:name\r\n"
		"Fixes:ABBEW:name\r\nFixes:NOWHERE:name\r\nGeo:Coast:\r\n"
		"BELOW:200\r\nLEADER:3\r\nSHOWLEADER:1\r\nHISTORY_DOTS:5\r\nTAGFAMILY:NODE\r\n"
		"WINDOWAREA:50.000000:-2.000000:52.000000:0.000000\r\n");
	std::string failure;
	const std::shared_ptr<const Scene> scene = BuildScene(profile, view, failure);
	CHECK(scene != nullptr);
	if (scene == nullptr)
		return;
	CHECK(failure.empty());
	CHECK(scene->note == "T_2026_10.sct is missing, using T_2026_12.sct. Symbology settings not found, using plain colours");
	CHECK(scene->asr.below == 200 && scene->asr.leader == 3 && scene->asr.showLeader && scene->asr.historyDots == 5);
	CHECK(scene->asr.tagFamily == "NODE");
	CHECK(scene->symbols.size() == 1);
	CHECK(scene->texts.size() == 2);
	CHECK(scene->lines.size() == 1 && scene->lines[0].lines.size() == 1);
	CHECK(scene->missing == 1);
	CHECK(Near(scene->southWest.x, -72.0) && Near(scene->northEast.y, 3120.0));

	CHECK(BuildScene(profile, folder.At("S\\ASR\\None.asr"), failure) == nullptr && failure == "Could not read None.asr");
	const std::string lost = folder.Write("S/Test/Lost.prf", "Settings\tsector\t\\..\\Sector\\Q.sct\r\n");
	CHECK(BuildScene(lost, view, failure) == nullptr && failure == "Sector file not found: Q.sct");
}

void TestProjection()
{
	Projection projection;
	projection.width = 401;
	projection.height = 201;
	projection.Fit({ -10.0, 0.0 }, { 10.0, 10.0 });
	CHECK(Near(projection.scale, 20.0));
	Pixel pixel = projection.ToPixel({ -10.0, 10.0 });
	CHECK(pixel.x == 0 && pixel.y == 0);
	for (const double rotation : { 0.0, 90.0, 233.0 })
	{
		projection.SetRotation(rotation);
		const WorldPoint world = projection.ToWorld(37.0, 151.0);
		const WorldPoint screen = projection.ToScreen(world);
		CHECK(Near(screen.x, 37.0) && Near(screen.y, 151.0));
	}
	CHECK(WholeTurn(-90.0) == 270.0);
	CHECK(WholeTurn(720.0) == 0.0);
	CHECK(StepRotation(0.0, 5.0, 1) == 5.0);
	CHECK(StepRotation(0.0, 5.0, -1) == 355.0);
	CHECK(StepRotation(355.0, 5.0, 2) == 5.0);
	CHECK(StepRotation(36.8, 5.0, 1) == 40.0);
	CHECK(StepRotation(36.8, 5.0, -1) == 35.0);

	// A positive rotation turns the map clockwise: north ends up on the right.
	projection.SetRotation(90.0);
	pixel = projection.ToPixel({ 0.0, 9.0 });
	CHECK(pixel.x > 200 && pixel.y == 100);
}

std::string Flat(const Tag& tag)
{
	std::string text;
	for (const TagLine& line : tag.lines)
	{
		for (const TagRun& run : line)
			text += run.text;
		text += "/";
	}
	return text;
}

void TestTags(const Folder& folder)
{
	const std::string path = folder.Write("Tags.txt",
		"TAGS\n"
		"TAGFAMILY:Other\nTAGTYPE:0:0:0\nTAGITEM:2::1:0:0:0::0:1:::1\n"
		"TAGFAMILY:NODE\n"
		"TAGTYPE:0:2:1\n"
		"TAGITEM:72::0:0:0:0:TopSky plugin:0:0:::1\n"
		"TAGITEM:15::0:0:0:0::0:1:::1\n"
		"TAGITEM:0::0:0:0:0::0:1:::1\n"
		"TAGITEM:1::1:0:8:1:CCDS-R Plugin:0:1:::0\n"
		"TAGITEM:33::0:0:0:0::0:1:::1\n"
		"TAGITEM:4::0:1:0:0::0:1:::0\n"
		"TAGITEM:101::0:1:0:0:UK Controller Plugin:0:1:::1\n"
		"TAGITEM:20::0:1:0:0::0:1:::7\n"
		"TAGITEM:42::0:1:0:0::0:1:::1\n"
		"TAGITEM:1:hidden:0:1:0:0::0:0:::1\n"
		"TAGTYPE:10:0:0\n"
		"TAGITEM:9::1:0:0:0::0:1:::1\nTAGITEM:0::0:0:0:0::0:1:::1\nTAGITEM:4::0:0:0:0::0:1:::7\nTAGITEM:17::0:1:0:0::0:1:::1\n"
		"TAGFAMILY:Borrowed\nTAGTYPE:1:0:0\nTAGITEM:9::1:0:0:0::0:1:::1\nTAGITEM:0::0:0:0:0::0:1:::1\n"
		"TAGITEM:72::0:0:0:0:TopSky plugin:0:1:::1\nTAGITEM:73::0:0:0:0:TopSky plugin:0:1:::1\nTAGITEM:5::0:0:0:0:CCDS-R Plugin:0:1:::1\n");
	TagSettings settings;
	CHECK(settings.Load(path));
	CHECK((settings.Names() == std::vector<std::string>{ "Other", "NODE", "Borrowed" }));
	CHECK(settings.Find("NODE") != nullptr);
	CHECK(settings.Find("node") == nullptr);
	CHECK(settings.Find("Other")->Needs().empty());
	CHECK(settings.Find("NODE")->Needs().empty());
	CHECK(settings.Find("Borrowed")->Needs() == "TopSky plugin");
	const TagFamily& family = *settings.Find("NODE");

	Target target;
	target.callsign = "BAW27M";
	target.squawk = "5405";
	target.modeC = true;
	target.altitude = 850;
	target.destination = "LIRF";
	target.finalAltitude = 37000;
	target.verticalSpeed = 1800;
	target.correlated = true;
	target.ram = true;

	Tag tag = family.Build(target, 6000);
	CHECK(Flat(tag) == "--/BAW27M/A09 LIRF 370 RAM/");
	CHECK(tag.anchor == 1);
	CHECK(tag.lines[2][0].style == nullptr);
	CHECK(std::string(tag.lines[2][2].style) == "Datablock:user 5");
	CHECK(std::string(tag.lines[2][3].style) == "Datablock:information");

	target.clearedAltitude = 6000;
	target.owner = "KK";
	target.altitude = target.flightLevel = 14100;
	CHECK(Flat(family.Build(target, 6000)) == "KK/BAW27M/141 LIRF A60 RAM/");

	// Nothing from the flight plan may show for an aircraft without one.
	target.correlated = false;
	tag = family.Build(target, 6000);
	CHECK(Flat(tag) == "BAW27M/141/");
	CHECK(tag.lines[1][0].style == nullptr);

	// The settings have no such family, or no such type of tag.
	CHECK(settings.Find("Missing") == nullptr);
	CHECK(Flat(TagFamily().Build(target, 6000)) == "5405/141^/");
	CHECK(Flat(settings.Find("Other")->Build(target, 6000)) == "5405/141^/");
	CHECK(!settings.Load(path + ".missing"));
	CHECK(settings.Names().empty());
}

// The parsed command in short, or "-" for a line that is not ours.
std::string Parsed(const std::string& line)
{
	static const char* const names[] = { "unknown", "toggle", "show", "hide", "reset", "reload", "new", "list", "name", "remove", "rotate", "tags" };
	WindowCommand command;
	if (!ParseCommand(line, command))
		return "-";
	return std::to_string(command.number) + " " + names[static_cast<int>(command.action)] + (command.text.empty() ? "" : " " + command.text);
}

void TestCommands()
{
	CHECK(Parsed(".miniview") == "0 toggle");
	CHECK(Parsed("  .MINIVIEW  On ") == "0 show");
	CHECK(Parsed(".miniview off") == "0 hide");
	CHECK(Parsed(".miniview new") == "0 new");
	CHECK(Parsed(".miniview list") == "0 list");
	CHECK(Parsed(".miniview 2") == "2 toggle");
	CHECK(Parsed(".miniview 12 reset") == "12 reset");
	CHECK(Parsed(".miniview 3 reload") == "3 reload");
	CHECK(Parsed(".miniview 2 remove") == "2 remove");
	CHECK(Parsed(".miniview 2 Name  Heathrow Final 27R") == "2 name Heathrow Final 27R");
	CHECK(Parsed(".miniview 2 name") == "2 name");

	CHECK(Parsed(".miniview 2 rotate 37.5") == "2 rotate 37.5");
	CHECK(Parsed(".miniview rotate -90") == "0 rotate -90");
	CHECK(Parsed(".miniview 2 rotate") == "2 rotate");
	CHECK(Parsed(".miniview 2 rotate left") == "2 unknown");
	CHECK(Parsed(".miniview 2 rotate 90 45") == "2 unknown");
	CHECK(Parsed(".miniview 2 rotate inf") == "2 unknown");
	CHECK(Parsed(".miniview 3 tags NOVA 9000") == "3 tags NOVA 9000");
	CHECK(Parsed(".miniview tags") == "0 tags");

	// These need a number, or cannot have one.
	CHECK(Parsed(".miniview remove") == "0 unknown");
	CHECK(Parsed(".miniview name Tower") == "0 unknown");
	CHECK(Parsed(".miniview 2 new") == "2 unknown");
	CHECK(Parsed(".miniview 0") == "0 unknown");
	CHECK(Parsed(".miniview 0 off") == "0 unknown");
	CHECK(Parsed(".miniview -1") == "0 unknown");
	CHECK(Parsed(".miniview 99999") == "0 unknown");
	CHECK(Parsed(".miniview off now") == "0 unknown");

	CHECK(Parsed(".miniviews") == "-");
	CHECK(Parsed(".cmprose on") == "-");
	CHECK(Parsed("") == "-");
}

void TestLayout()
{
	const RECT client = { 0, 0, 1000, 700 };
	const RECT wanted = { 60, 100, 540, 480 };
	std::vector<RECT> taken;
	CHECK(EqualRect(&wanted, &static_cast<const RECT&>(FreePlace(wanted, taken, client))));

	// Many windows stay inside, keep their size, and no two share a place.
	bool inside = true;
	for (int i = 0; i < 50; ++i)
	{
		const RECT place = FreePlace(wanted, taken, client);
		inside = inside && place.left >= 0 && place.top >= 0 && place.right <= client.right && place.bottom <= client.bottom
			&& place.right - place.left == 480 && place.bottom - place.top == 380;
		for (const RECT& other : taken)
			inside = inside && (other.left != place.left || other.top != place.top);
		taken.push_back(place);
	}
	CHECK(inside);

	// Larger than EuroScope's window, or saved outside it.
	const RECT large = { 10, 10, 2000, 2000 };
	RECT place = FreePlace(large, taken, client);
	CHECK(place.left == 0 && place.top == 0 && place.right == 1990);
	const RECT outside = { 5000, -300, 5480, 80 };
	place = FreePlace(outside, std::vector<RECT>(), client);
	CHECK(place.left == 520 && place.top == 0);
}

void TestLoader(const Folder& folder)
{
	const std::string profile = folder.At("S\\Test\\Test.prf");
	const std::string view = folder.At("S\\ASR\\View.asr");
	std::shared_ptr<const Scene> scene;
	std::string failure;

	SceneLoader loader;
	CHECK(!loader.Take(scene, failure));
	for (int i = 0; i < 50; ++i)
		loader.Request(profile, i == 49 ? view : "none.asr", NULL, WM_APP);
	bool taken = false;
	for (int i = 0; i < 500 && !(taken = loader.Take(scene, failure)); ++i)
		Sleep(10);
	CHECK(taken && scene != nullptr && scene->name == "View");
	CHECK(!loader.Take(scene, failure));

	loader.Request(profile, view, NULL, WM_APP);
	loader.Cancel();
	Sleep(100);
	CHECK(!loader.Take(scene, failure));

	// Must not hang or crash when destroyed with work under way.
	for (int i = 0; i < 50; ++i)
	{
		SceneLoader brief;
		brief.Request(profile, view, NULL, WM_APP);
	}
	CHECK(true);
}

} // namespace

int main()
{
	const Folder folder;
	TestPaths(folder);
	TestProfileFinder(folder);
	TestProfile(folder);
	TestScene(folder);
	TestProjection();
	TestTags(folder);
	TestCommands();
	TestLayout();
	TestLoader(folder);
	printf("%d checks, %d failed\n", s_Checks, s_Failures);
	return s_Failures == 0 ? 0 : 1;
}
