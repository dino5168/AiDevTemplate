#pragma once
// 職責：產生 Claude Code 的 --settings 檔（hooks＋statusLine 指向 AgentBridge.exe）與終端機的 claude 函式腳本。
// 依賴：無

#include <filesystem>
#include <string>

namespace Core
{
    struct AgentSettings
    {
        std::wstring json;                  // 寫到 agent-settings.json 的內容
        std::wstring originalStatusLine;    // 使用者原本的 statusLine 指令（沒有就是空字串），交給 AgentBridge 轉呼叫
    };

    // userSettingsJson：~/.claude/settings.json 的內容（讀不到就傳空字串）
    AgentSettings BuildAgentSettings(std::filesystem::path const& bridge, std::wstring const& userSettingsJson);

    // PowerShell 啟動指令（單行、不含雙引號）：定義 claude 函式，呼叫真正的 claude 時自動加上 --settings <settingsFile>
    std::wstring BuildAgentInitCommand(std::filesystem::path const& settingsFile);
}
