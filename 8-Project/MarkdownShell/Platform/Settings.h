#pragma once
// 職責：settings.ini 讀寫（視窗配置、預覽模式、終端機外觀）。
// 依賴：Core/TextFile

#include <string>

namespace Platform
{
    // 免安裝程式沒有 ApplicationData，設定存在 %LOCALAPPDATA%\MarkdownShell\settings.ini
    struct Settings
    {
        std::wstring lastFolder;
        double treeWidth{ 260 };
        double shellHeight{ 240 };
        int previewMode{ 1 };          // 0 = 編輯、1 = 分割、2 = 預覽
        double previewRatio{ 0.5 };    // 分割模式下編輯器所佔比例

        // 終端機外觀（可直接編輯 settings.ini）
        std::wstring terminalFontFamily{ L"'Cascadia Mono', Consolas, 'Microsoft JhengHei UI', monospace" };   // CSS font-family
        double terminalFontSize{ 13 };
        std::wstring terminalTheme{ L"auto" };      // auto（跟隨系統）| dark | light
        std::wstring terminalColors;                // 覆寫個別顏色，例如 background=#1e1e1e;red=#f44747

        static Settings Load();
        void Save() const;
    };
}
