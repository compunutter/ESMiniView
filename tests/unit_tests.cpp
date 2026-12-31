// Checks of everything that does not need a window. Run without arguments; the files it needs
// are written to the temporary folder and removed again.

#include "../ESMiniView/Asr.hpp"
#include "../ESMiniView/Bookmarks.hpp"
#include "../ESMiniView/GroundLabels.hpp"
#include "../ESMiniView/GroundRenderer.hpp"
#include "../ESMiniView/Json.hpp"
#include "../ESMiniView/Layout.hpp"
#include "../ESMiniView/MapView.hpp"
#include "../ESMiniView/Paths.hpp"
#include "../ESMiniView/Places.hpp"
#include "../ESMiniView/Profile.hpp"
#include "../ESMiniView/ProfileFinder.hpp"
#include "../ESMiniView/Scene.hpp"
#include "../ESMiniView/SceneLoader.hpp"
#include "../ESMiniView/Tags.hpp"
#include "../ESMiniView/TopSky.hpp"
#include "../ESMiniView/Updates.hpp"
#include "../ESMiniView/WindowCommands.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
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

void TestJson()
{
	Json value;
	CHECK(Json::Parse("\xEF\xBB\xBF [ {\"a\" : -1.5e1, \"b\":[true,false,null], \"c\":{\"d\":\"x\\\"\\\\\\n\\u00e9\\ud83d\\ude00\"}} , [] , {} ]\r\n", value));
	CHECK(value.Items().size() == 3);
	const Json& first = value.Items()[0];
	CHECK(first["a"].Whole(0) == -15);
	CHECK(first["b"].Items().size() == 3 && first["b"].Items()[0].Boolean(false) && !first["b"].Items()[1].Boolean(true));
	CHECK(first["b"].Items()[2].Boolean(true) && first["b"].Items()[2].Whole(7) == 7);
	CHECK(first["c"]["d"].Text() == "x\"\\\n\xC3\xA9\xF0\x9F\x98\x80");
	CHECK(first["none"]["at"]["all"].Text("missing") == "missing");
	for (const char* broken : { "", " ", "{", "[1,]", "[1 2]", "{\"a\"}", "{\"a\":}", "\"open", "\"end\\", "\"\\x\"", "\"\\u12\"", "\"\\ud800x\"", "tru", "[1] 2", "1e999", "{a:1}" })
		CHECK(!Json::Parse(broken, value));
	CHECK(!Json::Parse(std::string(100000, '['), value));
}

const char kGroundSettings[] =
	"[{\"name\":\"Easy\",\"filters\":{\"hide_above_alt\":4000,\"hide_above_spd\":250,\"radar_range_nm\":15,\"pro_mode\":{\"enable\":false}},"
	"\"labels\":{\"leader_line_length\":25,\"squawk_error_color\":{\"r\":255,\"g\":255,\"b\":0},"
	"\"departure\":{\"definition\":[[\"callsign\"],[\"actype\",\"ssid\",\"wake\"],[\"sqerror\"]],\"background_color\":{\"r\":40,\"g\":50,\"b\":200,\"a\":255}},"
	"\"arrival\":{\"definition\":[[\"callsign\"],[\"uk_stand\",\"gate\",\"sate\"]],\"background_color\":{\"r\":170,\"g\":50,\"b\":50,\"a\":255},"
	"\"background_color_on_runway\":{\"r\":220,\"g\":1,\"b\":2,\"a\":255}},"
	"\"airborne\":{\"definition\":[[\"callsign\"],[\"flightlevel\",\"gs\",\"tendency\"]],\"background_color\":{\"r\":0,\"g\":0,\"b\":0,\"a\":0}}}},"
	"{\"name\":\"Strict\",\"filters\":{\"pro_mode\":{\"enable\":true,\"accept_pilot_squawk\":true,\"do_not_autocorrelate_squawks\":[\"2000\"]}},"
	"\"labels\":{\"use_aspeed_for_gate\":true,\"departure\":{\"definition\":[[\"callsign\",\"gate\"],[\"seprwy\",\"arvrwy\",\"groundstatus\"],[\"origin\",\"dest\"]]},"
	"\"uncorrelated\":{\"definition\":[[\"ssr\",\"systemid\"],[\"actype\",\"sctype\",\"dest\",\"asid\",\"nonsense\"]]}},"
	"\"maps\":{\"EGKK\":{\"runways\":[{\"runway_name\":\"08R/26L\",\"path\":[[\"N051.00.00.000\",\"W001.00.00.000\"],[\"N051.00.00.000\",\"W000.00.00.000\"],[\"N051.06.00.000\",\"W000.00.00.000\"],[\"N051.06.00.000\",\"W001.00.00.000\"]]}],"
	"\"georeference_correlation_areas\":[[[\"N051.09.00.000\",\"W000.12.00.000\"],[\"N051.09.00.000\",\"W000.11.00.000\"],[\"N051.09.30.000\",\"W000.11.00.000\"]]]}}},"
	"{\"name\":\"Easy\"},{\"name\":\"Empty\"}]";

// "CALLSIGN|A320 MIM1M M/", with an exclamation mark in front of errors.
std::string Flat(const GroundLabel& label)
{
	std::string text = !label.shown ? "hidden" : !label.labelled ? "plain" : "";
	for (const auto& line : label.lines)
	{
		for (const GroundWord& word : line)
			text += (word.error ? "!" : "") + word.text + (&word == &line.back() ? "" : " ");
		text += "/";
	}
	return text;
}

void TestGroundLabels(const Folder& folder)
{
	const std::string path = folder.Write("G/Plugin/vSMR_Profiles.json", kGroundSettings);
	folder.Write("G/Plugin/aircraft-data.csv", "\xEF\xBB\xBF" "A10,57.5,53.3,18.3\r\nA388,261.7,238.6,47.1\r\nbroken\r\nZERO,0,0,0\r\n");
	GroundSettings settings;
	CHECK(settings.Load(path));
	CHECK((settings.Names() == std::vector<std::string>{ "Easy", "Strict", "Empty" }));
	CHECK(settings.Find("easy") == nullptr);
	const GroundProfile& easy = *settings.Find("Easy");
	const GroundProfile& strict = *settings.Find("Strict");
	CHECK(easy.leader == 25 && easy.sizes[0] == 11 && easy.font == "Arial" && !easy.identified && easy.apart);
	CHECK(easy.styles[0].backgroundOnRunway.blue == 200 && easy.styles[1].backgroundOnRunway.red == 220 && easy.styles[0].text.alpha == 255);

	Target target;
	target.type = "A10";
	CHECK(settings.SizeOf(target).span == 57.5);
	target.type = "ZERO";
	target.wake = 'L';
	CHECK(settings.SizeOf(target).span > 20.0 && settings.SizeOf(target).span < 60.0);

	SectorData sector;
	sector.airports["EGKK"].position = { 51.148, -0.19 };
	sector.runways["EGKK London Gatwick 08R-26L"] = { { "08R", "26L" }, { { 51.145, -0.21 }, { 51.151, -0.17 } } };
	GroundOptions options;
	options.airport = "EGKK";
	const GroundLabels rules(easy, options, sector, { "EGKK 26L" }, 6000);

	target = Target();
	target.callsign = "EZY1";
	target.position = { 51.155, -0.19 };
	target.altitude = 290;
	target.planned = true;
	target.origin = "EGKK";
	target.destination = "LEMG";
	target.type = "A320";
	target.sid = "MIMFO1M";
	target.wake = 'M';
	target.squawk = target.assignedSquawk = "4601";
	CHECK(Flat(rules.Describe(target)) == "EZY1/A320 MIM1M M/");
	CHECK(rules.Describe(target).background.blue == 200);
	target.sid = "CPT3F";
	target.communication = 'T';
	target.squawk = "2000";
	CHECK(Flat(rules.Describe(target)) == "EZY1/t/A320 CPT3F M/!A4601/");
	options.sid = options.wake = options.type = false;
	target.squawk = "4601";
	CHECK(Flat(rules.Describe(target)) == "EZY1/t/");
	options = GroundOptions();
	options.airport = "EGKK";
	target.communication = ' ';

	target.origin = "LEMG";
	target.destination = "EGKK";
	CHECK(Flat(rules.Describe(target)) == "EZY1/NoGate NoGate NoGate/");
	target.stand = "14";
	target.scratch = "G2200";
	target.groundSpeed = 26;
	CHECK(Flat(rules.Describe(target)) == "EZY1/14 G220 26/");
	CHECK(rules.Describe(target).background.red == 170);
	target.position = { 51.148, -0.19 };	// on the runway in use
	CHECK(rules.Describe(target).background.red == 220);
	CHECK(GroundLabels(easy, options, sector, { "EGLL 26L", "EGKK 26R" }, 6000).Describe(target).background.red == 170);
	target.position = { 51.149, -0.19 };	// beside it
	CHECK(rules.Describe(target).background.red == 170);

	target.groundSpeed = 50;
	CHECK(!rules.Describe(target).airborne);
	target.groundSpeed = 51;
	target.altitude = 1290;
	CHECK(rules.Describe(target).airborne && Flat(rules.Describe(target)) == "EZY1/A12 51 -/");
	CHECK(rules.Describe(target).background.alpha == 0);
	target.altitude = 3990;
	target.flightLevel = 4120;
	target.verticalSpeed = -900;
	CHECK(Flat(GroundLabels(easy, options, sector, {}, 3000).Describe(target)) == "EZY1/041 51 |/");
	target.altitude = 4001;
	CHECK(!rules.Describe(target).shown);
	target.altitude = 1000;
	target.groundSpeed = 251;
	CHECK(!rules.Describe(target).shown);
	target.groundSpeed = 100;
	target.position.lat = 51.148 + 15.1 / 60.0;
	CHECK(!rules.Describe(target).shown);
	target.position.lat = 51.148 + 14.9 / 60.0;
	CHECK(rules.Describe(target).shown);

	// Without an airport in the view it goes by which end of the flight is nearer.
	const GroundOptions nowhere;
	const GroundLabels anywhere(easy, nowhere, sector, {}, 6000);
	sector.airports["EGLL"].position = { 51.477, -0.461 };
	target = Target();
	target.planned = true;
	target.position = { 51.155, -0.19 };
	const auto red = [&](const char* from, const char* to)
	{
		target.origin = from;
		target.destination = to;
		return anywhere.Describe(target).background.red == 170;
	};
	CHECK(red("LEMG", "EGKK") && !red("EGKK", "LEMG"));
	CHECK(red("EGLL", "EGKK") && !red("EGKK", "EGLL"));
	CHECK(!red("EGKK", "EGKK") && !red("LEMG", "EDDF") && !red("", ""));

	// Only aircraft with the squawk they were given, or one of their own, get their own label.
	const GroundLabels exact(strict, options, sector, {}, 6000);
	target = Target();
	target.callsign = "BAW2";
	target.systemId = "1D580F5D1B5F";
	target.position = { 51.155, -0.19 };
	target.squawk = "2000";
	target.groundSpeed = 3;
	CHECK(Flat(exact.Describe(target)) == "2000 T:1D580F/NoFPL NoFPL ???? SID/");
	target.planned = true;
	target.type = "B738";
	target.destination = "EGLL";
	target.assignedSquawk = "4602";
	CHECK(Flat(exact.Describe(target)) == "2000 T:1D580F/NoFPL !A4602 ???? SID/");
	target.groundSpeed = 2;
	CHECK(Flat(exact.Describe(target)) == "plain");
	target.squawk = "4602";
	CHECK(Flat(exact.Describe(target)) == "BAW2 NoGate/RWY RWY STS/???? EGLL/");
	target.assignedSpeed = 145;
	target.departureRunway = "26L";
	target.groundState = "TAXI";
	target.squawk = "1234";
	CHECK(Flat(exact.Describe(target)) == "BAW2 145/26L RWY TAXI/???? EGLL/");
	target.position = { 51.151, -0.184 };	// parked in the area for that
	CHECK(exact.OnStand(target.position) && Flat(exact.Describe(target)) == "plain");
	CHECK(!rules.OnStand(target.position));
	CHECK(Flat(GroundLabels(*settings.Find("Empty"), options, sector, {}, 6000).Describe(target)) == "plain");

	CHECK(!settings.Load(folder.Write("G/Plugin/bad.json", "[{\"name\":\"x\"}")));
	CHECK(settings.Names().empty());
	CHECK(!settings.Load(folder.At("G\\Plugin\\none.json")));
}

void TestPlaceLabel()
{
	// Straight above, its middle at the end of the leader line.
	std::vector<RECT> taken;
	LabelPlace place = PlaceLabel(100.0, 100.0, 60.0, 26.0, 50.0, taken);
	CHECK(place.left == 70.0 && place.top == 37.0 && place.lineX == 100.0 && place.lineY == 63.0);

	// A tall one stays clear of the aircraft all the same.
	place = PlaceLabel(100.0, 100.0, 60.0, 78.0, 25.0, taken);
	CHECK(place.top + 78.0 <= 95.0);

	// Several in one spot get out of each other's way, and off the aircraft.
	bool apart = true, clear = true;
	for (int i = 0; i < 9; ++i)
	{
		place = PlaceLabel(100.0, 100.0, 60.0, 26.0, 50.0, taken);
		const RECT box = { static_cast<LONG>(place.left), static_cast<LONG>(place.top), static_cast<LONG>(place.left + 60.0), static_cast<LONG>(place.top + 26.0) };
		RECT common;
		for (const RECT& other : taken)
			apart = apart && !IntersectRect(&common, &box, &other);
		clear = clear && !PtInRect(&box, { 100, 100 });
		taken.push_back(box);
	}
	CHECK(apart);
	CHECK(clear);

	// Where there is no room at all it still lands somewhere sensible.
	taken.assign(1, { -5000, -5000, 5000, 5000 });
	place = PlaceLabel(100.0, 100.0, 60.0, 26.0, 50.0, taken);
	CHECK(place.left == 70.0 && place.top == 37.0);
}

// A map drawn into a corner of a picture, the way a window does it.
struct Picture
{
	static const int kWidth = 420, kHeight = 320, kLeft = 50, kTop = 40;
	HDC dc = CreateCompatibleDC(NULL);
	HGDIOBJ old = NULL;
	HBITMAP bitmap = NULL;
	unsigned int* bits = nullptr;

	Picture()
	{
		BITMAPINFO info = {};
		info.bmiHeader = { sizeof(info.bmiHeader), kWidth, -kHeight, 1, 32 };
		bitmap = CreateDIBSection(dc, &info, DIB_RGB_COLORS, reinterpret_cast<void**>(&bits), NULL, 0);
		old = SelectObject(dc, bitmap);
	}
	~Picture()
	{
		SelectObject(dc, old);
		DeleteObject(bitmap);
		DeleteDC(dc);
	}
	void Draw(MapView& view)
	{
		std::fill(bits, bits + kWidth * kHeight, 0x00123456u);
		view.Draw(dc, kLeft, kTop);
		GdiFlush();
	}
	unsigned int At(int x, int y) const { return bits[(y + kTop) * kWidth + x + kLeft] & 0xFFFFFF; }

	// The box around all pixels of a colour, from the corner of the map. Empty without any.
	RECT Find(unsigned int color) const
	{
		RECT box = { kWidth, kHeight, -kWidth, -kHeight };
		for (int y = 0; y < kHeight; ++y)
			for (int x = 0; x < kWidth; ++x)
				if ((bits[y * kWidth + x] & 0xFFFFFF) == color)
					box = { std::min<LONG>(box.left, x - kLeft), std::min<LONG>(box.top, y - kTop), std::max<LONG>(box.right, x - kLeft + 1), std::max<LONG>(box.bottom, y - kTop + 1) };
		if (box.right <= box.left)
			box = { 0, 0, 0, 0 };
		return box;
	}
};

// 2026-03-04 is a Wednesday.
std::time_t At(int year, int month, int day, int hour, int minute)
{
	std::tm parts = {};
	parts.tm_year = year - 1900;
	parts.tm_mon = month - 1;
	parts.tm_mday = day;
	parts.tm_hour = hour;
	parts.tm_min = minute;
	return _mkgmtime(&parts);
}

const TopSkyMap* MapNamed(const TopSkyData& data, const std::string& name)
{
	for (const TopSkyMap& map : data.maps)
		if (map.name == name)
			return &map;
	return nullptr;
}

const char kTopSkyMaps[] =
	"SCTFILEPATH:..\\Sector\\T_*\r\n"
	"COLORDEF:Sea:1:2:3\r\n"
	"LINESTYLEDEF:long:solid:-:12,4\r\n"
	"SYMBOLDEF:VRP\r\nMOVETO:0:-2\r\nLINETO:0:3 //up\r\nARC:0:0:4:0:360\r\n\r\n"
	"// a comment\r\n"
	"MAP:Lines //with a remark\r\nFOLDER:Test Maps\r\nCOLOR:Sea\r\nSTYLE:Long:2\r\nLINE:N051.10.00.000:W000.12.00.000:N051.08.00.000:W000.10.00.000:\r\n"
	"LINE:N051.09.00.000:W000.12.00.000:N051.07.00.000:W000.10.00.000\r\nZOOM:9\r\nLINE:ALPHA:BRAVO\r\nZOOM:5\r\nSTYLE:Dash\r\nLINE:EGKK/26L:ALPHA\r\n"
	"MAP:Areas\r\nFOLDER:Test Maps\r\nLAYER:-1\r\nACTIVE:1\r\nCOLOR:::Active_Map_Type_6\r\n"
	"COORD:N051.10.00.000:W000.12.00.000\r\nCOORD:N051.10.00.000:W000.08.00.000 //Mid\r\nCOORD:N051.08.00.000:W000.10.00.000\r\nCOORDPOLY:100\r\n"
	"COLOR:Sea\r\nCOORDLINE\r\nCOORD:N051.05.00.000:W000.12.00.000\r\nCOORDLINE\r\n"
	"MAP:Words\r\nCOLOR:Map_Info:Sea\r\nACTIVE:RWY:ARR:EGKK26L:DEP:*\r\nASRDATA:Fixes,Names\r\nSYMBOL:VRP:N051.09.00.000:W000.12.00.000:Hill/Lake:0:-10\r\nSYMBOL:Unknown:BRAVO\r\n"
	"ASRDATA:*\r\nFONTSIZE:*:1.5\r\nTEXTALIGN:LB\r\nTEXT:ALPHA:FL65:5:6\r\nFONTSIZE:0\r\nTEXT:N051.09.00.000:W000.12.00.000:Two\r\nTEXT:NOWHERE:Lost\r\n"
	"SCTFILEDATA:GEO\\EGKK Taxi\r\nSCTFILEDATA:FREETEXT\\Bases\r\nSCTFILEDATA:GEO\\Not there\r\n";

const char kTopSkySettings[] =
	"// colours\r\nSetup_COOPANS=1\r\nColor_Map_Info=10,20,30\r\nColor_Assumed=5,6,7 //mine\r\nColor_Active_Map_Type_6=\r\nMaps_FontSize=12\r\n"
	"[EGKK_]\r\nColor_Map_Info=40,50,60\r\n[EGKK_F_]\r\nColor_Map_Info=70,80,90\r\n";

void TestTopSkyFiles(const Folder& folder)
{
	folder.Write("T/Sector/T.sct", std::string(kSector) + "[RUNWAY]\r\n08R 26L 077 257 N051.08.43.000 W000.12.10.000 N051.09.01.000 W000.10.20.000 EGKK London Gatwick\r\n[FIXES]\r\nALPHA N051.08.00.000 W000.12.00.000\r\nBRAVO N051.09.30.000 W000.11.00.000\r\n[GEO]\r\nEGKK Taxi N051.08.00.000 W000.12.00.000 N051.08.30.000 W000.11.00.000\r\n");
	folder.Write("T/Sector/T.ese", "[FREETEXT]\r\nN051.08.00.000:W000.11.00.000:Bases:2500'\r\nN051.08.20.000:W000.11.00.000:Bases:3500'\r\nN051.08.20.000:W000.11.00.000:Bases Two:4500'\r\n");
	folder.Write("T/Plugin/TopSkyMaps.txt", kTopSkyMaps);
	folder.Write("T/Plugin/TopSkyMapsLocal.txt", "MAP:Mine\r\nCOORD:ALPHA\r\nCOORD:BRAVO\r\nCOORD:EGKK\r\nCOORDPOLY:E5\r\nLINE:ALPHA:BRAVO\r\n");
	folder.Write("T/Plugin/TopSkySettings.txt", kTopSkySettings);
	folder.Write("T/Plugin/TopSkySymbols.txt", "SYMBOL:PRIMARY\r\nMOVETO:0:0\r\n\r\nSYMBOL:DAPS\r\nPOLYGON:-4:-4:-4:4:4:4:4:-4\r\nSYMBOL:DAPS_SPI\r\nELLIPSE:0:0:9\r\n");
	const std::shared_ptr<const SectorData> sector = SharedSector(folder.At("T/Sector/T.sct"));
	CHECK(sector != nullptr);
	if (sector == nullptr)
		return;
	const std::shared_ptr<const TopSkyData> data = SharedTopSky(folder.At("T/Plugin"), sector);
	CHECK(data != nullptr && data->maps.size() == 4 && data->shapes.size() == 2);
	if (data == nullptr || data->maps.size() != 4)
		return;
	CHECK(SharedTopSky(folder.At("T\\Plugin"), sector) == data);	// one copy for all windows
	CHECK(SharedTopSky(folder.At("T/Nothing"), sector) == nullptr);

	const TopSkyMap& lines = data->maps[0];
	CHECK(lines.name == "Lines" && lines.folder == "Test Maps" && lines.active.empty());
	CHECK(lines.drawings.size() == 3);
	if (lines.drawings.size() == 3)
	{
		CHECK(lines.drawings[0].counts.size() == 2 && lines.drawings[0].points.size() == 4);
		const MapLook& dashed = data->looks[lines.drawings[0].look];
		CHECK(dashed.dashes.size() == 2 && dashed.dashes[0] == 12 && dashed.width == 2 && dashed.zoom == 0.0);
		// What is under a higher zoom stays under it.
		CHECK(data->looks[lines.drawings[1].look].zoom == 9.0 && data->looks[lines.drawings[2].look].zoom == 9.0);
		CHECK(data->looks[lines.drawings[2].look].style == PS_DASH && data->looks[lines.drawings[2].look].dashes.empty());
		CHECK(Near(lines.drawings[1].points[1].lat, 51.0 + 9.5 / 60.0));
		CHECK(Near(lines.drawings[2].points[0].lat, 51.0 + 9.0 / 60.0 + 1.0 / 3600.0));
	}

	const TopSkyMap& areas = data->maps[1];
	CHECK(areas.layer == -1 && areas.drawings.size() == 2);
	if (areas.drawings.size() == 2)
	{
		// Named only as what is behind the fill, a colour is for all of it.
		const MapLook& mask = data->looks[areas.drawings[0].look];
		CHECK(areas.drawings[0].kind == MapDrawing::Kind::Area && areas.drawings[0].points.size() == 3);
		CHECK(mask.fill == mask.back && mask.line == mask.back);
		// The points serve for a line as well. One more point starts anew, and is no line.
		CHECK(areas.drawings[1].kind == MapDrawing::Kind::Lines && areas.drawings[1].counts.size() == 1);
	}

	const TopSkyMap& words = data->maps[2];
	CHECK(words.folder == "AUTO" && words.drawings.size() == 7);
	if (words.drawings.size() == 7)
	{
		const MapDrawing& symbol = words.drawings[0];
		CHECK(symbol.kind == MapDrawing::Kind::Symbol && symbol.text == "Hill/Lake" && symbol.dy == -10 && data->shapes[symbol.shape].size() == 3);
		CHECK(data->looks[symbol.look].filter == 0 && data->filters[0].size() == 2);
		CHECK(data->shapes[words.drawings[1].shape].empty());
		const MapLook& big = data->looks[words.drawings[2].look];
		CHECK(words.drawings[2].text == "FL65" && words.drawings[2].dx == 5 && big.fontSize == 18 && big.column == 0 && big.row == 2 && big.filter == -1);
		CHECK(words.drawings[3].text == "Two" && data->looks[words.drawings[3].look].fontSize == 12);
		CHECK(words.drawings[4].kind == MapDrawing::Kind::Lines && words.drawings[4].points.size() == 2);
		CHECK(words.drawings[5].text == "2500'" && words.drawings[6].text == "3500'");
	}
	CHECK(data->maps[3].folder == "LMAPS");
	// An area in a map that names no colour, in the colour TopSky starts with.
	CHECK(data->maps[3].drawings.size() == 2);
	if (data->maps[3].drawings.size() == 2)
	{
		const MapLook& plain = data->looks[data->maps[3].drawings[0].look];
		CHECK(plain.fill == plain.line && plain.line >= 0 && data->colors[plain.fill] == "Active_Map" && data->maps[3].drawings[0].percent == 25);
	}

	// Colours: the maps file, then the settings, of which some are for a login, then TopSky's own.
	const auto color = [&](const char* name, const char* callsign)
	{
		const std::size_t number = std::find(data->colors.begin(), data->colors.end(), name) - data->colors.begin();
		return number < data->colors.size() ? data->Colors(callsign)[number] : kNoColor;
	};
	CHECK(color("Sea", "") == RGB(1, 2, 3));
	CHECK(color("Map_Info", "") == RGB(10, 20, 30) && color("Map_Info", "EGLL_APP") == RGB(10, 20, 30));
	CHECK(color("Map_Info", "EGKK_APP") == RGB(40, 50, 60) && color("Map_Info", "EGKK_F_APP") == RGB(70, 80, 90));
	CHECK(color("Active_Map_Type_6", "") == RGB(114, 69, 58));
	CHECK(color("Active_Map", "") == RGB(198, 174, 58));

	// What a view shows of it.
	typedef std::vector<bool> Shown;
	CHECK(data->FiltersOf({}) == Shown{ true });
	CHECK(data->FiltersOf({ { "HideMapData", "NERC,Names" } }) == Shown{ false } && data->FiltersOf({ { "HideMapData", "NERC" } }) == Shown{ true });
	CHECK(data->FiltersOf({ { "ShowMapData", "Fixes" } }) == Shown{ true } && data->FiltersOf({ { "ShowMapData", "NERC" } }) == Shown{ false });
	CHECK(data->FiltersOf({ { "ShowMapData", "Fixes" }, { "HideMapData", "Names" } }) == Shown{ false });

	// Aircraft.
	Target target;
	target.secondary = target.primary = target.modeS = target.correlated = true;
	target.rules = "I";
	target.state = TargetState::Assumed;
	const SymbolShape* symbol = data->SymbolOf(target);
	CHECK(symbol != nullptr && symbol->size() == 1 && (*symbol)[0].kind == SymbolStep::Polygon && TrackColorOf(target) == TrackColor::Assumed);
	target.ident = true;
	symbol = data->SymbolOf(target);
	CHECK(symbol != nullptr && (*symbol)[0].kind == SymbolStep::Arc && (*symbol)[0].values[2] == 9);
	target.secondary = false;
	CHECK(data->SymbolOf(target) == nullptr);	// there, but blank
	target.state = TargetState::Coordinated;
	CHECK(TrackColorOf(target) == TrackColor::Coordination);
	target.rules = "V";
	CHECK(TrackColorOf(target) == TrackColor::Unconcerned);
	const TopSkyPicture picture = PictureOf(*data, Session(), At(2026, 3, 4, 12, 0), MapChoices());
	CHECK(picture.tracks.size() == 5 && picture.tracks[3] == RGB(5, 6, 7) && picture.tracks[0] == kNoColor);
}

// Every map in the text by the name "M" plus a number, and whether it is active.
std::string Active(const Folder& folder, const std::string& conditions, const Session& session, std::time_t now)
{
	const std::shared_ptr<const TopSkyData> data = LoadTopSky(DirectoryOf(folder.Write("C/TopSkyMaps.txt", conditions)), nullptr);
	std::string active;
	for (const TopSkyMap& map : data->maps)
		active += map.IsActive(session, now) ? map.name : "";
	return active;
}

void TestTopSkyConditions(const Folder& folder)
{
	Session session;
	const std::time_t wednesday = At(2026, 3, 4, 12, 0);

	// Schedules. The day counts on which a window starts.
	const std::string days = "MAP:a\nACTIVE:0101:1231:3:0900:1700\nMAP:b\nACTIVE:0101:1231:4:0900:1700\nMAP:c\nACTIVE:0101:1231:3:1700:0900\nMAP:d\nACTIVE:0101:1231:67:0000:0000\n"
		"MAP:e\nACTIVE:1026:0328:1234567:0000:2359\nMAP:f\nACTIVE:0329:1025:1234567:0000:2359\nMAP:g\nACTIVE:260304:260304:0:1130:1230\nMAP:h\nACTIVE:0303:0304:0:1300:1200\n";
	CHECK(Active(folder, days, session, wednesday) == "aeg");
	CHECK(Active(folder, days, session, At(2026, 3, 4, 17, 0)) == "ce");
	CHECK(Active(folder, days, session, At(2026, 3, 5, 8, 59)) == "ce");
	CHECK(Active(folder, days, session, At(2026, 3, 5, 9, 0)) == "be");
	CHECK(Active(folder, days, session, At(2026, 3, 7, 0, 0)) == "de");
	CHECK(Active(folder, days, session, At(2026, 3, 8, 23, 59)) == "de");
	CHECK(Active(folder, days, session, At(2026, 3, 3, 13, 0)) == "eh");
	CHECK(Active(folder, days, session, At(2026, 7, 1, 8, 0)) == "f");
	CHECK(Active(folder, days, session, At(2027, 3, 4, 12, 0)) == "be");	// a Thursday, and another year

	// Runways: all that are listed, and none of those listed after them.
	session.arrivals = { "EGLL27R", "EGKK26L" };
	session.departures = { "EGLL27L" };
	CHECK(Active(folder, "MAP:a\nACTIVE:RWY:ARR:EGKK26L:DEP:*\nMAP:b\nACTIVE:RWY:ARR:EGKK08R:DEP:*\nMAP:c\nACTIVE:RWY:ARR:EGLL27R,EGKK26L:DEP:EGLL27L\nMAP:d\nACTIVE:RWY:ARR:EGLL27R,EGSS22:DEP:*\n"
		"MAP:e\nACTIVE:RWY:ARR:*:EGKK26L:DEP:*\nMAP:f\nACTIVE:RWY:ARR:*:EGSS22:DEP:*:EGSS22\nMAP:g\nACTIVE:RWY:ARR:EGLL09L|EGLL27R:DEP:*\n", session, wednesday) == "acfg");

	// Positions: mine, not mine, online, not online.
	session.position = "LS";
	session.online = { "LD", "LS", "TC" };
	CHECK(Active(folder, "MAP:a\nACTIVE:ID:L,LS:*:*:*\nMAP:b\nACTIVE:ID:LD:*:*:*\nMAP:c\nACTIVE:ID:LS:*:*:TC,TCS\nMAP:d\nACTIVE:ID:LS:*:LD,TC:TCS\nMAP:e\nACTIVE:ID:*:LS:*:*\n"
		"MAP:f\nACTIVE:ID:*:*:LD,TCS:*\nMAP:g\nACTIVE:ID:LS\n", session, wednesday) == "adg");
	CHECK(Active(folder, "MAP:a\nACTIVE:ID:LS:*:*:*\nMAP:b\nACTIVE:ID:*:*:*:*\n", Session(), wednesday) == "b");

	// One line will do, but only with those added to it.
	CHECK(Active(folder, "MAP:a\nACTIVE:ID:X:*:*:*\nACTIVE:ID:LS:*:*:*\nMAP:b\nACTIVE:ID:LS:*:*:*\nAND_ACTIVE:RWY:ARR:EGSS22:DEP:*\nMAP:c\nACTIVE:ID:LS:*:*:*\nAND_ACTIVE:RWY:ARR:EGSS22:DEP:*\nACTIVE:1\n"
		"MAP:d\nACTIVE:ID:X:*:*:*\nAND_ACTIVE:1\nMAP:e\nACTIVE:1\nACTIVE:ID:X:*:*:*\nAND_ACTIVE:1\nMAP:f\nCOLOR:Sea\n", session, wednesday) == "ace");

	// What only TopSky knows counts as not so.
	CHECK(Active(folder, "MAP:a\nACTIVE:AREA:EGD514\nMAP:b\nACTIVE:AREA:*:EGD514\nMAP:c\nACTIVE:AUP:EGD012\nMAP:d\nACTIVE:NOTAM:EGKK:closed\n", session, wednesday) == "b");

	// The choices, and how they are kept.
	const std::shared_ptr<const TopSkyData> data = LoadTopSky(DirectoryOf(folder.Write("C/TopSkyMaps.txt",
		"MAP:On\nACTIVE:1\nMAP:Under\nLAYER:-1\nACTIVE:1\nMAP:Off\nFOLDER:X/Y\nMAP:Later\nACTIVE:RWY:ARR:EGSS22:DEP:*\n")), nullptr);
	typedef std::vector<std::size_t> Numbers;
	CHECK(PictureOf(*data, session, wednesday, MapChoices()).maps == (Numbers{ 1, 0 }));
	CHECK(PictureOf(*data, session, wednesday, { { "X/Y\\Off", true }, { "AUTO\\On", false } }).maps == (Numbers{ 1, 2 }));

	MapChoices many, back;
	for (int i = 0; i < 60; ++i)
		many["Extended Centrelines\\EG" + std::to_string(i) + " + 27"] = i % 3 != 0;
	const std::vector<std::string> pieces = TextOf(many);
	CHECK(pieces.size() > 2 && std::all_of(pieces.begin(), pieces.end(), [](const std::string& piece) { return piece.size() <= 401; }));
	for (const std::string& piece : pieces)
		AddChoices(piece, back);
	CHECK(back == many);
	CHECK(TextOf(MapChoices()).empty());
	AddChoices(";nonsense;+;", back);
	CHECK(back == many);
}

// The maps in a window: only for the display types of the plugin, switched by the session and
// by hand.
void TestTopSkyWindow(const Folder& folder)
{
	folder.Write("W/Sector/T.sct", kSector);
	folder.Write("W/Plugin/TopSky.dll", "x");
	folder.Write("W/Symbology.txt", "Datablock:non concerned:255:3.5:0:0:7\r\n");	// and no aircraft symbols
	folder.Write("W/Plugin/TopSkySymbols.txt", "SYMBOL:DAPS\r\nPOLYGON:-4:-4:-4:4:4:4:4:-4\r\n");
	folder.Write("W/Plugin/TopSkySettings.txt", "Color_Unconcerned=0,0,254\r\nColor_Map_1=0,250,0\r\nColor_Map_2=250,0,250\r\n[EGKK_]\r\nColor_Map_1=0,240,0\r\n");
	const std::string triangle = "COORD:N051.09.18.000:W000.11.40.000\r\nCOORD:N051.09.18.000:W000.11.00.000\r\nCOORD:N051.08.42.000:W000.11.00.000\r\n";
	folder.Write("W/Plugin/TopSkyMaps.txt", "MAP:Runway\r\nCOLOR:Map_1\r\nACTIVE:RWY:ARR:EGKK26L:DEP:*\r\n" + triangle + "COORDPOLY:100\r\n"
		"MAP:By hand\r\nFOLDER:Mine\r\nCOLOR:Map_2\r\nASRDATA:Names\r\n" + triangle + "COORDPOLY:50\r\n"
		"MAP:Close\r\nFOLDER:Mine\r\nCOLOR:Map_2\r\nZOOM:200\r\n" + triangle + "COORDPOLY:100\r\n"
		"MAP:Twice\r\nACTIVE:RWY:ARR:EGSS22:DEP:*\r\nMAP:Twice\r\nACTIVE:1\r\n");
	const std::string profile = folder.Write("W/Test/Test.prf", "Settings\tsector\t\\..\\Sector\\T.sct\r\nSettings\tSettingsfileSYMBOLOGY\t\\..\\Symbology.txt\r\n"
		"Plugins\tPlugin1\t\\..\\Plugin\\Other.dll\r\nPlugins\tPlugin1Display0\tOther display\r\nPlugins\tPlugin12\t\\..\\Plugin\\TopSky.dll\r\nPlugins\tPlugin12Display0\tStandard ES radar screen\r\n");
	Profile read;
	CHECK(LoadProfile(profile, read) && SamePath(read.topSky, folder.At("W/Plugin")) && read.topSkyDisplays == std::vector<std::string>(1, "Standard ES radar screen"));

	const std::string area = "WINDOWAREA:51.140000:-0.200000:51.160000:-0.180000\r\nSHOWSB:1\r\n";
	const std::string radar = folder.Write("W/ASR/Radar.asr", "DisplayTypeName:Standard ES radar screen\r\n" + area);
	const std::string hiding = folder.Write("W/ASR/Hiding.asr", "DisplayTypeName:Standard ES radar screen\r\n" + area + "PLUGIN:TopSky plugin:HideMapData:Names\r\n");
	const std::string other = folder.Write("W/ASR/Other.asr", "DisplayTypeName:Other display\r\n" + area);
	std::string failure;
	const std::shared_ptr<const Scene> scene = BuildScene(profile, radar, failure);
	CHECK(scene != nullptr && scene->topSky != nullptr && scene->topSky->maps.size() == 5);
	if (scene == nullptr || scene->topSky == nullptr || scene->topSky->maps.size() != 5)
		return;

	MapView view;
	Picture picture;
	const std::time_t now = At(2026, 3, 4, 12, 0);
	const unsigned int green = 0x00FA00, purple = 0xFA00FA, blue = 0x0000FE;
	const auto has = [&](unsigned int color) { return !IsRectEmpty(&(picture.Draw(view), picture.Find(color))); };
	view.Resize(301, 201);
	CHECK(!view.NeedsSession());
	view.SetScene(BuildScene(profile, other, failure), MapPosition());
	CHECK(!view.NeedsSession() && !view.IsMapShown(0));
	view.SetScene(scene, MapPosition());
	CHECK(view.NeedsSession() && !has(green) && !has(purple));

	// The runway comes into use, and the user logs in.
	Session session;
	session.arrivals = { "EGKK26L" };
	CHECK(view.SetSession(session, now) && view.IsMapShown(0) && has(green));
	CHECK(!view.SetSession(session, now + 60));
	const unsigned int inside = picture.At(180, 68);
	CHECK(inside == green);
	session.callsign = "EGKK_APP";
	CHECK(view.SetSession(session, now + 61) && !has(green) && has(0x00F000));

	// By hand. Half of an area lets half of what is below through.
	view.ShowMap(1, true);
	CHECK(view.IsMapShown(1) && view.ChosenMaps().size() == 1 && has(purple) && has(0x00F000));
	int through = 0;
	for (int y = 64; y < 72; ++y)
		for (int x = 176; x < 184; ++x)
			through += picture.At(x, y) == 0x00F000 ? 1 : 0;
	CHECK(through == 32);
	view.ShowMap(1, false);
	CHECK(view.ChosenMaps().empty() && !has(purple));	// as TopSky would have it
	view.ShowMap(0, false);
	CHECK(view.ChosenMaps().size() == 1 && !has(0x00F000));
	const MapChoices kept = view.ChosenMaps();
	view.SetChosenMaps(MapChoices());
	CHECK(has(0x00F000));

	// Two of one name go together, whichever of them is the one that is on.
	CHECK(view.IsMapShown(3) && view.IsMapShown(4));
	view.ShowMap(3, false);
	CHECK(!view.IsMapShown(3) && !view.IsMapShown(4) && view.ChosenMaps().size() == 1);
	view.ShowMap(3, true);
	CHECK(view.IsMapShown(4) && view.ChosenMaps().empty());

	// Too far out for the last one, which is at 200 pixels per mile. This is about 160.
	view.SetChosenMaps(kept);
	view.ShowMap(2, true);
	CHECK(view.IsMapShown(2) && !has(purple));
	view.Zoom(150, 100, 3.0);
	CHECK(has(purple));

	// The choices last from view to view, but this one never shows that part.
	view.SetScene(BuildScene(profile, hiding, failure), MapPosition());
	view.ShowMap(2, false);
	view.ShowMap(1, true);
	CHECK(view.IsMapShown(1) && !view.IsMapShown(0) && !has(purple));

	// EuroScope's symbols are blank here, and TopSky's are not.
	const std::shared_ptr<Traffic> traffic = std::make_shared<Traffic>();
	Target target;
	target.callsign = "ABC123";
	target.position = { 51.15, -0.19 };
	target.secondary = target.modeS = target.correlated = target.modeC = true;
	traffic->targets.push_back(target);
	view.tags = false;
	view.SetTraffic(traffic);
	CHECK(has(blue));
	const RECT box = picture.Find(blue);
	CHECK(box.right - box.left == 9 && box.bottom - box.top == 9 && box.left + 4 == 150 && box.top + 4 == 100);
	view.SetScene(BuildScene(profile, other, failure), MapPosition());
	view.SetTraffic(traffic);
	CHECK(!has(blue));

	// Without its files the view still shows, with a note.
	const std::string gone = folder.Write("W/Test/Gone.prf", "Settings\tsector\t\\..\\Sector\\T.sct\r\nPlugins\tPlugin0\t\\..\\Nowhere\\TopSky.dll\r\nPlugins\tPlugin0Display0\tStandard ES radar screen\r\n");
	const std::shared_ptr<const Scene> without = BuildScene(gone, radar, failure);
	CHECK(without != nullptr && without->topSky == nullptr && without->note.find("TopSky") != std::string::npos);
}

void TestMapView(const Folder& folder)
{
	folder.Write("G/Sector/T.sct", kSector);
	folder.Write("G/Plugin/vSMR.dll", "x");
	folder.Write("G/Tags.txt", "TAGS\nTAGFAMILY:NODE\nTAGTYPE:0:0:0\nTAGITEM:9::1:0:0:0::0:1:::1\n");
	const std::string settings = "Settings\tsector\t\\..\\Sector\\T.sct\r\nSettings\tSettingsfileTAGS\t\\..\\Tags.txt\r\n";
	const std::string profile = folder.Write("G/Test/Test.prf", settings + "Plugins\tPlugin0\t\\..\\Plugin\\vSMR.dll\r\nPlugins\tPlugin0Display0\tSMR radar display\r\n");
	const std::string without = folder.Write("G/Test/Without.prf", settings);
	const std::string body = "TAGFAMILY:NODE\r\nWINDOWAREA:51.140000:-0.200000:51.160000:-0.180000\r\nPLUGIN:TopSky plugin:Airport:EGLL\r\n"
		"PLUGIN:vSMR Vatsim UK:Airport:EGKK\r\nPLUGIN:vSMR Vatsim UK:ShowSID:0\r\n";
	const std::string smr = folder.Write("G/ASR/Smr.asr", "DisplayTypeName:SMR radar display\r\n" + body);
	const std::string named = folder.Write("G/ASR/Named.asr", "DisplayTypeName:SMR radar display\r\nPLUGIN:vSMR Vatsim UK:ActiveProfile:Strict\r\n" + body);
	const std::string radar = folder.Write("G/ASR/Radar.asr", "DisplayTypeName:Standard ES radar screen\r\n" + body);
	std::string failure;
	const std::shared_ptr<const Scene> scene = BuildScene(profile, smr, failure);
	CHECK(scene != nullptr);
	if (scene == nullptr)
		return;
	CHECK(scene->groundOptions.airport == "EGKK" && !scene->groundOptions.sid && scene->groundOptions.wake);

	MapView view;
	CHECK(view.TagChoices().empty() && view.TagsInUse().empty() && !view.Needs().ground);
	view.SetScene(BuildScene(without, smr, failure), MapPosition());
	CHECK(view.TagsInUse() == "NODE" && view.GroundLabelsOfView().empty());
	view.SetScene(BuildScene(profile, radar, failure), MapPosition());
	CHECK(view.TagsInUse() == "NODE" && view.GroundLabelsOfView() == "vSMR Easy" && !view.Needs().ground && view.Needs().history == 0);
	view.SetScene(BuildScene(profile, named, failure), MapPosition());
	CHECK(view.TagsInUse() == "vSMR Strict");
	view.Resize(301, 201);
	view.SetScene(scene, MapPosition());
	CHECK((view.TagChoices() == std::vector<std::string>{ "NODE", "vSMR Easy", "vSMR Strict", "vSMR Empty" }));
	CHECK(view.TagsInUse() == "vSMR Easy" && view.Needs().ground && view.Needs().history == 4);
	view.tagFamily = "NODE";
	CHECK(view.TagsInUse() == "NODE" && view.TagsOfView() == "vSMR Easy" && !view.Needs().ground);
	view.tagFamily = "vSMR Gone";
	CHECK(view.TagsInUse() == "vSMR Easy");

	Target target;
	target.callsign = "EZY1";
	target.position = { 51.15, -0.19 };		// the middle of the map
	target.planned = true;
	target.origin = "EGKK";
	target.type = "A388";
	target.squawk = target.assignedSquawk = "4601";
	const std::shared_ptr<Traffic> traffic = std::make_shared<Traffic>();
	traffic->targets.push_back(target);
	view.SetTraffic(traffic);

	const unsigned int yellow = 0xFFF249, blue = 0x2832C8, white = 0xFFFFFF;
	Picture picture;
	picture.Draw(view);
	RECT box = picture.Find(blue);
	CHECK(box.left < 150 && box.right > 150 && std::abs(box.left + box.right - 300) <= 2);
	CHECK(box.top == 100 - 25 - 13 && box.bottom == 100 - 25 + 13);
	CHECK(picture.At(150, 100) == white && picture.At(147, 97) == white && picture.At(153, 97) == white && picture.At(150, 90) == white);

	view.tags = false;
	picture.Draw(view);
	CHECK(IsRectEmpty(&(box = picture.Find(blue))));
	CHECK(picture.At(147, 97) == white && picture.At(150, 90) != white);

	// At 1000 pixels to the mile its wings span 43 and it is 39 long, less some smoothing.
	MapPosition close;
	close.fitted = false;
	close.center = target.position;
	close.scale = 1000.0;
	view.SetScene(scene, close);
	picture.Draw(view);
	box = picture.Find(yellow);
	CHECK(std::abs(box.right - box.left - 41) <= 3 && std::abs(box.bottom - box.top - 37) <= 3);
	CHECK(picture.At(150, 100 - 15) == yellow && picture.At(150 + 17, 100 + 4) == yellow && picture.At(150 + 17, 100 - 12) != yellow);
	view.Rotate(270.0);		// east up, so that north is on the left
	picture.Draw(view);
	box = picture.Find(yellow);
	CHECK(std::abs(box.right - box.left - 37) <= 3 && std::abs(box.bottom - box.top - 41) <= 3);
	CHECK(picture.At(150 - 15, 100) == yellow && picture.At(150 + 4, 100 - 17) == yellow && picture.At(150 - 12, 100 - 17) != yellow);
	view.SetScene(scene, MapPosition());
	view.tags = true;

	// Nothing may leave the map, wherever aircraft are.
	traffic->targets.clear();
	for (int i = 0; i < 60; ++i)
	{
		target.callsign = "TST" + std::to_string(i);
		target.position = { 51.136 + (i % 10) * 0.003, -0.206 + (i / 10) * 0.006 };
		target.history.assign(4, { { target.position.lat - 0.001, target.position.lon }, 0.0 });
		traffic->targets.push_back(target);
	}
	picture.Draw(view);
	int outside = 0;
	for (int y = 0; y < Picture::kHeight; ++y)
		for (int x = 0; x < Picture::kWidth; ++x)
			if ((x < Picture::kLeft || y < Picture::kTop || x >= Picture::kLeft + 301 || y >= Picture::kTop + 201)
				&& (picture.bits[y * Picture::kWidth + x] & 0xFFFFFF) != 0x123456)
				++outside;
	CHECK(outside == 0);
	CHECK(!IsRectEmpty(&(box = picture.Find(0x00FFFF))));	// where they came from
}

Target Aircraft(const std::string& callsign, double lat, double lon)
{
	Target target;
	target.callsign = callsign;
	target.position = { lat, lon };
	target.planned = target.correlated = target.modeC = target.primary = target.secondary = true;
	target.origin = "EGKK";
	target.type = "A388";
	target.squawk = target.assignedSquawk = "4601";
	return target;
}

// Where a tag can be grabbed: the box of all points that lead to it.
RECT TagBox(const MapView& view, const std::string& callsign)
{
	RECT box = { 9999, 9999, -9999, -9999 };
	for (int y = -100; y < 400; ++y)
		for (int x = -100; x < 500; ++x)
			if (view.TagAt(x, y) == callsign)
				box = { std::min<LONG>(box.left, x), std::min<LONG>(box.top, y), std::max<LONG>(box.right, x + 1), std::max<LONG>(box.bottom, y + 1) };
	return box;
}

bool Moved(const RECT& from, const RECT& to, int dx, int dy)
{
	return to.left == from.left + dx && to.right == from.right + dx && to.top == from.top + dy && to.bottom == from.bottom + dy;
}

// Uses the files of TestMapView.
void TestMoveTags(const Folder& folder)
{
	const std::string profile = folder.At("G\\Test\\Test.prf");
	std::string failure;
	const std::shared_ptr<const Scene> scene = BuildScene(profile, folder.At("G\\ASR\\Smr.asr"), failure);
	CHECK(scene != nullptr);
	if (scene == nullptr)
		return;
	// In the middle of the map, but not on the edge between two pixels, where panning could
	// round it either way.
	const std::shared_ptr<Traffic> both = std::make_shared<Traffic>();
	both->targets = { Aircraft("EZY1", 51.14998, -0.18998), Aircraft("EZY2", 51.14998, -0.18998) };
	const std::shared_ptr<Traffic> second = std::make_shared<Traffic>();
	second->targets = { both->targets[1] };

	const unsigned int blue = 0x2832C8, white = 0xFFFFFF;
	Picture picture;
	for (const char* const family : { "NODE", "vSMR Easy" })
	{
		const bool ground = std::string(family) != "NODE";
		MapView view;
		view.Resize(301, 201);
		view.SetScene(scene, MapPosition());
		view.tagFamily = family;
		CHECK(view.TagsInUse() == family && view.TagAt(150, 100).empty());
		view.MoveTag("EZY1", 5, 5);		// not drawn yet, so there is nothing to move
		CHECK(!view.HasMovedTags());

		view.SetTraffic(both);
		picture.Draw(view);
		const RECT first = TagBox(view, "EZY1");
		const RECT other = TagBox(view, "EZY2");
		CHECK(first.right - first.left > 10 || !ground);
		CHECK(other.right - other.left > 10 && other.bottom - other.top > 5);
		CHECK(view.TagAt(5, 195).empty());

		// By as much as asked, in one go or several, wherever it was put to begin with.
		view.MoveTag("EZY2", -60, 40);
		view.MoveTag("EZY2", -10, 5);
		CHECK(view.HasMovedTags());
		picture.Draw(view);
		RECT box = TagBox(view, "EZY2");
		CHECK(Moved(other, box, -70, 45));
		picture.Draw(view);
		CHECK(Moved(box, TagBox(view, "EZY2"), 0, 0));

		// The box is where it is drawn.
		CHECK(!ground || picture.At(box.left + 1, box.top + 1) == blue);

		// It keeps its distance from the aircraft, also when that leaves the map.
		view.Pan(20, -10);
		picture.Draw(view);
		CHECK(Moved(box, TagBox(view, "EZY2"), 20, -10));
		view.Pan(-20, 10);
		view.MoveTag("EZY2", -400, 0);
		view.Pan(500, 0);
		picture.Draw(view);
		CHECK(Moved(box, TagBox(view, "EZY2"), 100, 0));
		view.Pan(-500, 0);
		view.MoveTag("EZY2", 400, 0);

		// A new position of the aircraft moves it along, and it does not care who else is there.
		view.SetTraffic(second);
		picture.Draw(view);
		CHECK(view.HasMovedTags() && Moved(box, TagBox(view, "EZY2"), 0, 0));
		CHECK(TagBox(view, "EZY1").right < 0);

		view.tags = false;
		picture.Draw(view);
		CHECK(TagBox(view, "EZY2").right < 0);
		view.tags = true;
		view.aircraft = false;
		picture.Draw(view);
		CHECK(TagBox(view, "EZY2").right < 0);
		view.aircraft = true;

		view.SetTraffic(both);
		view.PutTagsBack();
		CHECK(!view.HasMovedTags());
		picture.Draw(view);
		CHECK(Moved(other, TagBox(view, "EZY2"), 0, 0));

		// Forgotten with the aircraft.
		view.MoveTag("EZY1", 30, 30);
		CHECK(view.HasMovedTags());
		view.SetTraffic(second);
		CHECK(!view.HasMovedTags());
	}

	// Ground labels get out of the way of one that was put there by hand, which stays.
	MapView view;
	view.Resize(301, 201);
	view.SetScene(scene, MapPosition());
	view.SetTraffic(both);
	picture.Draw(view);
	const RECT first = TagBox(view, "EZY1");
	const RECT other = TagBox(view, "EZY2");
	RECT common;
	CHECK(!IntersectRect(&common, &first, &other));
	view.MoveTag("EZY2", first.left - other.left, first.top - other.top);
	picture.Draw(view);
	const RECT pushed = TagBox(view, "EZY1");
	const RECT held = TagBox(view, "EZY2");
	CHECK(Moved(first, held, 0, 0) && !IntersectRect(&common, &pushed, &held));

	// The line ends at the near side of the box, here straight to the left of the aircraft.
	view.SetTraffic(second);
	view.PutTagsBack();
	picture.Draw(view);
	const RECT alone = TagBox(view, "EZY2");
	view.MoveTag("EZY2", 100 - alone.right, 100 - (alone.top + alone.bottom) / 2);
	picture.Draw(view);
	CHECK(TagBox(view, "EZY2").right == 100);
	CHECK(picture.At(105, 100) == white && picture.At(140, 100) == white && picture.At(150, 80) != white);

	// The same for a tag, which has no line until it is moved.
	view.PutTagsBack();
	view.tagFamily = "NODE";
	picture.Draw(view);
	const unsigned int empty = picture.At(120, 100);
	const RECT tag = TagBox(view, "EZY2");
	CHECK(tag.left == 150 + 15);
	view.MoveTag("EZY2", 100 - tag.right, 100 - (tag.top + tag.bottom) / 2);
	picture.Draw(view);
	CHECK(TagBox(view, "EZY2").right == 100);
	const unsigned int line = picture.At(120, 100);
	CHECK(line != empty && picture.At(103, 100) == line && picture.At(134, 100) == line);
	CHECK(picture.At(120, 99) == empty && picture.At(120, 101) == empty);
}

// Several airports, three of them close together, and one without a runway.
const char kPlaces[] =
	"[INFO]\r\nTest\r\nTEST_CTR\r\nEGKK\r\nN051.00.00.000\r\nW001.00.00.000\r\n60\r\n36\r\n0\r\n1\r\n"
	"[AIRPORT]\r\nEGKK 124.225 N051.09.00.000 W000.12.00.000 D\r\nEGKB 134.800 N051.19.48.000 E000.01.48.000 D\r\n"
	"EGKR 119.600 N051.12.36.000 W000.08.24.000 D\r\nEGHI 118.200 N050.57.00.000 W001.21.36.000 D\r\nEGXX 000.000 N051.09.00.000 W000.10.30.000 D\r\n"
	"[RUNWAY]\r\n08R 26L 078 258 N051.08.44.000 W000.12.41.000 N051.09.03.000 W000.10.04.000 EGKK London Gatwick\r\n"
	"03  21  029 209 N051.19.17.000 E000.01.32.000 N051.20.12.000 E000.02.24.000 EGKB London Biggin Hill\r\n"
	"07  25  074 254 N051.12.30.000 W000.08.58.000 N051.12.40.000 W000.07.41.000 EGKR Redhill\r\n"
	"02  20  018 198 N050.56.35.000 W001.21.49.000 N050.57.28.000 W001.21.20.000 EGHI Southampton\r\n"
	"[VOR]\r\nBIG 115.100 N051.19.51.150 E000.02.05.320\r\n"
	"[NDB]\r\nGY 365.000 N051.07.50.000 W000.18.57.000\r\n"
	"[FIXES]\r\nGATEX N050.40.00.000 W000.12.00.000\r\nBIG N052.00.00.000 W002.00.00.000\r\nLOREL N052.00.00.000 W000.03.00.000\r\n";

std::string Idents(const std::vector<Place>& places)
{
	std::string idents;
	for (const Place& place : places)
		idents += (idents.empty() ? "" : " ") + place.ident;
	return idents;
}

void TestPlaces(const Folder& folder)
{
	folder.Write("B/Sector/T.sct", kPlaces);
	const std::string settings = "Settings\tsector\t\\..\\Sector\\T.sct\r\n";
	const std::string profile = folder.Write("B/Test/Test.prf", settings);
	const std::string shared = folder.Write("B/ASR/S_Ground.asr", "DisplayTypeName:SMR radar display\r\nWINDOWAREA:50.930000:-1.390000:50.970000:-1.330000\r\nPLUGIN:vSMR Vatsim UK:Airport:EGHI\r\n");
	const std::string plain = folder.Write("B/ASR/Plain.asr", "DisplayTypeName:Standard ES radar screen\r\nDisplayRotation:90.0\r\nWINDOWAREA:50.930000:-1.390000:50.970000:-1.330000\r\n");
	std::string failure;
	const std::shared_ptr<const Scene> scene = BuildScene(profile, shared, failure);
	CHECK(scene != nullptr);
	if (scene == nullptr)
		return;
	const SectorData& sector = *scene->sector;
	const GeoPoint gatwick = { 51.15, -0.2 };

	Place place;
	CHECK(FindPlace(sector, " egkb ", place) && place.kind == PlaceKind::Airport && place.ident == "EGKB" && place.name == "London Biggin Hill" && Near(place.position.lat, 51.33));
	CHECK(FindPlace(sector, "BIG", place) && place.kind == PlaceKind::Vor && Near(place.position.lat, 51.330875));
	CHECK(FindPlace(sector, "GATEX", place) && place.kind == PlaceKind::Fix);
	CHECK(!FindPlace(sector, "EGK", place) && !FindPlace(sector, "", place));

	CHECK(Idents(SearchPlaces(sector, "", gatwick, 100)) == "EGKK EGXX EGKR EGKB EGHI");
	CHECK(Idents(SearchPlaces(sector, "", { 50.95, -1.36 }, 2)) == "EGHI EGKK");
	CHECK(Idents(SearchPlaces(sector, "egk", gatwick, 100)) == "EGKK EGKR EGKB");
	CHECK(Idents(SearchPlaces(sector, "kb", gatwick, 100)) == "EGKB");
	CHECK(Idents(SearchPlaces(sector, "big", gatwick, 100)) == "BIG BIG EGKB");		// exactly that first, then Biggin Hill
	CHECK(Idents(SearchPlaces(sector, "gat", gatwick, 100)) == "EGKK GATEX");
	CHECK(Idents(SearchPlaces(sector, "hampton", gatwick, 100)) == "EGHI");
	CHECK(Idents(SearchPlaces(sector, "London", gatwick, 100)) == "EGKK EGKB");
	CHECK(SearchPlaces(sector, "nowhere", gatwick, 100).empty());
	CHECK(Near(SearchPlaces(sector, "EGKB", gatwick, 1)[0].distance, 13.8, 0.1));

	CHECK(NameOfPoint(sector, gatwick) == "EGKK");
	CHECK(NameOfPoint(sector, { 51.33, 0.03 }) == "EGKB");		// rather than the VOR on it
	CHECK(NameOfPoint(sector, { 50.67, -0.2 }) == "GATEX");
	CHECK(NameOfPoint(sector, { 49.0, 5.0 }).empty());

	// Whose ground labels a shared view shows.
	CHECK(AirportInView(sector, "EGHI", { 50.95, -1.36 }, 1.0) == "EGHI");
	CHECK(AirportInView(sector, "EGHI", gatwick, 1.0) == "EGKK");
	CHECK(AirportInView(sector, "EGHI", { 51.15, -0.176 }, 1.0) == "EGKK");		// nearer to the one without a runway
	CHECK(AirportInView(sector, "EGHI", { 51.21, -0.14 }, 1.0) == "EGKR");
	CHECK(AirportInView(sector, "EGHI", { 51.18, -0.17 }, 1.0) == "EGKR" || AirportInView(sector, "EGHI", { 51.18, -0.17 }, 1.0) == "EGKK");
	CHECK(AirportInView(sector, "EGKK", { 51.18, -0.17 }, 1.0) == "EGKK");		// between the two
	CHECK(AirportInView(sector, "EGKK", { 51.21, -0.14 }, 30.0) == "EGKK");		// zoomed out
	CHECK(AirportInView(sector, "EGHI", { 51.15, -0.2 }, 30.0) == "EGKK");
	CHECK(AirportInView(sector, "EGHI", { 49.0, 5.0 }, 1.0) == "EGHI");
	CHECK(AirportInView(sector, "ZZZZ", { 49.0, 5.0 }, 1.0) == "ZZZZ");

	// Going there.
	MapView view;
	view.Center(gatwick);				// without a map this must do no harm
	view.Show(MapArea());
	CHECK(view.GroundAirport().empty() && !view.IsAt(MapArea()));
	view.Resize(401, 301);
	view.SetScene(scene, MapPosition());
	CHECK(view.GroundAirport() == "EGHI");
	const double scale = view.Area().width;
	view.Center(gatwick);
	CHECK(view.GroundAirport() == "EGKK" && Near(view.Middle().lat, 51.15) && Near(view.Middle().lon, -0.2) && Near(view.Area().width, scale));
	CHECK(!view.Position().fitted);
	view.SetScene(BuildScene(profile, plain, failure), MapPosition());
	view.Center(gatwick);
	CHECK(view.GroundAirport().empty() && view.Rotation() == 90.0);		// its view names none

	// A bookmark brings back what was shown, turned as it was.
	view.Rotate(30.0);
	const MapArea area = view.Area();
	const double before = view.Position().scale;
	CHECK(view.IsAt(area) && area.turned && area.rotation == 30.0);
	view.Zoom(50, 60, 4.0);
	CHECK(!view.IsAt(area));
	view.Show(area);
	CHECK(view.IsAt(area) && Near(view.Position().scale, before, before * 1e-9) && Near(view.Middle().lon, -0.2));
	view.RotateAsView();
	CHECK(!view.IsAt(area) && view.Rotation() == 90.0);
	view.Pan(3, 0);
	view.Show(area);
	CHECK(view.IsAt(area) && view.Rotation() == 30.0);

	// In a window of another size it is all there, and no more zoomed out than that takes.
	view.Resize(201, 301);
	CHECK(!view.IsAt(area));
	view.Show(area);
	CHECK(view.IsAt(area) && Near(view.Position().scale, before / 2.0, 1e-6) && view.Area().height >= area.height);

	// One that was not turned takes the rotation of the view.
	view.RotateAsView();
	const MapArea straight = view.Area();
	view.Rotate(180.0);
	view.Show(straight);
	CHECK(!straight.turned && view.Rotation() == 90.0 && view.IsAt(straight));
}

std::string Names(const Bookmarks& bookmarks, const std::string& view)
{
	std::string names;
	for (const Bookmark& bookmark : bookmarks.For(view))
		names += (names.empty() ? "" : ", ") + bookmark.name;
	return names;
}

void TestBookmarks(const Folder& folder)
{
	CHECK(ViewKey("C:\\UK\\Data\\ASR\\AC_S\\S_Ground.asr") == "AC_S\\S_Ground.asr" && ViewKey("x.asr") == "x.asr");

	const std::vector<std::string> files = { folder.At("none\\marks.txt"), folder.At("marks.txt") };	// the first cannot be written
	const std::string ground = "AC_S\\S_Ground.asr", radar = "AC_S\\S_Radar.asr";
	Bookmarks bookmarks(files);
	CHECK(Names(bookmarks, ground).empty() && bookmarks.Path() == files[0]);
	Bookmark bookmark;
	bookmark.view = ground;
	bookmark.name = "  Biggin | Hill\t";
	bookmark.area.center = { 51.330833, 0.0325 };
	bookmark.area.width = 2.25;
	bookmark.area.height = 1.5;
	CHECK(bookmarks.Add(bookmark) && bookmarks.Path() == files[1] && Names(bookmarks, "ac_s\\S_GROUND.asr") == "Biggin / Hill");
	bookmark.name = "EGHI";
	bookmark.area.turned = true;
	bookmark.area.rotation = 37.5;
	CHECK(bookmarks.Add(bookmark) && bookmarks.Add(bookmark) && Names(bookmarks, ground) == "Biggin / Hill, EGHI, EGHI 2" && Names(bookmarks, radar).empty());
	bookmark.name = " ";
	CHECK(bookmarks.Add(bookmark) && bookmarks.For(ground).size() == 3);
	bookmark.name = std::string(200, 'x');
	CHECK(bookmarks.Add(bookmark) && bookmarks.For(ground).back().name.size() == 40 && bookmarks.Remove(bookmarks.For(ground).back()));

	// Another EuroScope reads the same.
	Bookmarks other(files);
	CHECK(Names(other, ground) == "Biggin / Hill, EGHI, EGHI 2" && !other.Refresh());
	CHECK(other.Find(ground, "biggin / hill", bookmark) && !bookmark.area.turned && Near(bookmark.area.center.lat, 51.330833)
		&& Near(bookmark.area.center.lon, 0.0325) && Near(bookmark.area.width, 2.25) && Near(bookmark.area.height, 1.5));
	CHECK(other.Find(ground, "EGHI", bookmark) && bookmark.area.turned && Near(bookmark.area.rotation, 37.5));
	CHECK(!other.Find(radar, "EGHI", bookmark));

	const auto named = [&](const std::string& name) { bookmarks.Find(ground, name, bookmark); return bookmark; };
	CHECK(bookmarks.Move(named("EGHI 2"), ground, -1) && Names(bookmarks, ground) == "Biggin / Hill, EGHI 2, EGHI");
	CHECK(bookmarks.Move(named("EGHI"), ground, 1) && bookmarks.Move(named("Biggin / Hill"), ground, -1) && Names(bookmarks, ground) == "Biggin / Hill, EGHI 2, EGHI");
	CHECK(bookmarks.Rename(named("EGHI 2"), "Stands") && bookmarks.Rename(named("Stands"), "stands") && Names(bookmarks, ground) == "Biggin / Hill, stands, EGHI");
	CHECK(bookmarks.Rename(named("stands"), "eghi") && Names(bookmarks, ground) == "Biggin / Hill, eghi 2, EGHI");
	CHECK(bookmarks.Rename(named("EGHI"), "") && bookmarks.For(ground).size() == 3);
	bookmark = named("EGHI");
	CHECK(bookmarks.SetEverywhere(bookmark, ground, true) && Names(bookmarks, radar) == "EGHI" && Names(bookmarks, ground) == "Biggin / Hill, eghi 2, EGHI");
	CHECK(bookmarks.SetEverywhere(named("EGHI"), radar, false) && Names(bookmarks, radar) == "EGHI" && Names(bookmarks, ground) == "Biggin / Hill, eghi 2");
	MapArea area = named("Biggin / Hill").area;
	area.width = 9.0;
	CHECK(bookmarks.Replace(bookmark, area) && named("Biggin / Hill").area.width == 9.0);
	CHECK(other.Refresh() && !other.Refresh() && Names(other, ground) == "Biggin / Hill, eghi 2");

	// One that has gone in the meantime.
	Sleep(20);
	CHECK(other.Remove(bookmark) && Names(other, ground) == "eghi 2");
	CHECK(bookmarks.Rename(bookmark, "Back") && Names(bookmarks, ground) == "eghi 2");

	// Lines by hand, and ones that make no sense. Those stay in the file.
	Sleep(20);
	folder.Write("marks.txt", "; mine\r\n* | Home | 51.5, -0.25 | 3, 2\n" + ground + " | Turned | 51,-1 | 3,2 | -90\r\nno sense\r\n" + ground + " | Pole | 95, 0 | 3, 2 |\r\n"
		+ ground + " | Flat | 51, 0 | 0, 2 |\r\n" + ground + " | Words | a, b | 3, 2 |\r\n" + ground + " | HOME | 51, 0 | 3, 2 | north\r\n");
	CHECK(bookmarks.Refresh() && Names(bookmarks, ground) == "Home, Turned" && Names(bookmarks, radar) == "Home" && named("Turned").area.rotation == -90.0);
	CHECK(bookmarks.Remove(named("Home")));
	std::string text;
	CHECK(ReadWholeFile(files[1], text) && text.find("; mine\r\n") != std::string::npos && text.find("no sense\r\n") != std::string::npos
		&& text.find("| Pole |") != std::string::npos && text.find("| Words |") != std::string::npos && text.find("Home") == std::string::npos);
	const std::size_t size = text.size();
	CHECK(bookmarks.Add(named("Turned")) && bookmarks.Remove(named("Turned 2")) && ReadWholeFile(files[1], text) && text.size() == size);	// no second header

	// While it cannot be read nothing may be written over it.
	{
		Sleep(20);
		folder.Write("marks.txt", text + "* | New | 51.5, -0.25 | 3, 2 |\r\n");
		const HANDLE lock = CreateFileA(files[1].c_str(), GENERIC_READ, FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
		CHECK(!bookmarks.Refresh() && Names(bookmarks, ground) == "Turned");
		CHECK(!bookmarks.Add(named("Turned")) && !Bookmarks(files).Add(named("Turned")));
		CloseHandle(lock);
		CHECK(bookmarks.Refresh() && Names(bookmarks, ground) == "Turned, New");
	}

	// The user's own file wins over the one next to the DLL.
	const std::vector<std::string> both = { folder.At("pack.txt"), folder.At("marks.txt") };
	folder.Write("pack.txt", "* | Pack | 51.5, -0.25 | 3, 2 |\r\n");
	CHECK(Names(Bookmarks(both), ground) == "Turned, New");
	DeleteFileA(both[1].c_str());
	Bookmarks pack(both);
	CHECK(Names(pack, ground) == "Pack" && pack.Remove(pack.For(ground)[0]) && !FileExists(both[1]) && pack.Path() == both[0]);
	CHECK(bookmarks.Refresh() && Names(bookmarks, ground).empty());

	CHECK(!Bookmarks({ files[0] }).Add(named("x")));
	CHECK(!WriteWholeFile(files[0], "x") && WriteWholeFile(both[0], "") && ReadWholeFile(both[0], text) && text.empty());
}

// The parsed command in short, or "-" for a line that is not ours.
std::string Parsed(const std::string& line)
{
	static const char* const names[] = { "unknown", "toggle", "show", "hide", "reset", "reload", "new", "list", "name", "remove", "rotate", "tags", "update", "center" };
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
	CHECK(Parsed(".miniview 2 center Biggin Hill") == "2 center Biggin Hill" && Parsed(".miniview Centre egkb") == "0 center egkb" && Parsed(".miniview center") == "0 center");

	CHECK(Parsed(".miniview update") == "0 update");
	CHECK(Parsed(".miniview Update OFF") == "0 update off");
	CHECK(Parsed(".miniview update now") == "0 unknown");

	// These need a number, or cannot have one.
	CHECK(Parsed(".miniview remove") == "0 unknown");
	CHECK(Parsed(".miniview 2 update") == "2 unknown");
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

	// A row of buttons: all of them, or those from the wished one on.
	const auto row = [](const std::vector<int>& widths, int room, std::size_t wished)
	{
		const RowSpan span = FitRow(widths, room, 20, wished);
		return std::to_string(span.first) + "+" + std::to_string(span.count);
	};
	CHECK(row({ 50, 50, 50 }, 150, 0) == "0+3" && row({ 50, 50, 50 }, 150, 2) == "0+3");
	CHECK(row({ 50, 50, 50 }, 149, 0) == "0+2" && row({ 50, 50, 50 }, 149, 1) == "1+2");
	CHECK(row({ 50, 50, 50 }, 149, 2) == "1+2" && row({ 50, 50, 50 }, 149, 99) == "1+2");		// no room left unused at the end
	CHECK(row({ 50, 50, 50, 50 }, 90, 1) == "1+1" && row({ 50, 50, 50, 50 }, 10, 3) == "3+1");
	CHECK(row({ 90 }, 40, 0) == "0+1");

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

// All but asking GitHub.
void TestUpdates(const Folder& folder)
{
	CHECK(UpdateCheck::VersionIn("https://github.com/compunutter/ESMiniView/releases/tag/v1.10.2") == "1.10.2");
	for (const char* wrong : { "", "https://github.com/login", "https://github.com/x/releases", "/releases/tag/v", "/releases/tag/v1.4",
		"/releases/tag/v1.4.0-beta", "/releases/tag/v1.4.0/x", "/releases/tag/v1.4.0.1", "/releases/tag/v1.-4.0", "/releases/tag/v1. 4.0" })
		CHECK(UpdateCheck::VersionIn(wrong).empty());
	CHECK(UpdateCheck::IsNewer("1.10.0", "1.9.9") && UpdateCheck::IsNewer("2.0.0", "1.9.9") && UpdateCheck::IsNewer("1.4.1", "1.4.0"));
	CHECK(!UpdateCheck::IsNewer("1.4.0", "1.4.0") && !UpdateCheck::IsNewer("1.3.9", "1.4.0") && !UpdateCheck::IsNewer("", "1.4.0"));
	CHECK(!UpdateCheck::IsNewer(kVersion, kVersion) && UpdateCheck::IsNewer(kVersion, "1.3.0"));

	const std::vector<std::string> files = { folder.At("none\\off.txt"), folder.At("off.txt") };	// the first cannot be written
	CHECK(ChecksAtStart(files));
	CHECK(SetChecksAtStart(files, false) && !ChecksAtStart(files) && FileExists(files[1]));
	CHECK(SetChecksAtStart(files, false) && !ChecksAtStart(files));
	CHECK(SetChecksAtStart(files, true) && ChecksAtStart(files) && !FileExists(files[1]));
	CHECK(SetChecksAtStart(files, true) && ChecksAtStart(files));
	CHECK(!SetChecksAtStart({ files[0] }, false) && ChecksAtStart({ files[0] }));

	const std::vector<std::string> places = { folder.At("one.txt"), folder.At("two.txt") };
	CHECK(SetChecksAtStart(places, false) && FileExists(places[0]) && !FileExists(places[1]));
	folder.Write("two.txt", "");
	CHECK(SetChecksAtStart(places, true) && !FileExists(places[0]) && !FileExists(places[1]));

	// Next to the program first.
	char program[MAX_PATH] = "";
	GetModuleFileNameA(NULL, program, sizeof(program));
	const std::vector<std::string> real = NoUpdateFiles();
	CHECK(real.size() == 2 && SamePath(DirectoryOf(real[0]), DirectoryOf(program)) && SamePath(DirectoryOf(real[1]), EuroScopeDataDirectory()));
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
	TestJson();
	TestGroundLabels(folder);
	TestPlaceLabel();
	TestTopSkyFiles(folder);
	TestTopSkyConditions(folder);
	TestTopSkyWindow(folder);
	TestMapView(folder);
	TestMoveTags(folder);
	TestPlaces(folder);
	TestBookmarks(folder);
	TestCommands();
	TestLayout();
	TestLoader(folder);
	TestUpdates(folder);
	printf("%d checks, %d failed\n", s_Checks, s_Failures);
	return s_Failures == 0 ? 0 : 1;
}
