#include "pch-il2cpp.h"
#include "savefile.h"
#include <windows.h>
#include <algorithm>
#include <array>
#include <climits>
#include <cstring>
#include <regex>
#include <stdexcept>
#include "helpers.h"

using json = nlohmann::json;
namespace fs = std::filesystem;

namespace SaveFile
{
    namespace
    {
        constexpr size_t MAX_NAME_LENGTH = 60; // in UTF-16 units, leaves room for the folder and ".backup-v1-2.json"

        std::wstring Widen(const std::string& utf8)
        {
            if (utf8.empty())
                return L"";
            int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), nullptr, 0);
            std::wstring wide(size, L'\0');
            MultiByteToWideChar(CP_UTF8, 0, utf8.data(), (int)utf8.size(), wide.data(), size);
            return wide;
        }

        std::string Narrow(const std::wstring& wide)
        {
            if (wide.empty())
                return "";
            int size = WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(), nullptr, 0, nullptr, nullptr);
            std::string utf8(size, '\0');
            WideCharToMultiByte(CP_UTF8, 0, wide.data(), (int)wide.size(), utf8.data(), size, nullptr, nullptr);
            return utf8;
        }

        void LogFailure(const std::string& action, const fs::path& path, DWORD error)
        {
            il2cppi_log_write("Failed to " + action + " " + ToUtf8(path) + " (Windows error " + std::to_string(error) + ")");
        }

        // Returns ERROR_SUCCESS or why it failed
        DWORD ReadBytes(const fs::path& path, std::string& bytes)
        {
            bytes.clear();
            HANDLE file = CreateFileW(path.wstring().c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file == INVALID_HANDLE_VALUE)
                return GetLastError();

            DWORD error = ERROR_SUCCESS;
            char buffer[16384];
            for (;;)
            {
                DWORD count = 0;
                if (!ReadFile(file, buffer, sizeof(buffer), &count, NULL))
                {
                    error = GetLastError();
                    break;
                }
                if (count == 0)
                    break;
                bytes.append(buffer, count);
            }
            CloseHandle(file);
            return error;
        }

        // Backups are "<name>.backup-v1.json", "<name>.backup-v1-2.json", "<name>.damaged.json" and so on
        bool LooksLikeBackup(const std::string& name)
        {
            static const std::regex pattern(R"(.*\.(backup-v\d+|damaged)(-\d+)?)", std::regex::icase);
            return std::regex_match(name, pattern);
        }

        // Version 2 has a version number, and the menu and unload keys moved to the file all saves share
        void ConvertV1(json& doc)
        {
            doc.erase("MenuKey");
            doc.erase("UnloadKey");
        }

        // Version 3 has separate choices of what to show of near, mid and far enemies. What was shown before is
        // chosen for all of them, except for the skeletons that were too far away.
        void ConvertV2(json& doc)
        {
            auto esp = doc.find("EnemyESP");
            if (esp == doc.end() || !esp->is_object())
                return;

            // A limb can be drawn with the settings of the other section, so its enemy can be as far away as either allows
            double renderDistance = 0.0;
            for (const char* name : { "VisibleSection", "NonVisibleSection" })
            {
                json distance = 250;
                if (esp->contains(name) && (*esp)[name].is_object())
                    distance = (*esp)[name].value("RenderDistance", distance);
                renderDistance = (std::max)(renderDistance, distance.is_number() ? distance.get<double>() : 250.0);
            }

            for (const char* name : { "VisibleSection", "NonVisibleSection" })
            {
                auto section = esp->find(name);
                if (section == esp->end() || !section->is_object())
                    continue;

                json parts = { {"Dot", false} };
                for (const auto& [oldKey, newKey] : { std::pair("ShowBoxes", "Box"), std::pair("ShowHealthBar", "HealthBar"), std::pair("ShowSkeleton", "Skeleton"),
                         std::pair("ShowName", "Name"), std::pair("ShowType", "Type"), std::pair("ShowHealth", "Health"), std::pair("ShowDistance", "Distance") })
                {
                    parts[newKey] = section->value(oldKey, json(true));
                    section->erase(oldKey);
                }
                const json limit = section->value("SkeletonRenderDistance", json(250));
                section->erase("SkeletonRenderDistance");

                (*section)["Near"] = parts;
                const bool limited = parts["Skeleton"] == true && (!limit.is_number() || limit.get<double>() < renderDistance);
                if (limited)
                {
                    parts["Skeleton"] = false;
                    (*section)["NearDistance"] = limit;
                    (*section)["MidDistance"] = limit;
                }
                (*section)["DetailByDistance"] = limited;
                (*section)["Mid"] = parts;
                (*section)["Far"] = parts;
            }
        }

        // Entry N converts version N + 1 to the next one
        constexpr std::array<void (*)(json&), CURRENT_VERSION - 1> steps = { ConvertV1, ConvertV2 };
    }

    fs::path ToPath(const std::string& utf8)
    {
        return fs::path(Widen(utf8));
    }

    std::string ToUtf8(const fs::path& path)
    {
        return Narrow(path.wstring());
    }

    Contents Read(const fs::path& path)
    {
        Contents contents;
        DWORD error = ReadBytes(path, contents.bytes);
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return contents;
        if (error != ERROR_SUCCESS)
        {
            LogFailure("read", path, error);
            contents.status = Status::Unreadable;
            return contents;
        }

        contents.status = Status::Damaged;
        try
        {
            contents.doc = json::parse(contents.bytes);
            if (!contents.doc.is_object())
                throw std::runtime_error("it is not a JSON object");

            contents.version = 1;
            if (auto it = contents.doc.find("Version"); it != contents.doc.end())
            {
                if (!it->is_number_integer() || it->get<int64_t>() < 1)
                    throw std::runtime_error("its version number is invalid");
                contents.version = (int)(std::min<int64_t>)(it->get<int64_t>(), INT_MAX);
            }
            contents.status = contents.version > CURRENT_VERSION ? Status::Newer : Status::Ok;
            if (contents.status == Status::Newer)
                il2cppi_log_write(ToUtf8(path) + " has version " + std::to_string(contents.version) + ", but this version of the mod only knows versions up to " + std::to_string(CURRENT_VERSION));
        }
        catch (const std::exception& e)
        {
            il2cppi_log_write("Can't use " + ToUtf8(path) + ": " + e.what());
        }
        return contents;
    }

    void Convert(json& doc, int version)
    {
        for (; version < CURRENT_VERSION; version++)
            steps.at(version - 1)(doc);
        doc["Version"] = CURRENT_VERSION;
    }

    bool WriteBytes(const fs::path& path, const std::string& bytes, bool replace)
    {
        // Moving over a read-only file may or may not work, but the user doesn't want it changed
        DWORD attributes = GetFileAttributesW(path.wstring().c_str());
        if (attributes != INVALID_FILE_ATTRIBUTES && (!replace || (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY))))
        {
            LogFailure("write", path, replace ? ERROR_ACCESS_DENIED : ERROR_ALREADY_EXISTS);
            return false;
        }

        fs::path temp = path;
        temp += L".tmp";
        HANDLE file = CreateFileW(temp.wstring().c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (file == INVALID_HANDLE_VALUE)
        {
            LogFailure("create", temp, GetLastError());
            return false;
        }

        DWORD error = ERROR_SUCCESS;
        DWORD written = 0;
        if (!WriteFile(file, bytes.data(), (DWORD)bytes.size(), &written, NULL) || !FlushFileBuffers(file))
            error = GetLastError();
        else if (written != bytes.size())
            error = ERROR_DISK_FULL;
        CloseHandle(file);

        if (error == ERROR_SUCCESS && !MoveFileExW(temp.wstring().c_str(), path.wstring().c_str(), MOVEFILE_WRITE_THROUGH | (replace ? MOVEFILE_REPLACE_EXISTING : 0)))
            error = GetLastError();
        if (error != ERROR_SUCCESS)
        {
            LogFailure("write", path, error);
            DeleteFileW(temp.wstring().c_str());
            return false;
        }
        return true;
    }

    bool Write(const fs::path& path, const json& doc)
    {
        try
        {
            return WriteBytes(path, doc.dump(4) + "\n", true);
        }
        catch (const std::exception& e)
        {
            il2cppi_log_write("Failed to write " + ToUtf8(path) + ": " + e.what());
            return false;
        }
    }

    std::string OldVersionKind(int version)
    {
        return "backup-v" + std::to_string(version);
    }

    fs::path Backup(const fs::path& path, const std::string& bytes, const std::string& kind)
    {
        for (int i = 1; i <= 100; i++)
        {
            fs::path backup = path.parent_path() / path.stem();
            backup += L"." + Widen(kind) + (i > 1 ? L"-" + std::to_wstring(i) : L"") + L".json";

            std::string existing;
            DWORD error = ReadBytes(backup, existing);
            if (error == ERROR_SUCCESS && existing == bytes)
                return backup;
            if (error == ERROR_FILE_NOT_FOUND)
                return WriteBytes(backup, bytes, false) ? backup : fs::path();
            // Anything else that has this name stays as it is
        }
        il2cppi_log_write("There are too many backups of " + ToUtf8(path));
        return {};
    }

    std::string CleanName(const std::string& name)
    {
        size_t start = name.find_first_not_of(' ');
        if (start == std::string::npos)
            return "";
        size_t end = name.find_last_not_of(" .");
        return end == std::string::npos || end < start ? "" : name.substr(start, end - start + 1);
    }

    bool IsValidName(const std::string& name)
    {
        if (name.empty() || name != CleanName(name) || Widen(name).size() > MAX_NAME_LENGTH || LooksLikeBackup(name))
            return false;
        if (std::any_of(name.begin(), name.end(), [](unsigned char c) { return c < 32 || c == 127 || strchr("<>:\"/\\|?*", c); }))
            return false;

        // Windows reserves these even with an extension. The bytes are superscript 1 to 3, which count as digits.
        std::string device = CleanName(name.substr(0, name.find('.')));
        static const std::regex reserved("CON|PRN|AUX|NUL|CONIN\\$|CONOUT\\$|(COM|LPT)([0-9]|\xC2\xB9|\xC2\xB2|\xC2\xB3)", std::regex::icase);
        return !std::regex_match(device, reserved);
    }

    bool SameName(const std::string& a, const std::string& b)
    {
        std::wstring wideA = Widen(a), wideB = Widen(b);
        return CompareStringOrdinal(wideA.c_str(), (int)wideA.size(), wideB.c_str(), (int)wideB.size(), TRUE) == CSTR_EQUAL;
    }

    std::vector<std::string> ListNames(const fs::path& dir)
    {
        std::vector<std::string> names;
        std::error_code error;
        for (fs::directory_iterator it(dir, error), end; !error && it != end; it.increment(error))
        {
            std::error_code typeError;
            if (!it->is_regular_file(typeError) || !SameName(ToUtf8(it->path().extension()), ".json"))
                continue;
            std::string name = ToUtf8(it->path().stem());
            if (!LooksLikeBackup(name))
                names.push_back(name);
        }
        std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
            std::wstring wideA = Widen(a), wideB = Widen(b);
            return CompareStringOrdinal(wideA.c_str(), (int)wideA.size(), wideB.c_str(), (int)wideB.size(), TRUE) == CSTR_LESS_THAN;
        });
        return names;
    }
}
