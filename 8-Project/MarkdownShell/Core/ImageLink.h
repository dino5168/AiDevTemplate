#pragma once
// 職責：把現有的圖檔（拖曳、從檔案總管複製）變成要插入的 Markdown：開啟的資料夾或文件資料夾內的直接連結，其他的先複製到文件旁的 images 資料夾。
// 依賴：Core/FileUrl、Core/LinkUpdate、Core/PathUtil

#include <filesystem>
#include <string>
#include <vector>

namespace Core
{
    bool IsLinkableImage(std::filesystem::path const& p);   // 預覽能顯示的圖片格式（含 svg，不含 tif）

    struct ImageLinks
    {
        std::wstring markdown;   // 每張一行、以 '\n' 分隔；空字串＝沒有可插入的圖片
        std::wstring message;    // 給使用者看的結果（含略過與失敗的檔案）
    };

    // root 是開啟的資料夾，可為空。會複製檔案，已存在的同名檔案不會被覆蓋
    ImageLinks LinkImages(std::filesystem::path const& document, std::filesystem::path const& root, std::vector<std::filesystem::path> const& files);
}
