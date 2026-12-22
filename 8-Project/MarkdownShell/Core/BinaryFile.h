#pragma once
// 職責：整個二進位檔讀進記憶體（圖片檢視用，讀完就關檔，不會鎖住檔案）、寫入二進位檔（匯出 PNG）。
// 依賴：無

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace Core
{
    constexpr std::uintmax_t MaxBinaryFileSize = 256ull * 1024 * 1024;

    // 失敗時回傳給使用者看的原因；超過 MaxBinaryFileSize 視為失敗
    std::expected<std::vector<std::uint8_t>, std::wstring> ReadBinaryFile(std::filesystem::path const& path);

    // 覆寫整個檔案；失敗時回傳給使用者看的原因
    std::expected<void, std::wstring> WriteBinaryFile(std::filesystem::path const& path, std::span<std::uint8_t const> bytes);
}
