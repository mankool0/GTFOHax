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
{ "declutter", [] {
    WriteText(DEFAULT, Fixture()); // the new features are off, so everything looks like it did before
    Config::Load();
    CHECK(!ESP::declutter.itemDots && !ESP::declutter.aimDetails && ESP::declutter.overlap == ESP::Overlap::Normal && ESP::declutter.outOfReach == ESP::OutOfReach::Normal);
    CHECK(ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::High && ESP::espItemsMap["Glow Stick"]->importance == ESP::Importance::Low);
    CHECK(ESP::espItemsMap["Terminal"]->importance == ESP::Importance::Normal);
    ESP::declutter = { true, 80, ESP::Overlap::MoveApart, ESP::OutOfReach::Hidden, true };
    ESP::espItemsMap["KEYCARD"]->importance = ESP::Importance::Low;
    CHECK(Config::HasUnsavedChanges() && Config::Create("New look", false));
    CHECK(Config::Switch("") && !ESP::declutter.itemDots && !ESP::declutter.aimDetails && ESP::declutter.itemDotDistance == 60);
    CHECK(ESP::declutter.overlap == ESP::Overlap::Normal && ESP::declutter.outOfReach == ESP::OutOfReach::Normal);
    CHECK(ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::High);
    CHECK(Config::Switch("New look") && ESP::declutter.itemDots && ESP::declutter.aimDetails && ESP::declutter.itemDotDistance == 80);
    CHECK(ESP::declutter.overlap == ESP::Overlap::MoveApart && ESP::declutter.outOfReach == ESP::OutOfReach::Hidden);
    CHECK(ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::Low);
    // Values that don't exist
    json broken = ReadJson(SAVES / "New look.json");
    broken["WorldESP"]["KEYCARD"]["Importance"] = 3;
    broken["Declutter"]["OutOfReach"] = -1;
    broken["Declutter"]["Overlap"] = 3;
    WriteText(SAVES / "Broken.json", broken.dump());
    CHECK(Config::Switch("Broken") && Noticed("notice_save_partly_damaged") && ESP::espItemsMap["KEYCARD"]->importance == ESP::Importance::High);
    CHECK(ESP::declutter.outOfReach == ESP::OutOfReach::Normal && ESP::declutter.overlap == ESP::Overlap::Normal && ESP::declutter.itemDotDistance == 80);
} },
{ "enemy_parts", [] {
    // Each one is still stored where the released versions had it
    json doc = FixtureJson();
    json& section = doc["EnemyESP"]["NonVisibleSection"];
    using Section = ESP::AgentESPSection;
    const std::pair<const char*, ESP::EnemyPart Section::*> parts[] = { {"ShowBoxes", &Section::box}, {"ShowHealthBar", &Section::healthBar},
        {"ShowSkeleton", &Section::skeleton}, {"ShowName", &Section::name}, {"ShowType", &Section::type}, {"ShowHealth", &Section::health},
        {"ShowDistance", &Section::distance} };
    for (const auto& [key, unused] : parts)
    {
        CHECK(section.contains(key));
        section[key] = false;
    }
    CHECK(section.contains("SkeletonRenderDistance"));
    section["SkeletonRenderDistance"] = 33;
    for (const auto& [key, part] : parts)
    {
        section[key] = true;
        WriteText(SAVES / (std::string(key) + ".json"), doc.dump());
        section[key] = false;
    }
    Config::Load();
    for (const auto& [key, part] : parts)
    {
        CHECK(Config::Switch(key));
        for (const auto& [otherKey, other] : parts)
        {
            // Only the skeleton had a distance of its own
            const ESP::EnemyPart& loaded = ESP::enemyESP.nonVisibleSec.*other;
            CHECK(loaded.enabled == (part == other) && loaded.maxDistance == (other == &Section::skeleton ? 33 : ESP::EnemyPart::NO_LIMIT));
        }
    }
    // Each one keeps its own distance
    int distance = 10;
    for (const auto& [key, part] : parts)
        (ESP::enemyESP.visibleSec.*part).maxDistance = distance++;
    CHECK(Config::Create("Distances", false) && Config::Switch("ShowName") && Config::Switch("Distances"));
    distance = 10;
    for (const auto& [key, part] : parts)
        CHECK((ESP::enemyESP.visibleSec.*part).maxDistance == distance++);
    const ESP::EnemyPart& box = ESP::enemyESP.visibleSec.box;
    CHECK(box.IsShownAt(10.0f) && !box.IsShownAt(10.5f) && ESP::EnemyPart().IsShownAt(900.0f));
} },
{ "rooms", [] {
    // 0 -blocked- 1 - 2 - 3, and 0 has another way to 3. 4 is behind a blocked door, and nothing leads to 5.
    std::vector<Rooms::Room> rooms = { { { { 1, true }, { 3, false } } }, { { { 0, true }, { 2, false } } },
        { { { 1, false }, { 3, false } } }, { { { 2, false }, { 0, false }, { 4, true }, { 99, false } } }, { { { 3, true } } }, {} };
    auto reachable = [&](int start) {
        std::string result;
        for (const Rooms::Location& location : Rooms::FindLocations(rooms, start))
            result += !location.known ? '?' : location.reachable ? '1' : '0';
        return result;
    };
    CHECK(reachable(0) == "111100" && reachable(4) == "000010" && reachable(5) == "000001" && reachable(6) == "??????");
    rooms[3].exits[2].blocked = rooms[4].exits[0].blocked = false; // the door is opened
    CHECK(reachable(0) == "111110" && Rooms::FindLocations({}, 0).empty());
} },
{ "reveal_key", [] {
    Config::Load();
    ESP::revealKey.setKeyCode(KeyBind::KeyCode::F9);
    CHECK(Config::Save() && Config::Create("Other", true) && !ESP::revealKey.isSet());
    CHECK(Config::Switch("") && ESP::revealKey == KeyBind::KeyCode::F9 && !ESP::revealAll);
} },
{ "new_install", [] {
    Config::Load();
    CHECK(ESP::declutter.itemDots && ESP::declutter.aimDetails && ESP::declutter.overlap == ESP::Overlap::Combine && ESP::declutter.outOfReach == ESP::OutOfReach::Dimmed && !Config::HasUnsavedChanges());
    CHECK(ESP::enemyESP.visibleSec.box.maxDistance == 25 && ESP::enemyESP.nonVisibleSec.skeleton.maxDistance == 60 && ESP::enemyESP.visibleSec.name.maxDistance == ESP::EnemyPart::NO_LIMIT);
    CHECK(!ESP::worldESPToggleKey.toggledOn && !ESP::enemyESP.toggleKey.toggledOn && !fs::exists(DEFAULT));
    // A save from before keeps its look
    WriteText(SAVES / "Old.json", Fixture());
    CHECK(Config::Switch("Old") && ESP::declutter.overlap == ESP::Overlap::Normal && ESP::declutter.outOfReach == ESP::OutOfReach::Normal);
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
