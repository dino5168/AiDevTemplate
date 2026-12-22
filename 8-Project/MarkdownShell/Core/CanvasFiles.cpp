#include "pch.h"
#include "Core/CanvasFiles.h"
#include "Core/PathUtil.h"

namespace fs = std::filesystem;

namespace Core
{
    fs::path CanvasBase(fs::path const& canvas, fs::path const& root)
    {
        std::error_code ec;
        auto folder = canvas.parent_path();
        for (auto current = folder; !current.empty(); current = current.parent_path())
        {
            if (fs::is_directory(current / L".obsidian", ec)) return current;
            if (current == current.parent_path()) break;   // 磁碟根目錄
        }
        return IsUnder(canvas, root) ? root : folder;
    }

    std::optional<fs::path> ResolveCanvasFile(fs::path const& base, std::wstring const& file)
    {
        if (file.empty()) return std::nullopt;
        auto path = (base / file).lexically_normal();
        std::error_code ec;
        if (!IsUnder(path, base) || !fs::is_regular_file(path, ec)) return std::nullopt;
        return path;
    }

    std::wstring CanvasFilePath(fs::path const& base, fs::path const& file)
    {
        if (!IsUnder(file, base)) return {};
        return file.lexically_normal().lexically_relative(base.lexically_normal()).generic_wstring();
    }

    std::vector<std::wstring> ListCanvasFiles(fs::path const& base)
    {
        constexpr int MaxEntries = 50000;
        std::vector<std::wstring> files;
        std::error_code ec;
        fs::recursive_directory_iterator it(base, fs::directory_options::skip_permission_denied, ec);
        int visited = 0;
        for (fs::recursive_directory_iterator end; !ec && it != end && visited < MaxEntries; it.increment(ec), ++visited)
        {
            std::error_code entryEc;
            if (IsHiddenEntry(it->path()))
            {
                if (it->is_directory(entryEc)) it.disable_recursion_pending();
                continue;
            }
            if (it->is_regular_file(entryEc) && (IsMarkdown(it->path()) || IsImage(it->path())))
            {
                files.push_back(CanvasFilePath(base, it->path()));
            }
        }
        std::ranges::sort(files);
        return files;
    }
}
