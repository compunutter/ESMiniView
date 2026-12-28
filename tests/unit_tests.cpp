// Checks of everything that does not need a window. Run without arguments; the files it needs
// are written to the temporary folder and removed again.

#include "../ESMiniView/Asr.hpp"
#include "../ESMiniView/GroundLabels.hpp"
#include "../ESMiniView/GroundRenderer.hpp"
#include "../ESMiniView/Json.hpp"
#include "../ESMiniView/Layout.hpp"
#include "../ESMiniView/MapView.hpp"
#include "../ESMiniView/Paths.hpp"
#include "../ESMiniView/Profile.hpp"
#include "../ESMiniView/ProfileFinder.hpp"
#include "../ESMiniView/Scene.hpp"
#include "../ESMiniView/SceneLoader.hpp"
#include "../ESMiniView/Tags.hpp"
#include "../ESMiniView/Updates.hpp"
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

// The parsed command in short, or "-" for a line that is not ours.
std::string Parsed(const std::string& line)
{
	static const char* const names[] = { "unknown", "toggle", "show", "hide", "reset", "reload", "new", "list", "name", "remove", "rotate", "tags", "update" };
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
	TestMapView(folder);
	TestCommands();
	TestLayout();
	TestLoader(folder);
	TestUpdates(folder);
	printf("%d checks, %d failed\n", s_Checks, s_Failures);
	return s_Failures == 0 ? 0 : 1;
}
