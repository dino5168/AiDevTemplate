#include "pch.h"
#include "Core/BinaryFile.h"

#include <fstream>

namespace fs = std::filesystem;

namespace Core
{
    std::expected<std::vector<std::uint8_t>, std::wstring> ReadBinaryFile(fs::path const& path)
    {
        std::error_code ec;
        auto size = fs::file_size(path, ec);
        if (ec) return std::unexpected(L"找不到檔案或無法讀取");
        if (size > MaxBinaryFileSize) return std::unexpected(L"檔案太大（超過 256 MB）");

        std::ifstream in(path, std::ios::binary);
        if (!in) return std::unexpected(L"無法開啟檔案（可能正被其他程式使用）");
        std::vector<std::uint8_t> bytes(static_cast<size_t>(size));
        if (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))
        {
            return std::unexpected(L"讀取檔案失敗");
        }
        return bytes;
    }
}
