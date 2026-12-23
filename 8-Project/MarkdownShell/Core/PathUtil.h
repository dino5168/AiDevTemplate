#pragma once
// 職責：路徑比較、樹狀檢視要隱藏的項目、檔名驗證、可開啟的檔案類型（文字／圖片／PDF／網頁／畫布）。
// 依賴：Core/Text

#include <filesystem>
#include <optional>
#include <string>

namespace Core
{
    bool SamePath(std::filesystem::path const& a, std::filesystem::path const& b);      // 不分大小寫
    bool IsUnder(std::filesystem::path const& file, std::filesystem::path const& base); // file 在 base 底下（不含 base 本身）
    std::filesystem::path MovedPath(std::filesystem::path const& file, std::filesystem::path const& from, std::filesystem::path const& to);   // from 改名或搬移成 to 之後 file 的新位置；不受影響時回傳原值
    std::wstring DisplayName(std::filesystem::path const& p);                            // 檔名；磁碟根目錄回傳完整路徑

    bool IsMarkdown(std::filesystem::path const& p);
    bool IsEditableText(std::filesystem::path const& p);   // 可在編輯器開啟的文字檔
    bool IsImage(std::filesystem::path const& p);          // 可在圖片檢視開啟（png、jpg、gif、bmp、webp…）
    bool IsPdf(std::filesystem::path const& p);            // 可在 PDF 檢視開啟
    bool IsWebPage(std::filesystem::path const& p);        // .html／.htm：預設以網頁顯示（也是文字檔，可切到原始碼編輯）
    bool IsCanvas(std::filesystem::path const& p);         // .canvas：預設以畫布顯示（也是文字檔，可切到原始碼編輯）
    bool IsViewOnly(std::filesystem::path const& p);       // 唯讀檢視、沒有文字內容的檔案：圖片或 PDF
    bool IsOpenable(std::filesystem::path const& p);       // 可在分頁開啟：文字檔、圖片或 PDF

    // 樹狀檢視不顯示的項目：. 開頭（.git、.vs…）、node_modules、bin、obj，以及有隱藏／系統屬性的項目
    bool IsHiddenName(std::wstring const& name);
    bool IsHiddenEntry(std::filesystem::path const& p);
    bool IsHiddenRelative(std::wstring const& relative);   // 相對路徑中任一段是隱藏名稱

    std::wstring ValidateName(std::wstring const& name);   // 回傳錯誤訊息；空字串代表名稱可用

    // folder 中不重複的名稱：「未命名.md」「未命名 2.md」…
    std::filesystem::path UniqueName(std::filesystem::path const& folder, std::wstring const& stem, std::wstring const& ext);

    std::optional<std::filesystem::file_time_type> WriteTime(std::filesystem::path const& p);   // 失敗回傳 nullopt
}
