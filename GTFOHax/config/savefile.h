#pragma once
#include <filesystem>
#include <string>
#include <vector>
#include <nlohmann/json.hpp>

// Everything about save files that doesn't depend on which settings exist: names, safe reading and writing,
// backups, and converting old formats.
namespace SaveFile
{
    // A save without a version number is version 1
    constexpr int CURRENT_VERSION = 3;

    enum class Status
    {
        Ok,
        Missing,
        Unreadable, // couldn't be opened or read
        Damaged,    // not JSON, or not a save
        Newer,      // made by a newer version of the mod
    };

    struct Contents
    {
        Status status = Status::Missing;
        int version = 0;
        std::string bytes; // exactly what is on disk
        nlohmann::json doc;
    };

    // Doesn't throw. Everything but Ok and Missing is logged.
    Contents Read(const std::filesystem::path& path);

    // Converts doc to CURRENT_VERSION one version at a time. Throws if it can't.
    void Convert(nlohmann::json& doc, int version);

    // Replaces the file in one step, so it always holds either the old or the new contents.
    // Returns false and leaves the file alone if anything fails, after logging why.
    bool Write(const std::filesystem::path& path, const nlohmann::json& doc);

    // Same, with the exact bytes, and only if the file doesn't exist yet when replace is false
    bool WriteBytes(const std::filesystem::path& path, const std::string& bytes, bool replace);

    // Keeps bytes next to path as "<name>.<kind>.json", or "<name>.<kind>-2.json" and so on if that already
    // holds something else. Returns the backup's path, or an empty one if it failed.
    std::filesystem::path Backup(const std::filesystem::path& path, const std::string& bytes, const std::string& kind);

    // The backup kind for a file that is about to be replaced
    std::string OldVersionKind(int version);
    constexpr const char* DAMAGED_KIND = "damaged";

    // Removes spaces around the name and the dots Windows would drop from its end
    std::string CleanName(const std::string& name);

    // Whether name works as a Windows file name and can't be mistaken for a backup
    bool IsValidName(const std::string& name);

    // Compares the way Windows compares file names
    bool SameName(const std::string& a, const std::string& b);

    // The names of the saves in dir, sorted, without backups
    std::vector<std::string> ListNames(const std::filesystem::path& dir);

    // Names are UTF-8
    std::filesystem::path ToPath(const std::string& utf8);
    std::string ToUtf8(const std::filesystem::path& path);
}
