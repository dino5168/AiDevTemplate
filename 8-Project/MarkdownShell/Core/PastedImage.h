#pragma once
// 職責：貼上的圖片：存到文件旁的 images 資料夾（檔名仿 Obsidian：Pasted image 日期時間.png），並產生要插入的 Markdown。
// 依賴：Core/BinaryFile

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>

namespace Core
{
    // 回傳要插入的 ![](images/...)；失敗時回傳給使用者看的原因
    std::expected<std::wstring, std::wstring> SavePastedImage(std::filesystem::path const& document, std::span<std::uint8_t const> png);
}
