#pragma once
// 職責：本機檔案 ↔ 預覽頁用的虛擬網址 https://files.example/C:/資料夾/檔名，以及 Content-Type。
// 依賴：Core/Text
// 用絕對路徑當網址：相對路徑（含 ../）可由瀏覽器自然解析，不同資料夾的同名檔案也不會互相快取。

#include <filesystem>
#include <optional>
#include <string>

namespace Core
{
    inline constexpr wchar_t FilesPrefix[] = L"https://files.example/";

    std::wstring FileToUrl(std::filesystem::path const& file);
    std::wstring FileToFileUri(std::filesystem::path const& file);             // file:///C:/資料夾/檔名（各段已編碼）
    std::optional<std::filesystem::path> UrlToFile(std::wstring const& url);   // 不是 FilesPrefix 開頭時回傳 nullopt
    std::wstring ContentTypeFor(std::filesystem::path const& file);
    bool IsWebUrl(std::wstring const& url);                                    // http:// 或 https://
}
