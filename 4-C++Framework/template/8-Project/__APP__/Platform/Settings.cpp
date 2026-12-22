#include "pch.h"
#include "Platform/Settings.h"
#include "Core/TextFile.h"
#include "Platform/Shell.h"

#include <sstream>

namespace Platform
{
    namespace
    {
        std::filesystem::path SettingsPath()
        {
            auto local = LocalAppDataFolder();
            if (local.empty()) return {};
            return local / L"__APP__" / L"settings.ini";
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
        while (std::getline(stream, line, L'\r'))   // TextFile 把換行正規化成 '\r'
        {
            auto eq = line.find(L'=');
            if (eq == std::wstring::npos) continue;
            auto key = line.substr(0, eq);
            auto value = line.substr(eq + 1);
            if (key == L"sampleText") s.sampleText = value;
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
        text += L"sampleText=" + sampleText + L"\r";

        std::wstring error;
        Core::TextFile::Save(path, text, Core::TextFile::Format{ false, true }, error);
    }
}
