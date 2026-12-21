#pragma once
// 職責：網頁分頁的虛擬網站網址 https://site.example/<相對路徑> ↔ 網站根目錄底下的本機檔案。
// 依賴：Core/PathUtil、Core/Text
// 根目錄由網頁檢視決定（點開的 .html 所在資料夾），網址只放相對路徑，所以 /style.css 指向根目錄。

#include <filesystem>
#include <optional>
#include <string>

namespace Core
{
    inline constexpr wchar_t SitePrefix[] = L"https://site.example/";

    // root 底下的檔案 → 網址（各段已編碼）；不在 root 底下回傳空字串
    std::wstring FileToSiteUrl(std::filesystem::path const& file, std::filesystem::path const& root);

    // 網址 → root 底下的檔案（去掉 ?query 與 #fragment；空白或 / 結尾＝index.html）。
    // 不是 SitePrefix 開頭、或用 .. 跑出 root 時回傳 nullopt；不檢查檔案是否存在
    std::optional<std::filesystem::path> SiteUrlToFile(std::wstring const& url, std::filesystem::path const& root);

    std::wstring UrlFragment(std::wstring const& url);   // 「#」以後（含 #）；沒有回傳空字串
}
