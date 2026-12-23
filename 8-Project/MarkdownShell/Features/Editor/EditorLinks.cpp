#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/LinkUpdate.h"
#include "Core/PathUtil.h"

// 檔案改名／搬移後更新 Markdown 內的連結：開啟中的文件在這裡直接改（保留未儲存的編輯），其餘檔案在背景改寫。

using namespace winrt;
namespace fs = std::filesystem;

namespace Features
{
    fire_and_forget Editor::UpdateLinks(fs::path root, fs::path from, fs::path to)
    {
        auto self = shared_from_this();
        LinkJob next{ .move = { std::move(root), std::move(from), std::move(to) } };
        if (UpdateActiveLinks(next.move, next.result)) next.handled.push_back(m_currentFile);
        for (auto& [id, stash] : m_stashed)
        {
            if (UpdateStashLinks(id, stash, next.move, next.result)) next.handled.push_back(stash.file);
        }

        // 連續改名時依序處理，後一次才會看到前一次改過的內容
        m_linkJobs.push_back(std::move(next));
        if (m_linkJobs.size() > 1) co_return;
        winrt::apartment_context ui;
        while (!m_linkJobs.empty())
        {
            auto job = m_linkJobs.front();
            co_await winrt::resume_background();
            auto files = Core::UpdateLinksInFolder(job.move, job.handled);
            co_await ui;
            m_linkJobs.pop_front();

            int updated = job.result.updated + files.updated;
            auto failed = job.result.failed;
            failed.insert(failed.end(), files.failed.begin(), files.failed.end());
            if (!failed.empty())
            {
                m_hooks.status(L"有 " + std::to_wstring(failed.size()) + L" 個檔案無法更新連結：" + failed.front());
            }
            else if (updated > 0)
            {
                m_hooks.status(L"「" + job.move.to.filename().wstring() + L"」：已更新 " + std::to_wstring(updated) + L" 個 Markdown 檔的連結");
            }
        }
    }

    // 改寫磁碟上的版本（saved＝上次載入或存檔的內容）。磁碟已被別人改過或檔案不在時不寫，回傳 false
    bool Editor::SaveLinks(fs::path const& file, std::wstring& saved, std::optional<fs::file_time_type>& time,
        Core::TextFile::Format const& format, Core::LinkMove const& move, Core::LinkUpdateResult& result)
    {
        std::error_code ec;
        if (!fs::is_regular_file(file, ec) || Core::WriteTime(file) != time) return false;
        auto updated = Core::UpdateLinks(saved, file, move);
        if (!updated) return true;
        std::wstring error;
        if (!Core::TextFile::Save(file, *updated, format, error))
        {
            result.failed.push_back(file.filename().wstring());
            return true;
        }
        saved = std::move(*updated);
        time = Core::WriteTime(file);
        ++result.updated;
        return true;
    }

    // 回傳 true 代表這份文件已處理，背景不必再改
    bool Editor::UpdateActiveLinks(Core::LinkMove const& move, Core::LinkUpdateResult& result)
    {
        if (!Core::IsMarkdown(m_currentFile)) return false;
        auto saved = m_savedText;
        bool handled = SaveLinks(m_currentFile, saved, m_fileTime, m_format, move, result);
        if (!m_dirty)
        {
            if (saved != m_savedText) Reload({ .ok = true, .text = saved, .format = m_format });
            return handled;   // false：由背景改檔案，再經外部修改偵測重新載入
        }

        m_savedText = saved;
        if (auto updated = Core::UpdateLinks(Text(), m_currentFile, move))
        {
            int caret = m_views.editor.SelectionStart();
            ReplaceText(*updated);
            m_views.editor.SelectionStart(std::min(caret, static_cast<int>(m_views.editor.Text().size())));
        }
        return true;
    }

    bool Editor::UpdateStashLinks(int id, Stash& stash, Core::LinkMove const& move, Core::LinkUpdateResult& result)
    {
        if (!Core::IsMarkdown(stash.file)) return false;
        bool handled = SaveLinks(stash.file, stash.savedText, stash.fileTime, stash.format, move, result);
        if (!stash.dirty)
        {
            stash.text = stash.savedText;
            return handled;
        }
        if (auto updated = Core::UpdateLinks(stash.text, stash.file, move)) stash.text = std::move(*updated);
        m_hooks.infoChanged(id, stash.file, true);
        return true;
    }
}
