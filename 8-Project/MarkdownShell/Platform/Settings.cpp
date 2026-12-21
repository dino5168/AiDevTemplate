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

        std::wstring error;
        Core::TextFile::Save(path, text, Core::TextFile::Format{ false, true }, error);
    }
}
