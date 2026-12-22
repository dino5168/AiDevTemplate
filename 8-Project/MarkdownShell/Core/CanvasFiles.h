#pragma once
// 職責：畫布（.canvas）裡檔案路徑的規則：相對於哪個資料夾、如何解析成實際檔案、可加入的檔案清單。
// 依賴：Core/PathUtil

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Core
{
    // 檔案路徑的基準資料夾，與 Obsidian 一致才能互相開啟：
    // 往上最近的 Obsidian vault（含 .obsidian 的資料夾）→ 開啟的資料夾 → 畫布所在資料夾
    std::filesystem::path CanvasBase(std::filesystem::path const& canvas, std::filesystem::path const& root);

    // 畫布內的路徑 → 基準資料夾底下的檔案；超出基準資料夾或不存在時回傳 nullopt
    std::optional<std::filesystem::path> ResolveCanvasFile(std::filesystem::path const& base, std::wstring const& file);

    // 檔案 → 畫布內的寫法（以 / 分隔的相對路徑）；不在基準資料夾底下時回傳空字串
    std::wstring CanvasFilePath(std::filesystem::path const& base, std::filesystem::path const& file);

    // 基準資料夾底下的 Markdown 與圖片（略過隱藏項目）。會走訪整個資料夾，請在背景執行緒呼叫
    std::vector<std::wstring> ListCanvasFiles(std::filesystem::path const& base);
}
