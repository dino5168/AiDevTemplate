#pragma once
// 職責：檔案或資料夾改名／搬移後，改寫 Markdown 內指向它的連結：[文字](路徑)、![說明](路徑)、![[嵌入]]。
// 依賴：Core/Embeds、Core/PathUtil、Core/Text、Core/TextFile
// 執行緒：任何執行緒（會查詢磁碟上的檔案是否存在）

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Core
{
    // 一次改名或搬移（磁碟上已經完成）；root 是開啟的資料夾
    struct LinkMove
    {
        std::filesystem::path root;
        std::filesystem::path from;
        std::filesystem::path to;
    };

    // document 是文件現在的路徑（文件本身也可能被搬走）。沒有要改的連結時回傳 nullopt。
    // 程式碼區塊與行內程式碼、網址、絕對路徑不處理；其餘文字與換行原樣保留
    std::optional<std::wstring> UpdateLinks(std::wstring const& text, std::filesystem::path const& document, LinkMove const& move);

    // 相對路徑 → 連結網址：只編碼會破壞連結的字元，中文保持可讀；angled＝<網址> 寫法，可以有空白與括號
    std::wstring EncodeLinkPath(std::wstring const& path, bool angled = false);

    struct LinkUpdateResult
    {
        int updated{ 0 };
        std::vector<std::wstring> failed;   // 無法寫入的檔名
    };

    // 改寫 root 底下所有 Markdown 檔（略過隱藏項目與 skip）。會走訪整個資料夾，請在背景執行緒呼叫
    LinkUpdateResult UpdateLinksInFolder(LinkMove const& move, std::vector<std::filesystem::path> const& skip);
}
