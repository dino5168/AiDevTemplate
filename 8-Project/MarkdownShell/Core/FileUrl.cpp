#include "pch.h"
#include "Core/FileUrl.h"
#include "Core/Text.h"

namespace fs = std::filesystem;
using winrt::Windows::Foundation::Uri;

namespace Core
{
    std::wstring FileToFileUri(fs::path const& file)
    {
        return L"file:///" + FileToUrl(file).substr(std::wstring_view(FilesPrefix).size());
    }

    std::wstring FileToUrl(fs::path const& file)
    {
        std::wstring url = FilesPrefix;
        bool first = true;
        for (auto const& part : file.lexically_normal())
        {
            auto s = part.wstring();
            if (s.empty() || s == L"\\" || s == L"/") continue;
            if (!first) url += L"/";
            url += first ? s : std::wstring(Uri::EscapeComponent(s));   // 磁碟代號 C: 保持原樣
            first = false;
        }
        return url;
    }

    std::optional<fs::path> UrlToFile(std::wstring const& url)
    {
        std::wstring prefix = FilesPrefix;
        if (Lower(url.substr(0, prefix.size())) != prefix) return std::nullopt;
        auto rest = url.substr(prefix.size());
        rest = rest.substr(0, rest.find_first_of(L"?#"));

        fs::path file;
        size_t start = 0;
        bool first = true;
        while (start <= rest.size())
        {
            auto slash = rest.find(L'/', start);
            auto part = std::wstring(Uri::UnescapeComponent(
                rest.substr(start, slash == std::wstring::npos ? std::wstring::npos : slash - start)));
            if (first)
            {
                if (part.size() != 2 || part[1] != L':') return std::nullopt;   // 只接受 C: 這種磁碟代號開頭
                file = part + L"\\";
                first = false;
            }
            else if (!part.empty())
            {
                file /= part;
            }
            if (slash == std::wstring::npos) break;
            start = slash + 1;
        }
        if (first) return std::nullopt;
        return file.lexically_normal();
    }

    std::wstring ContentTypeFor(fs::path const& file)
    {
        static const std::unordered_map<std::wstring, std::wstring> types = {
            { L".png", L"image/png" }, { L".jpg", L"image/jpeg" }, { L".jpeg", L"image/jpeg" }, { L".jfif", L"image/jpeg" }, { L".gif", L"image/gif" },
            { L".bmp", L"image/bmp" }, { L".webp", L"image/webp" }, { L".svg", L"image/svg+xml" }, { L".ico", L"image/x-icon" },
            { L".avif", L"image/avif" }, { L".mp4", L"video/mp4" }, { L".webm", L"video/webm" }, { L".mp3", L"audio/mpeg" },
            // 網頁分頁用：文字類一律宣告 UTF-8；js 要正確的 MIME 才能當 ES module 載入
            { L".html", L"text/html; charset=utf-8" }, { L".htm", L"text/html; charset=utf-8" },
            { L".css", L"text/css; charset=utf-8" }, { L".js", L"text/javascript; charset=utf-8" },
            { L".mjs", L"text/javascript; charset=utf-8" }, { L".json", L"application/json; charset=utf-8" },
            { L".map", L"application/json; charset=utf-8" }, { L".txt", L"text/plain; charset=utf-8" },
            { L".md", L"text/plain; charset=utf-8" }, { L".xml", L"application/xml; charset=utf-8" },
            { L".wasm", L"application/wasm" }, { L".woff", L"font/woff" }, { L".woff2", L"font/woff2" },
            { L".ttf", L"font/ttf" }, { L".otf", L"font/otf" }, { L".pdf", L"application/pdf" }, { L".wav", L"audio/wav" } };
        auto it = types.find(Lower(file.extension().wstring()));
        return it == types.end() ? L"application/octet-stream" : it->second;
    }

    bool IsWebUrl(std::wstring const& url)
    {
        auto lower = Lower(url);
        return lower.starts_with(L"https://") || lower.starts_with(L"http://");
    }
}
