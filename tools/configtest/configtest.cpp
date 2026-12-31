// Runs the mod's own save code without the game. Built and started by run.py, which gives every test an empty
// folder and its own process, because the settings are globals.
#include "globals.h"
#include "config.h"
#include "savefile.h"
#include "esp.h"
#include "player.h"
#include "aimbot.h"
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <sstream>

namespace fs = std::filesystem;
using json = nlohmann::json;

static int failures = 0;
#define CHECK(condition) \
    do { if (!(condition)) { failures++; std::cout << "  line " << __LINE__ << ": " #condition << std::endl; } } while (0)

static const fs::path DEFAULT = "GTFOHax.json", SHARED = "GTFOHax-shared.json", SAVES = "GTFOHax-saves";

static std::string ReadText(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    std::stringstream text;
    text << file.rdbuf();
    return text.str();
}
static void WriteText(const fs::path& path, const std::string& text)
{
    if (path.has_parent_path())
        fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}
static json ReadJson(const fs::path& path) { return json::parse(ReadText(path)); }
static std::string Fixture() { return ReadText(getenv("CONFIGTEST_V1")); }
static json FixtureJson() { return json::parse(Fixture()); }
static bool Noticed(const char* key) { return !Config::notices.empty() && std::string(Config::notices.back().message.key) == key; }
static void SetReadOnly(const fs::path& path, bool on) { SetFileAttributesW(path.wstring().c_str(), on ? FILE_ATTRIBUTE_READONLY : FILE_ATTRIBUTE_NORMAL); }

// What a save looks like after converting the version 1 fixture
static json Converted()
{
    json doc = FixtureJson();
    SaveFile::Convert(doc, 1);
    return doc;
}
// Everything in the first one is also in the second one, which can have more
static bool Includes(const json& part, const json& whole)
{
    if (!part.is_object())
        return part == whole;
    for (const auto& [key, value] : part.items())
        if (!whole.contains(key) || !Includes(value, whole[key]))
        {
            std::cout << "  different: " << key << std::endl;
            return false;
        }
    return true;
}
// Without the parts only old versions wrote
static json Settings(json doc)
{
    for (const char* key : { "VisibleSection", "NonVisibleSection" })
        doc["EnemyESP"][key].erase("Type");
    return doc;
}

static std::map<std::string, std::function<void()>> tests = {
{ "fresh", [] {
    Config::Load();
    CHECK(Config::notices.empty() && Config::Active().empty() && !Config::HasUnsavedChanges());
    CHECK(!fs::exists(DEFAULT));
    CHECK(Config::Save());
    CHECK(ReadJson(DEFAULT)["Version"] == SaveFile::CURRENT_VERSION);
} },
{ "convert", [] {
    WriteText(DEFAULT, Fixture());
    Config::Load();
    CHECK(Noticed("notice_updated"));
    CHECK(Config::Format(Config::notices.back().message) == "Your settings were updated to a new format. A backup of your old settings was saved to GTFOHax.backup-v1.json.");
    CHECK(ReadText("GTFOHax.backup-v1.json") == Fixture());
    CHECK(ReadJson(DEFAULT) == Converted());
    CHECK(G::menuKey == (KeyBind::KeyCode)FixtureJson()["MenuKey"]["KeyCode"].get<int>());
    CHECK(ReadJson(SHARED)["MenuKey"] == FixtureJson()["MenuKey"]);
    CHECK(ReadJson(SHARED)["UnloadKey"] == FixtureJson()["UnloadKey"]);
    CHECK(!Config::HasUnsavedChanges());
    // Saving without changes keeps every value
    CHECK(Config::Save());
    CHECK(Includes(Settings(Converted()), ReadJson(DEFAULT)));

    // Restoring puts the exact file back, and converting it again uses the same backup
    Config::RestoreBackup(Config::notices.back());
    CHECK(Noticed("notice_restored") && ReadText(DEFAULT) == Fixture());
    CHECK(Config::Switch("") && Noticed("notice_updated"));
    CHECK(!fs::exists("GTFOHax.backup-v1-2.json") && ReadJson(DEFAULT) == Converted());
} },
{ "convert_v2", [] {
    // Every combination of choices has to show the same as before, at every distance
    static const char* const keys[][2] = { {"ShowBoxes", "Box"}, {"ShowHealthBar", "HealthBar"}, {"ShowSkeleton", "Skeleton"}, {"ShowName", "Name"},
        {"ShowType", "Type"}, {"ShowHealth", "Health"}, {"ShowDistance", "Distance"} };
    for (int choices = 0; choices < 128; choices++)
        for (int limit : { 0, 30, 80, 250, 500 })
            for (int range : { 50, 250, 500 })
            {
                json section = { {"RenderDistance", range}, {"SkeletonRenderDistance", limit}, {"Show", true} };
                for (int i = 0; i < 7; i++)
                    section[keys[i][0]] = (choices >> i & 1) != 0;
                json other = section;
                other["RenderDistance"] = 100;
                json doc = { {"Version", 2}, {"EnemyESP", { {"VisibleSection", section}, {"NonVisibleSection", other} }} };
                SaveFile::Convert(doc, 2);
                const json& converted = doc["EnemyESP"]["VisibleSection"];
                CHECK(doc["Version"] == SaveFile::CURRENT_VERSION && !converted.contains("ShowBoxes") && !converted.contains("SkeletonRenderDistance"));
                for (int distance = 0; distance <= (std::max)(range, 100); distance += 10)
                {
                    const bool detail = converted["DetailByDistance"];
                    const char* part = !detail || distance <= converted["NearDistance"] ? "Near" : distance <= converted["MidDistance"] ? "Mid" : "Far";
                    bool same = converted[part]["Dot"] == false;
                    for (int i = 0; i < 7; i++)
                        same &= converted[part][keys[i][1]] == ((choices >> i & 1) != 0 && (i != 2 || distance <= limit));
                    CHECK(same);
                }
            }
} },
{ "convert_v2_file", [] {
    json doc = Converted();
    const json near_ = doc["EnemyESP"]["VisibleSection"]["Near"];
    json old = FixtureJson();
    old.erase("MenuKey");
    old.erase("UnloadKey");
    old["Version"] = 2;
    WriteText(DEFAULT, old.dump());
    Config::Load();
    CHECK(Noticed("notice_updated") && ReadJson("GTFOHax.backup-v2.json") == old && ReadJson(DEFAULT) == doc);
    CHECK(ESP::enemyESP.visibleSec.nearParts.box == near_["Box"].get<bool>() && !ESP::enemyESP.visibleSec.nearParts.dot);
    // The new features are off, and the importance is the one of a new save
    CHECK(!ESP::declutter.fade && !ESP::declutter.focus && !ESP::declutter.limitLabels && !ESP::declutter.avoidOverlap);
    CHECK(ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::High && ESP::espItemsMap["Glow Stick"]->importance == ESP::Importance::Low);
} },
{ "convert_v2_damaged", [] {
    json old = Converted();
    old["Version"] = 2;
    old["EnemyESP"]["VisibleSection"] = { {"ShowBoxes", "yes"}, {"ShowSkeleton", true}, {"SkeletonRenderDistance", "far"}, {"RenderDistance", 123} };
    old["EnemyESP"]["NonVisibleSection"] = 5;
    WriteText(DEFAULT, old.dump());
    Config::Load();
    CHECK(Noticed("notice_update_failed") && ReadJson(DEFAULT) == old && ESP::enemyESP.visibleSec.renderDistance == 123);
} },
{ "declutter", [] {
    WriteText(DEFAULT, "{\"Version\": 3}"); // everything that is missing looks like it did before
    Config::Load();
    ESP::enemyESP.visibleSec.nearParts.skeleton = false;
    ESP::TurnOnDeclutter(ESP::declutter, ESP::enemyESP.visibleSec, ESP::enemyESP.nonVisibleSec);
    CHECK(ESP::enemyESP.visibleSec.detailByDistance && !ESP::enemyESP.visibleSec.nearParts.skeleton && !ESP::enemyESP.visibleSec.midParts.skeleton);
    CHECK(!ESP::declutter.focusParts.skeleton && ESP::enemyESP.nonVisibleSec.midParts.skeleton && ESP::enemyESP.nonVisibleSec.farParts.dot);
    CHECK(ESP::declutter.enemyGroups.enabled && ESP::declutter.itemGroups.enabled && ESP::declutter.enemyZones.enabled && ESP::declutter.avoidOverlap);
    ESP::declutter.enemyGroups.radius = 12.5f;
    ESP::declutter.itemGroups.minSize = 5;
    ESP::declutter.itemGroups.sameType = true;
    ESP::declutter.itemZones = { true, ESP::ZoneFilter::Area::Zone, 3, ESP::ZoneFilter::Outside::Hide, 0.5f };
    ESP::declutter.importantEnemies[4] = false;
    ESP::declutter.importantEnemies[0] = true;
    ESP::declutter.moveLabels = false;
    ESP::enemyESP.nonVisibleSec.farParts.dot = false;
    ESP::espItemsMap["KEYCARD"]->importance = ESP::Importance::Low;
    ESP::espItemsMap["Terminal"]->importance = ESP::Importance::High;
    CHECK(Config::HasUnsavedChanges() && Config::Create("New look", false));
    CHECK(Config::Switch("") && !ESP::declutter.itemZones.enabled && ESP::declutter.itemZones.area == ESP::ZoneFilter::Area::Doors);
    CHECK(ESP::declutter.importantEnemies[4] && !ESP::declutter.importantEnemies[0] && !ESP::declutter.enemyGroups.enabled && ESP::declutter.enemyGroups.radius == 8.0f);
    CHECK(!ESP::declutter.itemGroups.sameType && !ESP::declutter.avoidOverlap && ESP::declutter.moveLabels && !ESP::enemyESP.visibleSec.detailByDistance);
    CHECK(ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::High && ESP::espItemsMap["Terminal"]->importance == ESP::Importance::Normal);
    CHECK(Config::Switch("New look") && ESP::declutter.avoidOverlap && !ESP::declutter.moveLabels && !ESP::enemyESP.nonVisibleSec.farParts.dot);
    CHECK(ESP::declutter.enemyGroups.enabled && ESP::declutter.enemyGroups.radius == 12.5f && ESP::declutter.itemGroups.minSize == 5);
    CHECK(ESP::declutter.itemGroups.sameType && ESP::declutter.itemGroups.enabled);
    const ESP::ZoneFilter& zones = ESP::declutter.itemZones;
    CHECK(zones.enabled && zones.area == ESP::ZoneFilter::Area::Zone && zones.maxDoors == 3 && zones.outside == ESP::ZoneFilter::Outside::Hide && zones.opacity == 0.5f);
    CHECK(!ESP::declutter.importantEnemies[4] && ESP::declutter.importantEnemies[0]);
    CHECK(ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::Low && ESP::espItemsMap["Terminal"]->importance == ESP::Importance::High);
    // Values that don't exist
    json broken = ReadJson(SAVES / "New look.json");
    broken["WorldESP"]["KEYCARD"]["Importance"] = 3;
    broken["Declutter"]["ItemZones"]["ShownArea"] = -1;
    WriteText(SAVES / "Broken.json", broken.dump());
    CHECK(Config::Switch("Broken") && Noticed("notice_save_partly_damaged") && ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::High);
    CHECK(ESP::declutter.itemZones.area == ESP::ZoneFilter::Area::Doors && ESP::declutter.itemZones.maxDoors == 3);
} },
{ "rooms", [] {
    // 0 and 1 are in one zone, 0 -door- 1 -door- 2 -open- 3, and 0 has another way to 3. Nothing leads to 4.
    int zoneA = 0, zoneB = 0;
    const std::vector<Rooms::Room> rooms = { { &zoneA, { { 1, true }, { 3, true } } }, { &zoneA, { { 0, true }, { 2, true } } },
        { &zoneB, { { 1, true }, { 3, false } } }, { &zoneB, { { 2, false }, { 0, true }, { 99, false } } }, { &zoneB, {} } };
    const std::vector<Rooms::Location> from0 = Rooms::FindLocations(rooms, 0);
    CHECK(from0[0].doors == 0 && from0[1].doors == 1 && from0[2].doors == 1 && from0[3].doors == 1 && from0[4].doors == Rooms::Location::UNREACHABLE);
    CHECK(from0[1].known && from0[1].sameZone && !from0[2].sameZone);
    CHECK(Rooms::FindLocations(rooms, 1)[3].doors == 1 && !Rooms::FindLocations(rooms, 5)[0].known && Rooms::FindLocations({}, 0).empty());
    ESP::ZoneFilter filter;
    filter.enabled = true;
    CHECK(!filter.IsOutside(from0[2]));
    filter.area = ESP::ZoneFilter::Area::Zone;
    CHECK(filter.IsOutside(from0[2]) && !filter.IsOutside(from0[1]) && !filter.IsOutside(Rooms::Location()));
    filter.area = ESP::ZoneFilter::Area::Doors;
    CHECK(!filter.IsOutside(from0[2]) && filter.IsOutside(from0[4]));
    filter.maxDoors = 0;
    CHECK(filter.IsOutside(from0[1]) && !filter.IsOutside(from0[0]));
} },
{ "presets", [] {
    using ESP::Preset;
    WriteText(DEFAULT, Fixture());
    Config::Load();
    CHECK(Config::Save());
    const json own = ReadJson(DEFAULT);
    const ImVec4 color = ESP::espItemsMap["Ammo Pack"]->renderColor;
    const bool ammo = ESP::espItemsMap["Ammo Pack"]->enabled, keys = ESP::espItemsMap["KEYCARD"]->enabled;
    CHECK(Config::ActivePreset() == Preset::Own && own.at("Presets").empty());

    // Only what is shown changes, and that alone isn't an unsaved change that is worth a question
    Config::SwitchPreset(Preset::Combat);
    CHECK(ESP::espItemsMap["Ammo Pack"]->enabled && !ESP::espItemsMap["KEYCARD"]->enabled && ESP::declutter.focus);
    CHECK(ESP::espItemsMap["Ammo Pack"]->renderColor.x == color.x && !Config::IsPresetChanged());
    CHECK(Config::HasUnsavedChanges() && !Config::HasUnsavedChanges(true));

    // Changes stay in the preset they were made in
    ESP::declutter.maxLabels = 7;
    ESP::espItemsMap["Terminal"]->renderDistance = 123;
    CHECK(Config::IsPresetChanged() && Config::HasUnsavedChanges(true));
    Config::SwitchPreset(Preset::Loot);
    CHECK(ESP::declutter.maxLabels == 30 && ESP::espItemsMap["KEYCARD"]->enabled);
    Config::SwitchPreset(Preset::Own);
    CHECK(!ESP::declutter.focus && ESP::espItemsMap["Ammo Pack"]->enabled == ammo && ESP::espItemsMap["KEYCARD"]->enabled == keys);
    Config::SwitchPreset(Preset::Combat);
    CHECK(ESP::declutter.maxLabels == 7 && ESP::espItemsMap["Terminal"]->renderDistance == 123);

    // The user's own settings are saved the same way as without presets
    Aimbot::settings.aimFovColor.x = 0.25f;
    CHECK(Config::Save() && !Config::HasUnsavedChanges());
    json saved = ReadJson(DEFAULT);
    CHECK(saved["Presets"].size() == 1 && saved["Presets"]["Combat"]["Declutter"]["MaxLabels"] == 7 && saved["ActivePreset"] == 1);
    for (const char* key : { "WorldESP", "EnemyESP", "Declutter" })
        CHECK(saved[key] == own.at(key));

    CHECK(Config::Create("Other", true) && Config::ActivePreset() == Preset::Own);
    Config::SwitchPreset(Preset::Combat);
    CHECK(ESP::declutter.maxLabels == 30);
    CHECK(Config::Switch("") && Config::ActivePreset() == Preset::Combat && ESP::declutter.maxLabels == 7 && Aimbot::settings.aimFovColor.x == 0.25f);
    Config::ResetPreset();
    CHECK(!Config::IsPresetChanged() && ESP::declutter.maxLabels == 30 && ESP::espItemsMap["Terminal"]->renderDistance == 40);
    Config::SwitchPreset(Preset::Own);
    CHECK(Config::Save() && ReadJson(DEFAULT)["Presets"].empty());

    // Missing and invalid parts are the built-in ones
    saved["Presets"]["Combat"]["Declutter"]["MaxLabels"] = "many";
    saved["Presets"]["Combat"].erase("WorldESP");
    saved["Presets"]["Loot"] = 5;
    WriteText(SAVES / "Broken.json", saved.dump());
    CHECK(Config::Switch("Broken") && Noticed("notice_save_partly_damaged") && ESP::declutter.maxLabels == 30);
    CHECK(ESP::espItemsMap["Ammo Pack"]->enabled && !Config::IsPresetChanged());
    Config::SwitchPreset(Preset::Loot);
    CHECK(!Config::IsPresetChanged());
} },
{ "new_install", [] {
    Config::Load();
    CHECK(ESP::declutter.focus && ESP::declutter.enemyGroups.enabled && !Config::HasUnsavedChanges());
    CHECK(!ESP::worldESPToggleKey.toggledOn && !ESP::enemyESP.toggleKey.toggledOn && !fs::exists(DEFAULT));
    // A save from before keeps its look
    WriteText(SAVES / "Old.json", Fixture());
    CHECK(Config::Switch("Old") && !ESP::declutter.focus && !ESP::declutter.enemyGroups.enabled);
} },
{ "backup_not_overwritten", [] {
    WriteText(DEFAULT, Fixture());
    WriteText("GTFOHax.backup-v1.json", "something else");
    Config::Load();
    CHECK(ReadText("GTFOHax.backup-v1.json") == "something else");
    CHECK(ReadText("GTFOHax.backup-v1-2.json") == Fixture());
    CHECK(Config::notices.back().message.args.at(0) == "GTFOHax.backup-v1-2.json");
} },
{ "backup_fails", [] { // run.py made the folder read-only
    Config::Load();
    CHECK(Noticed("notice_update_failed") && Config::notices.size() == 1);
    CHECK(ReadText(DEFAULT) == Fixture() && !fs::exists("GTFOHax.backup-v1.json"));
    CHECK(Player::speedMulti == FixtureJson()["SpeedMulti"].get<float>());
    CHECK(G::menuKey == (KeyBind::KeyCode)FixtureJson()["MenuKey"]["KeyCode"].get<int>());
    CHECK(!Config::Save() && Noticed("notice_save_failed") && ReadText(DEFAULT) == Fixture());
} },
{ "read_only_old", [] {
    WriteText(DEFAULT, Fixture());
    SetReadOnly(DEFAULT, true);
    Config::Load();
    CHECK(Noticed("notice_update_failed") && ReadText(DEFAULT) == Fixture());
    CHECK(Player::speedMulti == FixtureJson()["SpeedMulti"].get<float>());
    CHECK(!Config::Save() && ReadText(DEFAULT) == Fixture());
    SetReadOnly(DEFAULT, false);
    CHECK(Config::Save() && Includes(Settings(Converted()), ReadJson(DEFAULT)));
    CHECK(ReadText("GTFOHax.backup-v1.json") == Fixture());
} },
{ "damaged", [] {
    const std::string text = Fixture().substr(0, 3000); // cut off, like after a crash
    WriteText(DEFAULT, text);
    Config::Load();
    CHECK(Noticed("notice_save_damaged") && ReadText(DEFAULT) == text);
    CHECK(!Config::HasUnsavedChanges());
    CHECK(Config::Save() && ReadText("GTFOHax.damaged.json") == text);
    CHECK(ReadJson(DEFAULT)["Version"] == SaveFile::CURRENT_VERSION);
} },
{ "not_an_object", [] {
    for (const char* text : { "", "[]", "null", "{\"Version\": \"2\"}", "{\"Version\": 0}" })
    {
        WriteText(DEFAULT, text);
        CHECK(SaveFile::Read(DEFAULT).status == SaveFile::Status::Damaged);
    }
} },
{ "wrong_type_old", [] {
    json doc = FixtureJson();
    doc["SpeedMulti"] = "fast";
    doc["EnemyESP"]["VisibleSection"]["BoxesColor"]["X"] = nullptr;
    doc["WorldESP"]["Terminal"] = 5;
    doc["GodmodeToggleKey"]["KeyCode"] = 300;
    const std::string text = doc.dump();
    WriteText(DEFAULT, text);
    Config::Load();
    CHECK(Noticed("notice_update_failed") && ReadText(DEFAULT) == text);
    // Everything else is loaded, including what comes after the invalid values
    CHECK(Player::speedMulti == 1.5f && !ESP::espItemsMap["Terminal"]->enabled);
    CHECK(!Player::godmodeToggleKey.isSet());
    CHECK(ESP::enemyESP.visibleSec.renderDistance == doc["EnemyESP"]["VisibleSection"]["RenderDistance"].get<int>());
    CHECK(Aimbot::settings.aimFov == doc["EnemyAimbot"]["AimFOV"].get<float>());
    CHECK(Config::Save() && ReadText("GTFOHax.backup-v1.json") == text);
} },
{ "wrong_type_current", [] {
    json doc = Converted();
    doc["EnemyAimbot"]["Priority"] = 7;
    WriteText(DEFAULT, doc.dump());
    Config::Load();
    CHECK(Noticed("notice_save_partly_damaged") && ReadJson(DEFAULT) == doc);
    CHECK(Aimbot::settings.priority == Aimbot::FOV && Player::speedMulti == doc["SpeedMulti"].get<float>());
    CHECK(Config::Save() && ReadJson("GTFOHax.damaged.json") == doc);
} },
{ "newer", [] {
    json doc = Converted();
    doc["Version"] = SaveFile::CURRENT_VERSION + 1;
    WriteText(DEFAULT, doc.dump());
    Config::Load();
    CHECK(Noticed("notice_save_newer") && Player::speedMulti == 1.5f);
    CHECK(!Config::Save() && Noticed("notice_save_newer") && ReadJson(DEFAULT) == doc);
    CHECK(Config::Create("Mine", false) && Config::Active() == "Mine");
    CHECK(!Config::Switch("") && Config::Active() == "Mine");
} },
{ "newer_shared", [] {
    json doc = { {"Version", SaveFile::CURRENT_VERSION + 1}, {"MenuKey", { {"KeyCode", (int)KeyBind::F5} }}, {"New", 1} };
    WriteText(SHARED, doc.dump());
    Config::Load();
    CHECK(G::menuKey == KeyBind::F5);
    G::menuKey.setKeyCode(KeyBind::F6);
    Config::UpdateInput();
    CHECK(ReadJson(SHARED) == doc);
} },
{ "damaged_shared", [] {
    WriteText(SHARED, "{");
    Config::Load();
    CHECK(G::menuKey == KeyBind::INSERT && ReadText("GTFOHax-shared.damaged.json") == "{");
} },
{ "saves", [] {
    WriteText(DEFAULT, Fixture());
    Config::Load();
    const std::string chinese = "\xE6\xBD\x9C\xE8\xA1\x8C"; // stealth
    const float speed = Player::speedMulti;
    CHECK(Config::Create("Loot", true) && Player::speedMulti == 1.5f);
    CHECK(Config::Create(chinese, false));
    CHECK(Config::List() == std::vector<std::string>({ "Loot", chinese }));
    Player::speedMulti = 4.0f;
    Player::godmodeToggleKey.toggledOn = !Player::godmodeToggleKey.toggledOn;
    CHECK(Config::HasUnsavedChanges() && Config::HasUnsavedChanges(true));
    CHECK(Config::Save() && !Config::HasUnsavedChanges());
    Player::godmodeToggleKey.toggledOn = !Player::godmodeToggleKey.toggledOn;
    CHECK(Config::HasUnsavedChanges() && !Config::HasUnsavedChanges(true));

    // Nothing leaks from one save into the next, and shared settings stay
    const KeyBind menuKey = G::menuKey;
    CHECK(Config::Switch("") && Player::speedMulti == speed);
    CHECK(Config::Switch("Loot") && Player::speedMulti == 1.5f && G::menuKey == menuKey);
    CHECK(Config::Switch(chinese) && Player::speedMulti == 4.0f && G::menuKey == menuKey);
    Config::UpdateInput();
    CHECK(ReadJson(SHARED)["LastSave"] == chinese);

    CHECK(Config::Duplicate("Loot", "Loot 2") && Config::Active() == chinese);
    CHECK(Config::SuggestName("Loot") == "Loot 3");
    CHECK(!Config::Duplicate("Loot", "loot 2"));
    CHECK(Config::Rename("Loot 2", "LOOT 2") && Config::Rename("LOOT 2", "Other"));
    CHECK(!Config::Rename("Other", "loot") && !Config::Rename("Other", "default"));
    CHECK(Config::Rename(chinese, "Stealth") && Config::Active() == "Stealth");
    CHECK(Config::Delete("Other") && Config::Active() == "Stealth");
    CHECK(Config::Delete("Stealth") && Config::Active().empty() && Player::speedMulti == speed);
    CHECK(!Config::Delete("") && !Config::Rename("", "x"));
    CHECK(Config::List() == std::vector<std::string>({ "Loot" }));
} },
{ "last_save", [] {
    WriteText(SAVES / "Loot.json", Fixture());
    WriteText(SHARED, json({ {"Version", 2}, {"LastSave", "Loot"}, {"MenuKey", { {"KeyCode", (int)KeyBind::F5} }} }).dump());
    Config::Load();
    CHECK(Config::Active() == "Loot" && Noticed("notice_updated"));
    CHECK(Config::Format(Config::notices.back().message).find("GTFOHax-saves\\Loot.backup-v1.json") != std::string::npos);
    CHECK(Config::List() == std::vector<std::string>({ "Loot" })); // not the backup
    CHECK(G::menuKey == KeyBind::F5); // the key in the old save doesn't count
} },
{ "last_save_gone", [] {
    WriteText(DEFAULT, Converted().dump());
    WriteText(SHARED, json({ {"Version", 2}, {"LastSave", "Loot"} }).dump());
    Config::Load();
    CHECK(Config::Active().empty() && Config::notices.empty() && Player::speedMulti == FixtureJson()["SpeedMulti"].get<float>());
} },
{ "last_save_outside", [] {
    WriteText(SHARED, json({ {"Version", 2}, {"LastSave", "..\\secret"} }).dump());
    WriteText("secret.json", Fixture());
    Config::Load();
    CHECK(Config::Active().empty() && ReadText("secret.json") == Fixture());
} },
{ "unlisted_items", [] {
    json doc = Converted();
    doc["WorldESP"]["SOMETHING_NEW"] = { {"Enabled", true}, {"RenderDistance", 77} };
    WriteText(DEFAULT, doc.dump());
    Config::Load();
    CHECK(ESP::espItemsMap.at("SOMETHING_NEW")->enabled && ESP::espItemsMap.at("SOMETHING_NEW")->renderDistance == 77);
    ESP::WorldESPItem* terminal = ESP::espItemsMap["Terminal"];
    CHECK(Config::Create("Empty", true));
    CHECK(!ESP::espItemsMap.contains("SOMETHING_NEW") && ESP::espItemsMap["Terminal"] == terminal);
} },
{ "names", [] {
    for (const char* name : { "Loot", "v1.24", "a b", "COM", "COM10", "console", "\xE6\xBD\x9C", "backup-v1" })
        CHECK(SaveFile::IsValidName(name));
    for (const char* name : { "", " ", " a", "a ", "a.", "a/b", "a\\b", "..", "a:b", "a*", "a?", "a\"", "a<", "a|", "a\tb", "con", "NUL.txt", "Com1",
        "LPT9.x.y", "COM\xC2\xB9", "x.backup-v1", "x.BACKUP-v12-3", "x.damaged", "x.damaged-2",
        "1234567890123456789012345678901234567890123456789012345678901" })
        CHECK(!SaveFile::IsValidName(name));
} },
{ "save_loop", [] { // run.py kills this one
    Config::Load();
    for (int i = 0;; i++)
    {
        Player::speedMulti = 1.0f + (i % 100);
        Config::Save();
    }
} },
};

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        for (const auto& [name, test] : tests)
            std::cout << name << "\n";
        return 0;
    }
    ESP::Init();
    tests.at(argv[1])();
    return failures ? 1 : 0;
}
