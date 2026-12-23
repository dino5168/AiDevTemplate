#include "pch.h"
#include "Core/LinkUpdate.h"
#include "Core/Embeds.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Core/TextFile.h"

namespace fs = std::filesystem;

namespace Core
{
    namespace
    {
        bool IsNewline(wchar_t c) { return c == L'\r' || c == L'\n'; }

        // 連結網址 → 相對路徑；%XX 不合法時原樣回傳
        std::wstring Decode(std::wstring const& url)
        {
            std::wstring plain;
            for (size_t i = 0; i < url.size(); ++i)
            {
                if (url[i] == L'\\' && i + 1 < url.size() && url[i + 1] < 128 && iswpunct(url[i + 1])) ++i;   // Markdown 的跳脫字元
                plain += url[i];
            }
            try
            {
                return std::wstring(winrt::Windows::Foundation::Uri::UnescapeComponent(plain));
            }
            catch (winrt::hresult_error const&)
            {
                return plain;
            }
        }

        // 只編碼會破壞連結的字元，中文保持可讀（與貼上圖片的寫法一致）；angled＝<網址> 寫法，可以有空白與括號
        std::wstring Encode(std::wstring const& path, bool angled)
        {
            std::wstring url;
            for (wchar_t c : path)
            {
                if (c == L'%') url += L"%25";
                else if (c == L'#') url += L"%23";
                else if (!angled && c == L' ') url += L"%20";
                else if (!angled && c == L'(') url += L"%28";
                else if (!angled && c == L')') url += L"%29";
                else url += c;
            }
            return url;
        }

        class LinkRewriter
        {
        public:
            LinkRewriter(std::wstring const& text, fs::path const& document, LinkMove const& move)
                : m_text(text), m_move(move), m_folder(document.parent_path()),
                  m_oldFolder(MovedPath(document, move.to, move.from).parent_path())
            {
                m_embeds.SetFolders(move.root, m_folder);
            }

            std::optional<std::wstring> Run()
            {
                size_t pos = 0;
                while (pos < m_text.size())
                {
                    size_t end = pos;
                    while (end < m_text.size() && !IsNewline(m_text[end])) ++end;
                    if (!InFence(pos, end)) ScanLine(pos, end);
                    pos = end + 1;
                }
                if (m_copied == 0) return std::nullopt;
                m_result.append(m_text, m_copied);
                return std::move(m_result);
            }

        private:
            // 這一行是否屬於 ``` 或 ~~~ 程式碼區塊（含開頭與結尾行）
            bool InFence(size_t pos, size_t end)
            {
                while (pos < end && (m_text[pos] == L' ' || m_text[pos] == L'\t' || m_text[pos] == L'>')) ++pos;
                wchar_t mark = pos < end ? m_text[pos] : L'\0';
                size_t run = pos;
                while (run < end && m_text[run] == mark) ++run;
                size_t length = mark == L'`' || mark == L'~' ? run - pos : 0;
                auto rest = Trim(m_text.substr(run, end - run));

                if (m_fenceLength == 0)
                {
                    if (length < 3 || (mark == L'`' && rest.contains(L'`'))) return false;
                    m_fence = mark;
                    m_fenceLength = length;
                }
                else if (mark == m_fence && length >= m_fenceLength && rest.empty())
                {
                    m_fenceLength = 0;
                }
                return true;
            }

            void ScanLine(size_t pos, size_t end)
            {
                while (pos < end)
                {
                    wchar_t c = m_text[pos];
                    if (c == L'\\') pos += 2;
                    else if (c == L'`') pos = SkipCode(pos, end);
                    else if (c == L'!' && m_text.compare(pos, 3, L"![[") == 0) pos = Embed(pos + 3, end);
                    else if (c == L']' && pos + 1 < end && m_text[pos + 1] == L'(') pos = Link(pos + 2, end);
                    else ++pos;
                }
            }

            size_t SkipCode(size_t pos, size_t end) const
            {
                auto runEnd = [&](size_t p) { while (p < end && m_text[p] == L'`') ++p; return p; };
                size_t open = runEnd(pos);
                for (size_t p = open; p < end;)
                {
                    if (m_text[p] != L'`') { ++p; continue; }
                    size_t close = runEnd(p);
                    if (close - p == open - pos) return close;
                    p = close;
                }
                return open;   // 沒有結尾：只是普通的反引號
            }

            size_t Link(size_t pos, size_t end)
            {
                while (pos < end && (m_text[pos] == L' ' || m_text[pos] == L'\t')) ++pos;
                bool angled = pos < end && m_text[pos] == L'<';
                if (angled) ++pos;
                size_t stop = pos;
                for (int depth = 0; stop < end; ++stop)
                {
                    wchar_t c = m_text[stop];
                    if (c == L'\\' && stop + 1 < end) ++stop;
                    else if (angled) { if (c == L'>') break; }
                    else if (c == L' ' || c == L'\t') break;
                    else if (c == L'(') ++depth;
                    else if (c == L')' && depth-- == 0) break;
                }
                if (stop >= end) return pos;   // 沒有結尾，不是連結

                auto url = m_text.substr(pos, stop - pos);
                auto suffix = std::min(url.find_first_of(L"?#"), url.size());
                auto path = url.substr(0, suffix);
                if (path.empty() || path[0] == L'/' || path.contains(L':')) return stop;   // 錨點、絕對路徑、網址
                if (auto updated = Relocate(Decode(path), m_oldFolder, m_folder))
                {
                    if (path.starts_with(L"./") && !updated->starts_with(L"../")) *updated = L"./" + *updated;
                    Replace(pos, pos + suffix, Encode(*updated, angled));
                }
                return stop;
            }

            size_t Embed(size_t pos, size_t end)
            {
                auto close = m_text.find(L"]]", pos);
                if (close == std::wstring::npos || close >= end) return pos;
                size_t stop = std::min(m_text.find_first_of(L"|#", pos), close);
                while (pos < stop && m_text[pos] == L' ') ++pos;
                while (stop > pos && m_text[stop - 1] == L' ') --stop;
                if (pos == stop) return close + 2;

                auto updated = RelocateEmbed(m_text.substr(pos, stop - pos));
                if (updated && !updated->contains(L'#') && !updated->contains(L"]]")) Replace(pos, stop, *updated);   // 這兩種名稱無法寫成嵌入
                return close + 2;
            }

            // 依預覽找嵌入檔案的順序（EmbedResolver）：文件的資料夾 → 開啟的資料夾 → 只比對檔名
            std::optional<std::wstring> RelocateEmbed(std::wstring const& name)
            {
                std::error_code ec;
                for (auto const& [before, after] : { std::pair{ m_oldFolder, m_folder }, std::pair{ m_move.root, m_move.root } })
                {
                    if (before.empty()) continue;
                    auto target = (before / name).lexically_normal();
                    if (MovedPath(target, m_move.from, m_move.to) != target) return Relocate(name, before, after);
                    if (fs::is_regular_file(target, ec)) return std::nullopt;
                }
                if (!SamePath(fs::path(name).filename(), m_move.from.filename()) || !fs::is_regular_file(m_move.to, ec)) return std::nullopt;
                if (!m_embeds.Resolve(name).empty()) return std::nullopt;   // 還找得到（只換資料夾，或有其他同名檔案）
                return (fs::path(name).parent_path() / m_move.to.filename()).generic_wstring();
            }

            // 原本相對於 before 的路徑，搬移後相對於 after 的寫法；不必改時回傳 nullopt
            std::optional<std::wstring> Relocate(std::wstring const& relative, fs::path const& before, fs::path const& after) const
            {
                auto target = (before / relative).lexically_normal();
                auto moved = MovedPath(target, m_move.from, m_move.to);
                if (moved == target && before == after) return std::nullopt;
                std::error_code ec;
                if (!fs::exists(moved, ec)) return std::nullopt;   // 本來就是失效的連結
                auto updated = moved.lexically_relative(after);
                if (updated.empty() || updated == fs::path(relative).lexically_normal()) return std::nullopt;
                return updated.generic_wstring();
            }

            void Replace(size_t pos, size_t end, std::wstring const& with)
            {
                m_result.append(m_text, m_copied, pos - m_copied);
                m_result += with;
                m_copied = end;
            }

            std::wstring const& m_text;
            LinkMove const& m_move;
            fs::path m_folder;
            fs::path m_oldFolder;   // 文件搬移前的資料夾
            EmbedResolver m_embeds;
            std::wstring m_result;
            size_t m_copied{ 0 };   // m_text 已處理到 m_result 的位置；0＝還沒有任何修改
            wchar_t m_fence{ L'\0' };
            size_t m_fenceLength{ 0 };
        };
    }

    std::optional<std::wstring> UpdateLinks(std::wstring const& text, fs::path const& document, LinkMove const& move)
    {
        return LinkRewriter(text, document, move).Run();
    }

    LinkUpdateResult UpdateLinksInFolder(LinkMove const& move, std::vector<fs::path> const& skip)
    {
        LinkUpdateResult result;
        if (move.root.empty()) return result;
        std::error_code ec;
        fs::recursive_directory_iterator it(move.root, fs::directory_options::skip_permission_denied, ec);
        for (fs::recursive_directory_iterator end; !ec && it != end; it.increment(ec))
        {
            auto const& path = it->path();
            std::error_code entryEc;
            if (it->is_directory(entryEc))
            {
                if (IsHiddenEntry(path)) it.disable_recursion_pending();
                continue;
            }
            if (!IsMarkdown(path) || IsHiddenEntry(path)) continue;
            if (std::ranges::any_of(skip, [&](fs::path const& file) { return SamePath(file, path); })) continue;

            auto loaded = TextFile::Load(path);
            if (!loaded.ok) continue;
            auto updated = UpdateLinks(loaded.text, path, move);
            if (!updated) continue;
            std::wstring error;
            if (TextFile::Save(path, *updated, loaded.format, error)) ++result.updated;
            else result.failed.push_back(path.filename().wstring());
        }
        return result;
    }
}
