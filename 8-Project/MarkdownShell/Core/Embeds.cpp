#include "pch.h"
#include "Core/Embeds.h"
#include "Core/FileUrl.h"
#include "Core/Text.h"

#include <set>

namespace fs = std::filesystem;

namespace Core
{
    namespace
    {
        std::optional<fs::path> FindFileUnder(fs::path const& folder, std::wstring const& name)
        {
            if (folder.empty()) return std::nullopt;
            static const std::set<std::wstring> skipped = { L".git", L".vs", L"node_modules", L"packages", L"x64", L"arm64", L"bin", L"obj" };
            constexpr int MaxEntries = 20000;

            auto wanted = Lower(name);
            std::error_code ec;
            fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
            int visited = 0;
            for (fs::recursive_directory_iterator end; !ec && it != end && visited < MaxEntries; it.increment(ec), ++visited)
            {
                std::error_code dirEc;
                if (it->is_directory(dirEc))
                {
                    if (skipped.contains(Lower(it->path().filename().wstring()))) it.disable_recursion_pending();
                    continue;
                }
                if (Lower(it->path().filename().wstring()) == wanted) return it->path();
            }
            return std::nullopt;
        }
    }

    std::vector<std::wstring> FindEmbeds(std::wstring const& text)
    {
        std::vector<std::wstring> names;
        size_t pos = 0;
        while ((pos = text.find(L"![[", pos)) != std::wstring::npos)
        {
            auto end = text.find(L"]]", pos + 3);
            if (end == std::wstring::npos) break;
            auto inner = text.substr(pos + 3, end - pos - 3);
            pos = end + 2;
            if (inner.find_first_of(L"\r\n") != std::wstring::npos) continue;
            auto bar = inner.find(L'|');
            auto target = Trim(bar == std::wstring::npos ? inner : inner.substr(0, bar));
            auto hash = target.find(L'#');
            if (hash != std::wstring::npos) target = Trim(target.substr(0, hash));
            if (!target.empty()) names.push_back(target);
        }
        return names;
    }

    void EmbedResolver::SetFolders(fs::path const& root, fs::path const& docFolder)
    {
        if (root == m_root && docFolder == m_docFolder) return;
        m_root = root;
        m_docFolder = docFolder;
        m_cache.clear();
    }

    void EmbedResolver::Clear()
    {
        m_cache.clear();
    }

    std::wstring EmbedResolver::Resolve(std::wstring const& name)
    {
        if (auto it = m_cache.find(name); it != m_cache.end()) return it->second;

        fs::path relative(name);
        std::error_code ec;
        std::optional<fs::path> found;
        for (auto const& base : { m_docFolder, m_root })
        {
            if (!base.empty() && fs::is_regular_file(base / relative, ec))
            {
                found = base / relative;
                break;
            }
        }
        if (!found) found = FindFileUnder(m_docFolder, relative.filename().wstring());
        if (!found && m_root != m_docFolder) found = FindFileUnder(m_root, relative.filename().wstring());

        auto url = found ? FileToUrl(*found) : std::wstring();
        m_cache[name] = url;
        return url;
    }
}
