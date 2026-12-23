#include "pch.h"
#include "Features/SettingsPage/SettingsPage.h"

// 設定頁的各分類與項目。新增設定：Platform/Settings 加欄位（含 Load／Save／AssignPreferences）→ 這裡加一列 → App 的 ApplySettings 套用。

using Settings = Platform::Settings;

namespace
{
    // 主題字串 ↔ 下拉選單索引（0＝跟隨系統、1＝淺色、2＝深色）
    int ThemeIndex(std::wstring const& theme)
    {
        return theme == L"light" ? 1 : theme == L"dark" ? 2 : 0;
    }

    std::wstring ThemeName(int index)
    {
        return index == 1 ? L"light" : index == 2 ? L"dark" : L"auto";
    }
}

namespace Features
{
    void SettingsPage::BuildGeneral()
    {
        auto panel = AddSection(L"一般", L"\uE158");
        AddChoice(panel, L"外觀", L"整個 App 的深淺色；預覽與終端機（主題設為「跟隨外觀」時）也會跟著變。",
            { L"跟隨系統", L"淺色", L"深色" },
            [](Settings const& s) { return ThemeIndex(s.appTheme); },
            [](Settings& s, int i) { s.appTheme = ThemeName(i); });
        AddHeading(panel, L"啟動");
        AddToggle(panel, L"開啟上次的資料夾", L"啟動時自動開啟上次關閉前的資料夾。", &Settings::restoreLastFolder);
        AddToggle(panel, L"還原分頁", L"每個資料夾記住自己的檔案分頁，啟動或切換資料夾時重新開啟。關閉時，切換資料夾會保留目前的分頁。", &Settings::restoreTabs);
    }

    void SettingsPage::BuildEditor()
    {
        auto panel = AddSection(L"編輯器", L"\uE1F9");
        AddText(panel, L"字型", L"多個字型以逗號分隔，前面的優先；中文會用後面的字型補上。", &Settings::editorFontFamily,
            L"Cascadia Mono, Consolas, Microsoft JhengHei UI");
        AddNumber(panel, L"字級", L"編輯器的文字大小（6～48）。", &Settings::editorFontSize, 6, 48);
        AddToggle(panel, L"自動換行", L"長行在編輯器寬度處折行顯示（不會改動檔案內容）。", &Settings::editorWrap);
        AddChoice(panel, L"啟動時的檢視模式", L"「沿用上次」會記住關閉前的編輯／分割／預覽模式。",
            { L"沿用上次", L"編輯", L"分割", L"預覽" },
            [](Settings const& s) { return s.startupViewMode + 1; },
            [](Settings& s, int i) { s.startupViewMode = i - 1; });
    }

    void SettingsPage::BuildTerminal()
    {
        auto panel = AddSection(L"終端機", L"\uE185");
        AddText(panel, L"字型", L"CSS font-family 格式，例如 'Cascadia Mono', Consolas, monospace。", &Settings::terminalFontFamily,
            L"'Cascadia Mono', Consolas, monospace", 320);
        AddNumber(panel, L"字級", L"終端機的文字大小（6～48）。", &Settings::terminalFontSize, 6, 48);
        AddChoice(panel, L"主題", L"終端機的配色。",
            { L"跟隨外觀", L"淺色", L"深色" },
            [](Settings const& s) { return ThemeIndex(s.terminalTheme); },
            [](Settings& s, int i) { s.terminalTheme = ThemeName(i); });
        AddText(panel, L"自訂顏色", L"覆寫個別顏色，以分號分隔，例如 background=#1e1e2e; red=#f38ba8。"
            L"可用：background、foreground、cursor、selectionBackground、black～white 與 bright 開頭的版本。",
            &Settings::terminalColors, L"background=#1e1e2e; foreground=#cdd6f4", 320);
    }

    void SettingsPage::BuildAgent()
    {
        auto panel = AddSection(L"Claude Code", L"\uE1BB");
        AddHeading(panel, L"App 不在前景時");
        AddToggle(panel, L"Windows 通知", L"Claude 需要你確認或完成一輪工作時，發出 Windows 通知。", &Settings::agentNotify);
        AddToggle(panel, L"閃爍工作列", L"同上，閃爍工作列上的 App 圖示。", &Settings::agentFlash);
        AddHeading(panel, L"狀態列");
        AddToggle(panel, L"顯示額度", L"在狀態列顯示 5 小時與 7 天的用量額度。", &Settings::agentShowUsage);
        AddHeading(panel, L"MCP（Lua 工具）");
        AddToggle(panel, L"提供 MCP 工具", L"在 App 終端機啟動的 claude 會連上 Markdown Shell 的 MCP 伺服器，"
            L"使用 Lua 腳本提供的工具（讀寫目前文件、開啟檔案、搜尋筆記…）。關閉後工具清單會清空。", &Settings::mcpEnabled);
        AddButton(panel, L"Lua 工具資料夾", L"放在這裡的 *.lua 會成為 MCP 工具（同名時覆蓋內建工具），存檔後立即生效。"
            L"寫法見 exe 旁的 Mcp\\README.md。", L"開啟資料夾", [this] { m_hooks.openToolsFolder(); });
    }
}
