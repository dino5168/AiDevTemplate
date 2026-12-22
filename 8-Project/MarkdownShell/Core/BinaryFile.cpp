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

    std::expected<void, std::wstring> WriteBinaryFile(fs::path const& path, std::span<std::uint8_t const> bytes)
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return std::unexpected(L"無法寫入檔案（可能正被其他程式使用，或沒有權限）");
        out.write(reinterpret_cast<char const*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
        out.close();   // 磁碟已滿等錯誤可能到關檔才發生
        if (!out) return std::unexpected(L"寫入檔案失敗");
        return {};
    }
}
