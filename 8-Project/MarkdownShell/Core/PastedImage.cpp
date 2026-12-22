#include "pch.h"
#include "Core/PastedImage.h"
#include "Core/BinaryFile.h"

#include <format>

namespace fs = std::filesystem;

namespace Core
{
    namespace
    {
        constexpr wchar_t ImageFolder[] = L"images";
    }

    std::expected<std::wstring, std::wstring> SavePastedImage(fs::path const& document, std::span<std::uint8_t const> png)
    {
        std::error_code ec;
        auto folder = document.parent_path() / ImageFolder;
        fs::create_directories(folder, ec);
        if (ec) return std::unexpected(L"無法建立資料夾 " + folder.wstring());

        SYSTEMTIME t;
        GetLocalTime(&t);
        auto base = std::format(L"Pasted image {:04}{:02}{:02}{:02}{:02}{:02}", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
        auto name = base + L".png";
        for (int n = 1; fs::exists(folder / name, ec); ++n) name = std::format(L"{} {}.png", base, n);   // 同一秒內連續貼上

        if (auto written = WriteBinaryFile(folder / name, png); !written)
        {
            fs::remove(folder / name, ec);   // 不留下寫到一半的檔案
            return std::unexpected(written.error());
        }

        // 標準 Markdown 的網址不能有空白；檔名是這裡產生的，沒有其他需要跳脫的字元
        std::wstring url = std::wstring(ImageFolder) + L"/";
        for (wchar_t c : name)
        {
            if (c == L' ') url += L"%20";
            else url += c;
        }
        return L"![](" + url + L")";
    }
}
