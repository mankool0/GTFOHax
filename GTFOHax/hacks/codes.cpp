#include "codes.h"
#include "esp.h"
#include "globals.h"
#include "i18n/i18n.h"
#include <helpers.h>
#include <algorithm>
#include <cctype>
#include <mutex>
#include <shared_mutex>
#include <string>
#include <vector>

namespace Codes
{
    namespace
    {
        struct Line
        {
            const char* key; // of the text in front of the code
            std::string code;
        };

        std::mutex linesMtx;
        std::vector<Line> lines;

        std::string GetUplinkCode(const app::LG_ComputerTerminal* terminal)
        {
            const auto* puzzle = terminal->fields._UplinkPuzzle_k__BackingField;
            if (!puzzle || !puzzle->fields._Connected_k__BackingField || puzzle->fields._Solved_k__BackingField)
                return "";
            const auto* rounds = puzzle->fields.m_rounds;
            const int index = puzzle->fields.m_roundIndex;
            if (!rounds || !rounds->fields._items || index < 0 || index >= rounds->fields._size)
                return "";
            const auto* round = rounds->fields._items->vector[index];
            // The game shows the codes of a round at the same moment
            if (!round || !round->fields._ShowGui_k__BackingField)
                return "";
            const auto* codes = round->fields._Codes_k__BackingField;
            const int correct = round->fields._CorrectIndex_k__BackingField;
            return codes && correct >= 0 && correct < (int)codes->max_length ? il2cppi_to_string(codes->vector[correct]) : "";
        }

        std::string GetReactorCode(const app::LG_ComputerTerminal* terminal)
        {
            const auto* reactor = terminal->fields._ConnectedReactor_k__BackingField;
            if (!reactor || !reactor->fields._ReadyForVerification_k__BackingField)
                return "";
            return il2cppi_to_string(reactor->fields._CurrentStateOverrideCode_k__BackingField);
        }

        std::string GetPassword(const app::LG_ComputerTerminal* terminal)
        {
            if (!terminal->fields._IsPasswordProtected_k__BackingField || !terminal->fields.m_localInteractionSource)
                return "";
            return il2cppi_to_string(terminal->fields.m_password);
        }
    }

    void Update(bool enabled)
    {
        std::vector<Line> found;
        if (enabled)
        {
            auto add = [&found](const char* key, std::string code) {
                if (code.empty())
                    return;
                // Like the game shows them. What is typed can be in either.
                std::transform(code.begin(), code.end(), code.begin(), [](unsigned char c) { return (char)std::toupper(c); });
                found.push_back({ key, std::move(code) });
            };
            std::lock_guard<std::mutex> lock(G::worldTerminalsMtx);
            for (const ESP::WorldTerminalItem& item : ESP::worldTerminals)
            {
                add("codes_reactor", GetReactorCode(item.terminalItem));
                add("codes_uplink", GetUplinkCode(item.terminalItem));
                add("codes_password", GetPassword(item.terminalItem));
            }
        }
        std::lock_guard<std::mutex> lock(linesMtx);
        lines = std::move(found);
    }

    void Render()
    {
        std::vector<Line> shown;
        {
            std::shared_lock<std::shared_mutex> levelLock(G::levelMtx);
            if (!G::inLevel || G::viewSize.x <= 0.0f)
                return;
            std::lock_guard<std::mutex> lock(linesMtx);
            shown = lines;
        }

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        ImGui::PushFont(G::espFont, (std::max)(14.0f, G::viewSize.y / 40.0f));
        // Between the message of a hotkey and the game's own messages
        float y = G::viewPos.y + G::viewSize.y * 0.175f;
        for (const Line& line : shown)
        {
            const std::string name = std::string(I18N::T(line.key)) + ": ";
            const float nameWidth = ImGui::CalcTextSize(name.c_str()).x;
            const ImVec2 size = ImGui::CalcTextSize((name + line.code).c_str());
            const ImVec2 padding(size.y * 0.5f, size.y * 0.2f);
            const ImVec2 pos(G::viewPos.x + (G::viewSize.x - size.x) / 2.0f, y);
            drawList->AddRectFilled(ImVec2(pos.x - padding.x, pos.y - padding.y),
                ImVec2(pos.x + size.x + padding.x, pos.y + size.y + padding.y), IM_COL32(0, 0, 0, 170));
            drawList->AddText(pos, IM_COL32_WHITE, name.c_str());
            drawList->AddText(ImVec2(pos.x + nameWidth, pos.y), IM_COL32(255, 165, 0, 255), line.code.c_str());
            y += size.y + padding.y * 2.0f;
        }
        ImGui::PopFont();
    }
}
