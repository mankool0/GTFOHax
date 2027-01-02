#include "terminals.h"
#include "esp.h"
#include "globals.h"
#include "helpers.h"
#include "i18n/i18n.h"
#include "menu_style.h"
#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Terminals
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        using State = app::TERM_State__Enum;

        constexpr size_t MAX_COMMAND_LENGTH = 50; // the game cuts off the rest
        constexpr size_t MAX_LINES = 1000;
        constexpr auto REFRESH_TIME = std::chrono::milliseconds(250);

        enum class Status
        {
            Ready,
            Locked,
            InUse,
            Busy,
        };

        struct Entry
        {
            app::LG_ComputerTerminal* terminal; // only for the main thread
            uint32_t id;
            int zone;
            std::string name;
            std::string zoneName;
            Status status;
            std::string user;
        };

        struct Part
        {
            int column; // 0 is right after the part before
            std::string text;
            bool warning;
        };
        using Line = std::vector<Part>;

        // Lists and tables are made for a font with characters of the same width, which the menu's font may not be. They
        // use several spaces or <pos=25%>. Terminals use other tags of TextMeshPro too, but only orange matters here.
        Line ReadLine(const std::string& raw)
        {
            constexpr int SCREEN_WIDTH = 80; // in characters
            Line line;
            int column = 0, spaces = 0;
            bool warning = false;
            for (size_t i = 0; i < raw.size(); i++)
            {
                const size_t end = raw[i] == '<' ? raw.find('>', i) : std::string::npos;
                if (end != std::string::npos)
                {
                    if (raw.compare(i, 5, "<pos=") == 0)
                    {
                        column = std::atoi(raw.c_str() + i + 5) * SCREEN_WIDTH / 100;
                        spaces = 2;
                    }
                    else if (raw.compare(i, 7, "<color=") == 0 || raw.compare(i, 8, "</color>") == 0)
                        warning = raw.compare(i, 14, "<color=orange>") == 0;
                    i = end;
                    continue;
                }
                if (raw[i] == ' ')
                    spaces++;
                else
                {
                    if (line.empty() || spaces > 1)
                        line.push_back({ column, "", warning });
                    else if (line.back().warning != warning)
                        line.push_back({ 0, "", warning });
                    if (spaces == 1)
                        line.back().text += ' ';
                    line.back().text += raw[i];
                    spaces = 0;
                }
                column++;
            }
            return line;
        }

        // The main thread fills these, and the menu is drawn on another one
        std::mutex mtx;
        std::vector<Entry> entries;
        std::vector<Line> output; // of the selected terminal
        Line waitingLine; // the one with a progress bar
        std::optional<uint32_t> selected;
        bool canStop = false; // the selected terminal repeats our ping until somebody stops it
        Clock::time_point lastDrawn;

        // Terminals that got a command from us and are still working on it. Only for the main thread, like the rest.
        struct Running
        {
            uint32_t id;
            app::LG_ComputerTerminal* terminal;
            Clock::time_point lastBusy;
            Clock::time_point lastRequest;
        };
        std::vector<Running> running;

        bool IsUsable(app::LG_ComputerTerminal* terminal)
        {
            return ESP::IsUnityObjectAlive(terminal) && terminal->fields.m_command;
        }

        template <typename F>
        void VisitTerminals(F visit)
        {
            const auto* type = *app::LG_ComputerTerminalManager__TypeInfo;
            const auto* manager = type && type->static_fields ? type->static_fields->Current : nullptr;
            const auto* terminals = manager ? manager->fields.m_terminals : nullptr;
            const auto* list = terminals ? terminals->fields.entries : nullptr;
            for (int i = 0; list && i < terminals->fields.count; i++)
                if (const auto& entry = list->vector[i]; entry.hashCode >= 0)
                    visit(entry.key, entry.value);
        }

        app::LG_ComputerTerminal* FindTerminal(uint32_t id)
        {
            app::LG_ComputerTerminal* found = nullptr;
            VisitTerminals([&](uint32_t key, app::LG_ComputerTerminal* terminal) {
                if (key == id && IsUsable(terminal))
                    found = terminal;
            });
            return found;
        }

        app::PlayerAgent* GetUser(const app::LG_ComputerTerminal* terminal)
        {
            for (app::PlayerAgent* user : { terminal->fields.m_localInteractionSource, terminal->fields.m_syncedInteractionSource })
                if (ESP::IsUnityObjectAlive(user))
                    return user;
            return nullptr;
        }

        Status GetStatus(const app::LG_ComputerTerminal* terminal)
        {
            if (terminal->fields._IsPasswordProtected_k__BackingField)
                return Status::Locked;
            if (GetUser(terminal))
                return Status::InUse;
            switch (terminal->fields._CurrentStateName_k__BackingField)
            {
            case State::Sleeping:
            case State::Awake:
            case State::PlayerInteracting: // whoever it was is gone
                return Status::Ready;
            default:
                return Status::Busy;
            }
        }

        bool IsPrinting(const app::LG_ComputerTerminal* terminal)
        {
            const auto& command = terminal->fields.m_command->fields;
            return command.m_outputQueue->fields._size > 0 || command.m_isInWaitingLoop || command.OnEndOfQueue;
        }

        const app::LG_TERM_Ping* GetPing(const app::LG_ComputerTerminal* terminal)
        {
            if (terminal->fields._CurrentStateName_k__BackingField != State::Ping)
                return nullptr;
            return reinterpret_cast<const app::LG_TERM_Ping*>(terminal->fields._.m_currentState);
        }

        auto FindRunning(uint32_t id)
        {
            return std::find_if(running.begin(), running.end(), [id](const Running& command) { return command.id == id; });
        }

        void Send(uint32_t id, const std::string& text)
        {
            app::LG_ComputerTerminal* terminal = FindTerminal(id);
            if (!terminal || GetStatus(terminal) != Status::Ready)
                return;

            auto* interpreter = terminal->fields.m_command;
            auto* input = reinterpret_cast<app::String*>(il2cpp_string_new(text.c_str()));
            // It has no use here, and would throw out somebody who only just sat down at the terminal
            app::TERM_Command__Enum command = app::TERM_Command__Enum::None;
            app::String *param1 = nullptr, *param2 = nullptr;
            if (app::LG_ComputerTerminalCommandInterpreter_TryGetCommand(interpreter, input, &command, &param1, &param2, nullptr)
                && command == app::TERM_Command__Enum::Exit)
                return;

            // The same as when a player comes close. Terminals that sleep don't work on commands, for the host neither.
            if (terminal->fields._CurrentStateName_k__BackingField != State::Awake)
                app::LG_ComputerTerminal_ChangeState(terminal, State::Awake, nullptr);
            app::LG_ComputerTerminalCommandInterpreter_EvaluateInput(interpreter, input, nullptr);

            const auto now = Clock::now();
            if (const auto known = FindRunning(id); known != running.end())
                running.erase(known);
            running.push_back({ id, terminal, now, now });
        }

        void Stop(uint32_t id)
        {
            app::LG_ComputerTerminal* terminal = FindTerminal(id);
            if (terminal && FindRunning(id) != running.end() && GetPing(terminal))
                app::LG_ComputerTerminal_ChangeState(terminal, State::Awake, nullptr);
        }

        // The game leaves some of the work to the player at the terminal. Nobody is there, so that's for us to do.
        // Returns false when it's done.
        bool FollowCommand(Running& command)
        {
            // Includes the time until the host answers
            constexpr auto IDLE_TIME = std::chrono::seconds(3);
            constexpr auto REQUEST_TIME = std::chrono::seconds(1);

            app::LG_ComputerTerminal* terminal = command.terminal;
            if (FindTerminal(command.id) != terminal || GetUser(terminal))
                return false;

            const auto now = Clock::now();
            const State state = terminal->fields._CurrentStateName_k__BackingField;
            const bool printing = IsPrinting(terminal);
            if (printing || (state != State::Awake && state != State::Sleeping))
                command.lastBusy = now;
            if (now - command.lastBusy > IDLE_TIME)
                return false;

            // It would wait for a key after each page
            terminal->fields.m_command->fields.m_linesSinceCommand = 0;

            // After a ping nobody could use the terminal anymore, and it falls asleep when a player walks away from it.
            // A checkpoint reload ends a repeated ping too, but leaves the terminal in this state.
            const auto* ping = GetPing(terminal);
            const bool wake = (state == State::Sleeping && printing) || state == State::PlayerInteracting
                || (ping && (!G::running || (!printing && !ping->fields.m_waitForRepeat)));
            if (wake && (!G::running || now - command.lastRequest > REQUEST_TIME))
            {
                command.lastRequest = now;
                app::LG_ComputerTerminal_ChangeState(terminal, State::Awake, nullptr);
            }
            return true;
        }

        Entry ReadTerminal(app::LG_ComputerTerminal* terminal)
        {
            Entry entry{ terminal, terminal->fields.m_syncID };
            entry.name = il2cppi_to_string(terminal->fields._ItemKey_k__BackingField);
            const auto* node = app::LG_ComputerTerminal_get_SpawnNode(terminal, nullptr);
            app::LG_Zone* zone = node ? node->fields.m_zone : nullptr;
            if (auto* info = zone ? app::LG_Zone_get_NavInfo(zone, nullptr) : nullptr)
            {
                entry.zone = app::LG_Zone_get_Alias(zone, nullptr);
                entry.zoneName = il2cppi_to_string(app::LG_NavInfo_GetFormattedText(info, app::LG_NavInfoFormat__Enum::Full_And_Number_With_Underscore, nullptr));
            }
            return entry;
        }

        void UpdateList()
        {
            static Clock::time_point lastRefresh;
            const auto now = Clock::now();
            if (now - lastRefresh < REFRESH_TIME)
                return;
            lastRefresh = now;

            std::vector<Entry> list;
            {
                std::lock_guard lock(mtx);
                if (now - lastDrawn > std::chrono::seconds(1))
                    return;
                list = entries;
            }

            std::vector<Entry> current;
            VisitTerminals([&](uint32_t, app::LG_ComputerTerminal* terminal) {
                if (!IsUsable(terminal))
                    return;
                const auto known = std::find_if(list.begin(), list.end(), [&](const Entry& entry) { return entry.terminal == terminal; });
                Entry entry = known != list.end() ? *known : ReadTerminal(terminal);
                entry.status = GetStatus(terminal);
                app::PlayerAgent* user = entry.status == Status::InUse ? GetUser(terminal) : nullptr;
                app::SNet_Player* owner = user ? app::PlayerAgent_get_Owner(user, nullptr) : nullptr;
                entry.user = owner ? il2cppi_to_string(app::SNet_Player_GetName(owner, nullptr)) : "";
                current.push_back(std::move(entry));
            });
            std::sort(current.begin(), current.end(), [](const Entry& a, const Entry& b) {
                return a.zone != b.zone ? a.zone < b.zone : a.name < b.name;
            });

            std::lock_guard lock(mtx);
            entries = std::move(current);
        }

        const app::LG_ComputerTerminal* shown = nullptr;
        std::vector<app::String*> screen;

        // Terminals only keep what fits on their screen, and we want to show all of it
        void ReadOutput()
        {
            std::lock_guard lock(mtx);
            const app::LG_ComputerTerminal* terminal = selected ? FindTerminal(*selected) : nullptr;
            if (terminal != shown)
            {
                shown = terminal;
                screen.clear();
                output.clear();
                waitingLine.clear();
            }
            if (!terminal)
            {
                selected.reset();
                return;
            }

            const auto& command = terminal->fields.m_command->fields;
            const auto* waiting = command.m_isInWaitingLoop ? command.m_currentWaitingData : nullptr;
            waitingLine = waiting ? ReadLine(il2cppi_to_string(waiting->fields._Text_k__BackingField)) : Line{};
            const auto* ping = GetPing(terminal);
            canStop = ping && ping->fields.m_repeatedPing && FindRunning(*selected) != running.end();

            const auto* buffer = command.m_screenBuffer;
            std::vector<app::String*> current(buffer->fields._size);
            for (size_t i = 0; i < current.size(); i++)
                current[i] = reinterpret_cast<app::String*>(buffer->fields._items->vector[i]);
            if (current == screen)
                return;

            // Old lines go at the top, new ones come at the bottom
            size_t gone = 0;
            while (gone < screen.size() && (screen.size() - gone > current.size() || !std::equal(screen.begin() + gone, screen.end(), current.begin())))
                gone++;
            if (gone == screen.size())
                output.clear();
            for (size_t i = screen.size() - gone; i < current.size(); i++)
                output.push_back(ReadLine(il2cppi_to_string(current[i])));
            if (output.size() > MAX_LINES)
                output.erase(output.begin(), output.end() - MAX_LINES);
            screen = std::move(current);
        }

        const char* GetStatusText(const Entry& entry, std::string& buffer)
        {
            switch (entry.status)
            {
            case Status::Locked:
                return I18N::T("terminal_locked");
            case Status::InUse:
                buffer = I18N::T("terminal_in_use") + entry.user;
                return buffer.c_str();
            case Status::Busy:
                return I18N::T("terminal_busy");
            default:
                return "";
            }
        }

        int FilterCommand(ImGuiInputTextCallbackData* data)
        {
            // Terminals can't show anything else, and would take these for formatting
            const ImWchar c = data->EventChar;
            return c < ' ' || c > '~' || c == '<' || c == '>';
        }

        void RenderLine(const Line& line)
        {
            if (line.empty())
                ImGui::NewLine();
            const float start = ImGui::GetCursorPosX();
            const float characterWidth = ImGui::CalcTextSize("0").x;
            for (const Part& part : line)
            {
                if (&part != &line.front())
                    ImGui::SameLine(0.0f, 0.0f);
                ImGui::SetCursorPosX((std::max)(ImGui::GetCursorPosX(), start + part.column * characterWidth));
                if (part.warning)
                    ImGui::PushStyleColor(ImGuiCol_Text, MenuStyle::TextColor(IM_COL32(255, 153, 51, 255)));
                ImGui::TextUnformatted(part.text.c_str());
                if (part.warning)
                    ImGui::PopStyleColor();
            }
        }
    }

    void Update()
    {
        std::erase_if(running, [](Running& command) { return !FollowCommand(command); });
        UpdateList();
        ReadOutput();
    }

    void Reset()
    {
        std::lock_guard lock(mtx);
        running.clear();
        entries.clear();
        selected.reset();
    }

    void RenderMenu()
    {
        std::lock_guard lock(mtx);
        lastDrawn = Clock::now();
        if (!G::inLevel || entries.empty())
        {
            ImGui::TextDisabled("%s", I18N::T("terminal_none"));
            return;
        }

        const ImGuiStyle& style = ImGui::GetStyle();
        const Entry* current = nullptr;
        const int rows = (std::min)((int)entries.size(), 6);
        if (ImGui::BeginTable("Terminals", 3, ImGuiTableFlags_ScrollY | ImGuiTableFlags_BordersOuter | ImGuiTableFlags_SizingStretchSame,
            ImVec2(0.0f, rows * (ImGui::GetTextLineHeight() + 2 * style.CellPadding.y) + 2.0f)))
        {
            for (const Entry& entry : entries)
            {
                ImGui::PushID(entry.id);
                ImGui::TableNextRow();
                ImGui::TableNextColumn();
                if (ImGui::Selectable(entry.name.c_str(), selected == entry.id, ImGuiSelectableFlags_SpanAllColumns))
                    selected = entry.id;
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(entry.zoneName.c_str());
                ImGui::TableNextColumn();
                std::string buffer;
                ImGui::TextDisabled("%s", GetStatusText(entry, buffer));
                ImGui::PopID();
                if (selected == entry.id)
                    current = &entry;
            }
            ImGui::EndTable();
        }
        if (!current)
            return;

        static char command[MAX_COMMAND_LENGTH + 1];
        const char* button = I18N::T(canStop ? "terminal_stop" : "terminal_send");
        ImGui::SetNextItemWidth(-(ImGui::CalcTextSize(button).x + 2 * style.FramePadding.x + style.ItemSpacing.x));
        const bool entered = ImGui::InputTextWithHint("##Command", I18N::T("terminal_command"), command, sizeof(command),
            ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_CallbackCharFilter, FilterCommand);
        if (entered)
            ImGui::SetKeyboardFocusHere(-1);
        ImGui::SameLine();
        ImGui::BeginDisabled(!canStop && (current->status != Status::Ready || !command[0]));
        const bool clicked = ImGui::Button(button);
        ImGui::EndDisabled();
        if (clicked && canStop)
            G::RunOnMainThread([id = current->id] { Stop(id); });
        else if ((clicked || entered) && command[0] && current->status == Status::Ready)
        {
            G::RunOnMainThread([id = current->id, text = std::string(command)] { Send(id, text); });
            command[0] = 0;
        }

        if (ImGui::BeginChild("Output", ImVec2(0.0f, 12 * ImGui::GetTextLineHeightWithSpacing()), ImGuiChildFlags_Borders, ImGuiWindowFlags_HorizontalScrollbar))
        {
            const bool follow = ImGui::GetScrollY() >= ImGui::GetScrollMaxY();
            ImGuiListClipper clipper;
            clipper.Begin((int)output.size());
            while (clipper.Step())
                for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++)
                    RenderLine(output[i]);
            if (!waitingLine.empty())
                RenderLine(waitingLine);
            if (follow)
                ImGui::SetScrollHereY(1.0f);
        }
        ImGui::EndChild();
    }
}
