#include "pch.h"
#include "Core/SiteUrl.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"

namespace fs = std::filesystem;
using winrt::Windows::Foundation::Uri;

namespace Core
{
    std::wstring FileToSiteUrl(fs::path const& file, fs::path const& root)
    {
        if (!IsUnder(file, root)) return {};
        std::wstring url = SitePrefix;
        bool first = true;
        for (auto const& part : file.lexically_normal().lexically_relative(root.lexically_normal()))
        {
            if (!first) url += L"/";
            url += std::wstring(Uri::EscapeComponent(part.wstring()));
            first = false;
        }
        return url;
    }

    std::optional<fs::path> SiteUrlToFile(std::wstring const& url, fs::path const& root)
    {
        std::wstring prefix = SitePrefix;
        if (root.empty() || Lower(url.substr(0, prefix.size())) != prefix) return std::nullopt;
        auto rest = url.substr(prefix.size());
        rest = rest.substr(0, rest.find_first_of(L"?#"));

        fs::path file = root;
        size_t start = 0;
        while (start < rest.size())
        {
            auto slash = rest.find(L'/', start);
            auto part = std::wstring(Uri::UnescapeComponent(
                rest.substr(start, slash == std::wstring::npos ? std::wstring::npos : slash - start)));
            if (part == L"..") return std::nullopt;
            if (!part.empty() && part != L".")
            {
                if (part.find_first_of(L"\\:") != std::wstring::npos) return std::nullopt;   // 編碼過的 \ 或磁碟代號
                file /= part;
            }
            if (slash == std::wstring::npos) break;
            start = slash + 1;
        }
        if (rest.empty() || rest.back() == L'/') file /= L"index.html";
        file = file.lexically_normal();
        if (!IsUnder(file, root)) return std::nullopt;
        return file;
    }

    std::wstring UrlFragment(std::wstring const& url)
    {
        auto hash = url.find(L'#');
        return hash == std::wstring::npos ? std::wstring() : url.substr(hash);
    }
}
