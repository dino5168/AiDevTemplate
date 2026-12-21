#include "pch.h"
#include "Core/TextFile.h"

#include <fstream>
#include <iterator>

namespace
{
    constexpr std::uintmax_t MaxFileSize = 20ull * 1024 * 1024;

    std::wstring Decode(std::string_view bytes, UINT codePage, DWORD flags)
    {
        if (bytes.empty()) return {};
        int len = MultiByteToWideChar(codePage, flags, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
        if (len <= 0) return {};
        std::wstring out(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(codePage, flags, bytes.data(), static_cast<int>(bytes.size()), out.data(), len);
        return out;
    }

    std::wstring LastErrorMessage(std::wstring const& prefix)
    {
        return prefix + L"（錯誤碼 " + std::to_wstring(GetLastError()) + L"）";
    }
}

namespace Core::TextFile
{
    LoadResult Load(std::filesystem::path const& path)
    {
        LoadResult r;
        std::error_code ec;
        auto size = std::filesystem::file_size(path, ec);
        if (ec)
        {
            r.error = L"無法讀取檔案大小";
            return r;
        }
        if (size > MaxFileSize)
        {
            r.error = L"檔案超過 20 MB，無法在編輯器中開啟";
            return r;
        }

        std::ifstream in(path, std::ios::binary);
        if (!in)
        {
            r.error = L"無法開啟檔案";
            return r;
        }
        std::string bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());

        std::wstring text;
        if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
            static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF)
        {
            r.format.utf8Bom = true;
            text = Decode(std::string_view(bytes).substr(3), CP_UTF8, 0);
        }
        else if (bytes.size() >= 2 && static_cast<unsigned char>(bytes[0]) == 0xFF &&
                 static_cast<unsigned char>(bytes[1]) == 0xFE)
        {
            // UTF-16 LE：讀入後存檔會轉為 UTF-8（附 BOM 以保留 Unicode 標記）
            r.format.utf8Bom = true;
            text.assign(reinterpret_cast<wchar_t const*>(bytes.data() + 2), (bytes.size() - 2) / sizeof(wchar_t));
        }
        else
        {
            text = Decode(bytes, CP_UTF8, MB_ERR_INVALID_CHARS);
            if (text.empty() && !bytes.empty())
            {
                // 不是合法 UTF-8，改用系統字碼頁（例如 Big5）
                text = Decode(bytes, CP_ACP, 0);
            }
        }

        // 偵測原檔換行，並正規化成 '\r'
        r.format.crlf = text.find(L"\r\n") != std::wstring::npos || text.find(L'\n') == std::wstring::npos;
        r.text.reserve(text.size());
        for (size_t i = 0; i < text.size(); ++i)
        {
            wchar_t c = text[i];
            if (c == L'\r')
            {
                r.text.push_back(L'\r');
                if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            }
            else if (c == L'\n')
            {
                r.text.push_back(L'\r');
            }
            else
            {
                r.text.push_back(c);
            }
        }
        r.ok = true;
        return r;
    }

    bool Save(std::filesystem::path const& path, std::wstring_view text, Format const& format, std::wstring& error)
    {
        std::wstring normalized;
        normalized.reserve(text.size() + text.size() / 20);
        for (size_t i = 0; i < text.size(); ++i)
        {
            wchar_t c = text[i];
            if (c == L'\r' || c == L'\n')
            {
                if (c == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n') ++i;
                if (format.crlf) normalized.push_back(L'\r');
                normalized.push_back(L'\n');
            }
            else
            {
                normalized.push_back(c);
            }
        }

        std::string bytes;
        if (format.utf8Bom) bytes = "\xEF\xBB\xBF";
        if (!normalized.empty())
        {
            int len = WideCharToMultiByte(CP_UTF8, 0, normalized.data(), static_cast<int>(normalized.size()), nullptr, 0, nullptr, nullptr);
            size_t offset = bytes.size();
            bytes.resize(offset + static_cast<size_t>(len));
            WideCharToMultiByte(CP_UTF8, 0, normalized.data(), static_cast<int>(normalized.size()), bytes.data() + offset, len, nullptr, nullptr);
        }

        // 先寫暫存檔再取代，避免寫到一半失敗而毀損原檔
        auto temp = path;
        temp += L".mdshell-tmp";
        {
            wil::unique_hfile file(CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
            if (!file)
            {
                error = LastErrorMessage(L"無法建立暫存檔");
                return false;
            }
            DWORD written = 0;
            if (!bytes.empty() &&
                (!WriteFile(file.get(), bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) || written != bytes.size()))
            {
                error = LastErrorMessage(L"寫入失敗");
                file.reset();
                DeleteFileW(temp.c_str());
                return false;
            }
        }
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            error = LastErrorMessage(L"無法取代原檔");
            DeleteFileW(temp.c_str());
            return false;
        }
        return true;
    }
}
