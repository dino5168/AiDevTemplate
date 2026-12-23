#include "pch.h"
#include "Core/ImageLink.h"
#include "Core/FileUrl.h"
#include "Core/LinkUpdate.h"
#include "Core/PathUtil.h"

namespace fs = std::filesystem;

namespace Core
{
    namespace
    {
        constexpr wchar_t ImageFolder[] = L"images";

        // 不在文件資料夾或開啟的資料夾內（預覽讀不到）、或不同磁碟時回傳空字串
        std::wstring RelativeLink(fs::path const& file, fs::path const& folder, fs::path const& root)
        {
            if (!IsUnder(file, folder) && (root.empty() || !IsUnder(file, root))) return {};
            auto relative = file.lexically_relative(folder);
            return relative.is_absolute() ? std::wstring() : relative.generic_wstring();
        }

        // 複製到 folder/images，回傳相對路徑；失敗回傳空字串
        std::wstring CopyToImages(fs::path const& file, fs::path const& folder)
        {
            std::error_code ec;
            fs::create_directories(folder / ImageFolder, ec);
            if (ec) return {};
            auto target = UniqueName(folder / ImageFolder, file.stem().wstring(), file.extension().wstring());
            if (!fs::copy_file(file, target, ec) || ec) return {};
            return target.lexically_relative(folder).generic_wstring();
        }
    }

    bool IsLinkableImage(fs::path const& p)
    {
        return ContentTypeFor(p).starts_with(L"image/");
    }

    ImageLinks LinkImages(fs::path const& document, fs::path const& root, std::vector<fs::path> const& files)
    {
        ImageLinks result;
        auto folder = document.parent_path().lexically_normal();
        int linked = 0, copied = 0, skipped = 0;
        std::wstring failed;
        for (auto const& source : files)
        {
            std::error_code ec;
            auto file = source.lexically_normal();
            if (!IsLinkableImage(file) || !fs::is_regular_file(file, ec))
            {
                ++skipped;
                continue;
            }
            auto link = RelativeLink(file, folder, root.lexically_normal());
            if (link.empty())
            {
                link = CopyToImages(file, folder);
                if (link.empty())
                {
                    failed += (failed.empty() ? L"" : L"、") + file.filename().wstring();
                    continue;
                }
                ++copied;
            }
            ++linked;
            if (!result.markdown.empty()) result.markdown += L'\n';
            result.markdown += L"![](" + EncodeLinkPath(link) + L")";
        }

        auto add = [&](std::wstring const& text) { result.message += (result.message.empty() ? L"" : L"；") + text; };
        if (linked > 0) add(L"已插入 " + std::to_wstring(linked) + L" 張圖片");
        if (copied > 0) add(L"複製了 " + std::to_wstring(copied) + L" 張到 " + (folder / ImageFolder).wstring());
        if (!failed.empty()) add(L"無法複製：" + failed);
        if (skipped > 0) add(L"略過 " + std::to_wstring(skipped) + L" 個項目（只能插入圖片檔）");
        return result;
    }
}
