#pragma once
// 職責：產生 Claude Code 的 --settings 檔（hooks＋statusLine 指向 AgentBridge.exe）、--mcp-config 檔（AgentBridge.exe mcp）
//       與終端機的 claude 函式腳本。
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

    // --mcp-config 的內容：MCP 伺服器 serverName ＝ AgentBridge.exe mcp <pipeName>（stdio）
    std::wstring BuildMcpConfig(std::filesystem::path const& bridge, std::wstring const& serverName, std::wstring const& pipeName);

    // PowerShell 啟動指令（單行、不含雙引號）：定義 claude 函式，呼叫真正的 claude 時自動加上 --settings <settingsFile>
    // 與 --mcp-config <mcpConfigFile>（空路徑就不加）
    std::wstring BuildAgentInitCommand(std::filesystem::path const& settingsFile, std::filesystem::path const& mcpConfigFile);
}
