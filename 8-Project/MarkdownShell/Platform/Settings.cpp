#include "pch.h"
#include "Platform/Settings.h"
#include "Core/TextFile.h"

#include <ShlObj.h>
#include <sstream>

namespace Platform
{
    namespace
    {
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

    Settings Settings::Load()
    {
        Settings s;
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
            else if (key == L"openTabs") s.openTabs = SplitPaths(value);   // '|' 不會出現在 Windows 路徑中
            else if (key == L"activeTab") s.activeTab = std::max(0, static_cast<int>(ToDouble(value, 0)));
            else if (key == L"editorFontFamily") { if (!value.empty()) s.editorFontFamily = value; }
            else if (key == L"editorFontSize") s.editorFontSize = std::clamp(ToDouble(value, s.editorFontSize), 6.0, 48.0);
            else if (key == L"editorWrap") s.editorWrap = ToBool(value, s.editorWrap);
            else if (key == L"startupViewMode") s.startupViewMode = std::clamp(static_cast<int>(ToDouble(value, -1)), -1, 2);
            else if (key == L"agentNotify") s.agentNotify = ToBool(value, s.agentNotify);
            else if (key == L"agentFlash") s.agentFlash = ToBool(value, s.agentFlash);
            else if (key == L"agentShowUsage") s.agentShowUsage = ToBool(value, s.agentShowUsage);
            else if (key == L"mcpEnabled") s.mcpEnabled = ToBool(value, s.mcpEnabled);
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
        text += L"shellHeight=" + std::to_wstring(static_cast<int>(shellHeight)) + L"\r";
        text += L"previewMode=" + std::to_wstring(previewMode) + L"\r";
        text += L"previewRatio=" + std::to_wstring(static_cast<int>(previewRatio * 100 + 0.5)) + L"\r";
        text += L"terminalFontFamily=" + terminalFontFamily + L"\r";
        text += L"terminalFontSize=" + std::to_wstring(static_cast<int>(terminalFontSize)) + L"\r";
        text += L"terminalTheme=" + terminalTheme + L"\r";
        text += L"terminalColors=" + terminalColors + L"\r";
        auto flag = [](bool b) { return std::wstring(b ? L"1" : L"0"); };
        std::wstring tabs;
        for (auto const& tab : openTabs) tabs += (tabs.empty() ? L"" : L"|") + tab;
        text += L"appTheme=" + appTheme + L"\r";
        text += L"restoreLastFolder=" + flag(restoreLastFolder) + L"\r";
        text += L"restoreTabs=" + flag(restoreTabs) + L"\r";
        text += L"openTabs=" + tabs + L"\r";
        text += L"activeTab=" + std::to_wstring(activeTab) + L"\r";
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
