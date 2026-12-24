#pragma once
// 職責：settings.ini 讀寫（視窗配置、分頁、外觀、編輯器、終端機、Claude Code 監控與 MCP 選項）。
// 依賴：Core/PathUtil、Core/TextFile

#include <filesystem>
#include <string>
#include <vector>

namespace Platform
{
    // 一個資料夾記住的檔案分頁
    struct FolderTabs
    {
        std::wstring folder;
        std::vector<std::wstring> files;   // 依分頁順序
        int active{ 0 };                   // files 的索引
    };

    // 免安裝程式沒有 ApplicationData，設定存在 %LOCALAPPDATA%\MarkdownShell\settings.ini
    struct Settings
    {
        std::wstring lastFolder;
        double treeWidth{ 260 };
        bool treeCollapsed{ false };   // 左側面板已摺疊（treeWidth 保留展開時的寬度）
        double shellHeight{ 240 };
        int previewMode{ 1 };          // 0 = 編輯、1 = 分割、2 = 預覽
        double previewRatio{ 0.5 };    // 分割模式下編輯器所佔比例

        // 一般
        std::wstring appTheme{ L"auto" };   // auto（跟隨系統）| light | dark
        bool restoreLastFolder{ true };
        bool restoreTabs{ true };
        std::vector<FolderTabs> folderTabs;   // 各資料夾的分頁，最近用的在前面

        // 編輯器
        std::wstring editorFontFamily{ L"Cascadia Mono, Consolas, Microsoft JhengHei UI" };   // XAML FontFamily
        double editorFontSize{ 14 };
        bool editorWrap{ true };
        int startupViewMode{ -1 };   // -1＝沿用上次（previewMode），0～2＝編輯／分割／預覽

        // 終端機外觀（可直接編輯 settings.ini）
        std::wstring terminalFontFamily{ L"'Cascadia Mono', Consolas, 'Microsoft JhengHei UI', monospace" };   // CSS font-family
        double terminalFontSize{ 13 };
        std::wstring terminalTheme{ L"auto" };      // auto（跟隨系統）| dark | light
        std::wstring terminalColors;                // 覆寫個別顏色，例如 background=#1e1e1e;red=#f44747

        // Claude Code 監控
        bool agentNotify{ true };      // App 不在前景時發 Windows 通知
        bool agentFlash{ true };       // App 不在前景時閃工作列
        bool agentShowUsage{ true };   // 狀態列顯示 5h／7d 額度
        bool mcpEnabled{ true };       // MCP（Lua 工具）提供工具給 claude

        void AssignPreferences(Settings const& other);   // 只複製設定頁管理的偏好（不含視窗配置與分頁）

        FolderTabs TabsOf(std::filesystem::path const& folder) const;   // 沒有記錄時 files 是空的
        void RememberTabs(FolderTabs tabs);                             // 取代該資料夾的記錄；沒有檔案就刪除記錄

        static Settings Load();
        void Save() const;
    };
}
