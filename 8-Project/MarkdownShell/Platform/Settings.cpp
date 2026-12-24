#include "pch.h"
#include "Platform/Settings.h"
#include "Core/PathUtil.h"
#include "Core/TextFile.h"

#include <ShlObj.h>
#include <sstream>

namespace Platform
{
    namespace
    {
        constexpr size_t MaxFolderTabs = 50;   // 太久沒開的資料夾就忘掉

        std::filesystem::path SettingsPath()
        {
            wil::unique_cotaskmem_string localAppData;
            if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)))
            {
                return {};
            }
            return std::filesystem::path(localAppData.get()) / L"MarkdownShell" / L"settings.ini";
        }

        bool ToBool(std::wstring const& s, bool fallback)
        {
            if (s == L"1" || s == L"true") return true;
            if (s == L"0" || s == L"false") return false;
            return fallback;
        }

        std::vector<std::wstring> SplitPaths(std::wstring const& s)
        {
            std::vector<std::wstring> result;
            size_t start = 0;
            while (start <= s.size())
            {
                auto end = s.find(L'|', start);
                if (end == std::wstring::npos) end = s.size();
                if (end > start) result.push_back(s.substr(start, end - start));
                start = end + 1;
            }
            return result;
        }

        double ToDouble(std::wstring const& s, double fallback)
        {
            try
            {
                return std::stod(s);
            }
            catch (...)
            {
                return fallback;
            }
        }
    }

    void Settings::AssignPreferences(Settings const& o)
    {
        appTheme = o.appTheme;
        restoreLastFolder = o.restoreLastFolder;
        restoreTabs = o.restoreTabs;
        editorFontFamily = o.editorFontFamily;
        editorFontSize = o.editorFontSize;
        editorWrap = o.editorWrap;
        startupViewMode = o.startupViewMode;
        terminalFontFamily = o.terminalFontFamily;
        terminalFontSize = o.terminalFontSize;
        terminalTheme = o.terminalTheme;
        terminalColors = o.terminalColors;
        agentNotify = o.agentNotify;
        agentFlash = o.agentFlash;
        agentShowUsage = o.agentShowUsage;
        mcpEnabled = o.mcpEnabled;
    }

    FolderTabs Settings::TabsOf(std::filesystem::path const& folder) const
    {
        auto it = std::ranges::find_if(folderTabs, [&](FolderTabs const& t) { return Core::SamePath(t.folder, folder); });
        return it == folderTabs.end() ? FolderTabs{ .folder = folder.wstring() } : *it;
    }

    void Settings::RememberTabs(FolderTabs tabs)
    {
        std::erase_if(folderTabs, [&](FolderTabs const& t) { return Core::SamePath(t.folder, tabs.folder); });
        if (tabs.folder.empty() || tabs.files.empty()) return;
        folderTabs.insert(folderTabs.begin(), std::move(tabs));
        if (folderTabs.size() > MaxFolderTabs) folderTabs.resize(MaxFolderTabs);
    }

    Settings Settings::Load()
    {
        Settings s;
        FolderTabs legacy;   // 舊版只記一組分頁（openTabs、activeTab），歸給上次的資料夾
        auto path = SettingsPath();
        std::error_code ec;
        if (path.empty() || !std::filesystem::exists(path, ec)) return s;

        auto file = Core::TextFile::Load(path);
        if (!file.ok) return s;

        std::wstringstream stream(file.text);
        std::wstring line;
        while (std::getline(stream, line, L'\r'))
        {
            auto eq = line.find(L'=');
            if (eq == std::wstring::npos) continue;
            auto key = line.substr(0, eq);
            auto value = line.substr(eq + 1);
            if (key == L"lastFolder") s.lastFolder = value;
            else if (key == L"treeWidth") s.treeWidth = ToDouble(value, s.treeWidth);
            else if (key == L"treeCollapsed") s.treeCollapsed = ToBool(value, s.treeCollapsed);
            else if (key == L"shellHeight") s.shellHeight = ToDouble(value, s.shellHeight);
            else if (key == L"previewMode") s.previewMode = std::clamp(static_cast<int>(ToDouble(value, s.previewMode)), 0, 2);
            else if (key == L"previewRatio") s.previewRatio = std::clamp(ToDouble(value, 50) / 100.0, 0.15, 0.85);
            else if (key == L"terminalFontFamily") { if (!value.empty()) s.terminalFontFamily = value; }
            else if (key == L"terminalFontSize") s.terminalFontSize = std::clamp(ToDouble(value, s.terminalFontSize), 6.0, 48.0);
            else if (key == L"terminalTheme") s.terminalTheme = value;
            else if (key == L"terminalColors") s.terminalColors = value;
            else if (key == L"appTheme") s.appTheme = value;
            else if (key == L"restoreLastFolder") s.restoreLastFolder = ToBool(value, s.restoreLastFolder);
            else if (key == L"restoreTabs") s.restoreTabs = ToBool(value, s.restoreTabs);
            else if (key == L"openTabs") legacy.files = SplitPaths(value);
            else if (key == L"activeTab") legacy.active = std::max(0, static_cast<int>(ToDouble(value, 0)));
            else if (key == L"folderTabs")   // 每個資料夾一行：資料夾|作用中索引|檔案|檔案…（'|' 不會出現在 Windows 路徑中）
            {
                auto parts = SplitPaths(value);
                if (parts.size() < 3) continue;
                s.folderTabs.push_back({ parts[0], { parts.begin() + 2, parts.end() }, std::max(0, static_cast<int>(ToDouble(parts[1], 0))) });
            }
            else if (key == L"editorFontFamily") { if (!value.empty()) s.editorFontFamily = value; }
            else if (key == L"editorFontSize") s.editorFontSize = std::clamp(ToDouble(value, s.editorFontSize), 6.0, 48.0);
            else if (key == L"editorWrap") s.editorWrap = ToBool(value, s.editorWrap);
            else if (key == L"startupViewMode") s.startupViewMode = std::clamp(static_cast<int>(ToDouble(value, -1)), -1, 2);
            else if (key == L"agentNotify") s.agentNotify = ToBool(value, s.agentNotify);
            else if (key == L"agentFlash") s.agentFlash = ToBool(value, s.agentFlash);
            else if (key == L"agentShowUsage") s.agentShowUsage = ToBool(value, s.agentShowUsage);
            else if (key == L"mcpEnabled") s.mcpEnabled = ToBool(value, s.mcpEnabled);
        }
        if (!legacy.files.empty() && !s.lastFolder.empty() && s.TabsOf(s.lastFolder).files.empty())
        {
            legacy.folder = s.lastFolder;
            s.RememberTabs(std::move(legacy));
        }
        return s;
    }

    void Settings::Save() const
    {
        auto path = SettingsPath();
        if (path.empty()) return;
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);

        std::wstring text;
        text += L"lastFolder=" + lastFolder + L"\r";
        text += L"treeWidth=" + std::to_wstring(static_cast<int>(treeWidth)) + L"\r";
        text += L"treeCollapsed=" + std::wstring(treeCollapsed ? L"1" : L"0") + L"\r";
        text += L"shellHeight=" + std::to_wstring(static_cast<int>(shellHeight)) + L"\r";
        text += L"previewMode=" + std::to_wstring(previewMode) + L"\r";
        text += L"previewRatio=" + std::to_wstring(static_cast<int>(previewRatio * 100 + 0.5)) + L"\r";
        text += L"terminalFontFamily=" + terminalFontFamily + L"\r";
        text += L"terminalFontSize=" + std::to_wstring(static_cast<int>(terminalFontSize)) + L"\r";
        text += L"terminalTheme=" + terminalTheme + L"\r";
        text += L"terminalColors=" + terminalColors + L"\r";
        auto flag = [](bool b) { return std::wstring(b ? L"1" : L"0"); };
        text += L"appTheme=" + appTheme + L"\r";
        text += L"restoreLastFolder=" + flag(restoreLastFolder) + L"\r";
        text += L"restoreTabs=" + flag(restoreTabs) + L"\r";
        for (auto const& tabs : folderTabs)
        {
            text += L"folderTabs=" + tabs.folder + L"|" + std::to_wstring(tabs.active);
            for (auto const& file : tabs.files) text += L"|" + file;
            text += L"\r";
        }
        text += L"editorFontFamily=" + editorFontFamily + L"\r";
        text += L"editorFontSize=" + std::to_wstring(static_cast<int>(editorFontSize)) + L"\r";
        text += L"editorWrap=" + flag(editorWrap) + L"\r";
        text += L"startupViewMode=" + std::to_wstring(startupViewMode) + L"\r";
        text += L"agentNotify=" + flag(agentNotify) + L"\r";
        text += L"agentFlash=" + flag(agentFlash) + L"\r";
        text += L"agentShowUsage=" + flag(agentShowUsage) + L"\r";
        text += L"mcpEnabled=" + flag(mcpEnabled) + L"\r";

        std::wstring error;
        Core::TextFile::Save(path, text, Core::TextFile::Format{ false, true }, error);
    }
}
