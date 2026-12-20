#pragma once

#include <filesystem>
#include <string>

namespace TextFile
{
    // 讀入文字檔時偵測到的格式，存檔時沿用，避免改變原檔編碼與換行。
    struct Format
    {
        bool utf8Bom{ false };
        bool crlf{ true };
    };

    struct LoadResult
    {
        bool ok{ false };
        std::wstring text;      // 換行已正規化為 '\r'（WinUI TextBox 的內部格式）
        Format format;
        std::wstring error;
    };

    LoadResult Load(std::filesystem::path const& path);

    // text 使用 '\r' 換行；依 format 寫出 CRLF 或 LF，UTF-8 編碼。
    bool Save(std::filesystem::path const& path, std::wstring_view text, Format const& format, std::wstring& error);
}
