#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/PathUtil.h"
#include "Ui/Dialog.h"
#include "Ui/XamlHelpers.h"

// Editor 的多文件：每個分頁一份文件，共用同一個 TextBox。非作用中的文件存在 m_stashed，
// 切換時把目前內容（文字、捲動、游標、歷史）存回去，再載入另一份。

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
namespace fs = std::filesystem;

namespace Features
{
    namespace
    {
        bool IsSameOrUnder(fs::path const& file, fs::path const& path)
        {
            return !file.empty() && (Core::SamePath(file, path) || Core::IsUnder(file, path));
        }

        // path 被搬到 to 之後，file 的新位置；不受影響時回傳原值
        fs::path Remap(fs::path const& file, fs::path const& from, fs::path const& to)
        {
            if (file.empty()) return file;
            if (Core::SamePath(file, from)) return to;
            if (Core::IsUnder(file, from)) return to / file.lexically_relative(from);
            return file;
        }
    }

    void Editor::SwitchTo(int id)
    {
        if (id == m_activeId) return;
        if (m_activeId != 0) m_stashed[m_activeId] = TakeActive();
        m_activeId = id;

        if (auto it = m_stashed.find(id); it != m_stashed.end())
        {
            auto stash = std::move(it->second);
            m_stashed.erase(it);
            RestoreActive(std::move(stash));
            CheckExternalChange();   // 非作用中時不檢查外部修改，切回來時補檢查
        }
        else
        {
            m_history.clear();
            m_historyIndex = 0;
            ShowEmpty();
        }
        NotifyHistory();
    }

    Editor::Stash Editor::TakeActive()
    {
        Stash s;
        s.file = m_currentFile;
        s.fileTime = m_fileTime;
        s.fileMissing = m_fileMissing;
        s.format = m_format;
        s.savedText = m_savedText;
        s.text = Text();
        s.dirty = m_dirty;
        s.scroll = m_scroller ? m_scroller.VerticalOffset() : 0;
        s.caret = m_views.editor.SelectionStart();
        s.history = std::move(m_history);
        s.historyIndex = m_historyIndex;
        m_history.clear();
        m_historyIndex = 0;
        return s;
    }

    void Editor::RestoreActive(Stash s)
    {
        m_currentFile = s.file;   // 先設定，TextChanged 才會以這份文件比對
        m_fileTime = s.fileTime;
        m_fileMissing = s.fileMissing;
        m_format = s.format;
        m_savedText = std::move(s.savedText);
        m_history = std::move(s.history);
        m_historyIndex = s.historyIndex;

        auto editor = m_views.editor;
        editor.Text(s.text);
        bool editable = !m_currentFile.empty() && !IsViewOnly();
        editor.IsReadOnly(!editable);
        m_views.saveButton.IsEnabled(editable);
        m_views.title.Text(m_currentFile.empty() ? L"" : m_currentFile.filename().wstring());
        m_dirty = !s.dirty;   // 強制 SetDirty 更新標記與標題
        SetDirty(s.dirty);
        editor.SelectionStart(std::min(s.caret, static_cast<int>(editor.Text().size())));
        m_hooks.documentChanged(true);

        // 等 TextBox 重新排版後才能捲到原位置
        double offset = s.scroll;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().TryEnqueue(
            winrt::Microsoft::UI::Dispatching::DispatcherQueuePriority::Low, Ui::Weak(this, [offset](Editor& self)
        {
            if (self.m_scroller) self.m_scroller.ChangeView(nullptr, winrt::Windows::Foundation::IReference<double>(offset), nullptr, true);
        }));
    }

    int Editor::DocumentWith(fs::path const& file) const
    {
        if (file.empty()) return 0;
        if (m_activeId != 0 && !m_currentFile.empty() && Core::SamePath(m_currentFile, file)) return m_activeId;
        for (auto const& [id, stash] : m_stashed)
        {
            if (!stash.file.empty() && Core::SamePath(stash.file, file)) return id;
        }
        return 0;
    }

    fs::path Editor::FileOf(int id) const
    {
        if (id == m_activeId) return m_currentFile;
        auto it = m_stashed.find(id);
        return it == m_stashed.end() ? fs::path{} : it->second.file;
    }

    winrt::Windows::Foundation::IAsyncOperation<bool> Editor::ConfirmCloseAsync(int id)
    {
        auto self = shared_from_this();
        if (id == m_activeId) co_return co_await ConfirmDiscardAsync();
        co_return co_await ConfirmStashAsync(id);
    }

    winrt::Windows::Foundation::IAsyncOperation<bool> Editor::ConfirmStashAsync(int id)
    {
        auto self = shared_from_this();
        auto it = m_stashed.find(id);
        if (it == m_stashed.end() || !it->second.dirty) co_return true;
        if (Ui::IsDialogOpen()) co_return false;

        auto name = it->second.file.filename().wstring();
        auto result = co_await Ui::ShowDialogAsync(m_views.editor.XamlRoot(), {
            .title = L"尚未儲存",
            .content = L"「" + name + L"」有未儲存的變更，要先儲存嗎？",
            .primary = L"儲存",
            .secondary = L"不儲存",
            .close = L"取消",
            .defaultButton = ContentDialogButton::Primary });

        if (result == ContentDialogResult::Secondary) co_return true;
        if (result != ContentDialogResult::Primary) co_return false;

        it = m_stashed.find(id);   // 對話框期間可能已變動
        if (it == m_stashed.end()) co_return true;
        auto& s = it->second;
        std::wstring error;
        if (!Core::TextFile::Save(s.file, s.text, s.format, error))
        {
            m_hooks.status(L"儲存失敗：" + error);
            co_return false;
        }
        s.savedText = s.text;
        s.fileTime = Core::WriteTime(s.file);
        s.fileMissing = false;
        s.dirty = false;
        m_hooks.infoChanged(id, s.file, false);
        m_hooks.status(L"已儲存 " + name);
        co_return true;
    }

    void Editor::Drop(int id)
    {
        if (id != m_activeId)
        {
            m_stashed.erase(id);
            return;
        }
        // 接著會切到其他分頁（SwitchTo），這裡只放掉狀態，不更新畫面
        m_activeId = 0;
        m_currentFile.clear();
        m_savedText.clear();
        m_dirty = false;
        m_history.clear();
        m_historyIndex = 0;
    }

    winrt::Windows::Foundation::IAsyncOperation<bool> Editor::ConfirmDiscardAllAsync()
    {
        auto self = shared_from_this();
        if (!co_await ConfirmDiscardAsync()) co_return false;
        std::vector<int> ids;
        for (auto const& [id, stash] : m_stashed)
        {
            if (stash.dirty) ids.push_back(id);
        }
        for (int id : ids)
        {
            if (!co_await ConfirmStashAsync(id)) co_return false;
        }
        co_return true;
    }

    bool Editor::AnyDirty() const
    {
        if (m_dirty) return true;
        return std::ranges::any_of(m_stashed, [](auto const& entry) { return entry.second.dirty; });
    }

    void Editor::GoBack()
    {
        if (m_historyIndex > 0 && m_historyIndex < m_history.size()) Navigate(m_history[m_historyIndex - 1], HistoryMove::Back);
    }

    void Editor::GoForward()
    {
        if (m_historyIndex + 1 < m_history.size()) Navigate(m_history[m_historyIndex + 1], HistoryMove::Forward);
    }

    void Editor::OnPathMoved(fs::path const& from, fs::path const& to)
    {
        for (auto& [id, s] : m_stashed)
        {
            for (auto& entry : s.history) entry = Remap(entry, from, to);
            auto moved = Remap(s.file, from, to);
            if (moved == s.file) continue;
            s.file = moved;
            m_hooks.infoChanged(id, s.file, s.dirty);
        }
        for (auto& entry : m_history) entry = Remap(entry, from, to);

        auto moved = Remap(m_currentFile, from, to);
        if (moved == m_currentFile) return;
        m_currentFile = moved;
        m_views.title.Text(m_currentFile.filename().wstring());
        UpdateTitle();
        NotifyInfo();
        m_hooks.documentChanged(false);
    }

    void Editor::OnPathDeleted(fs::path const& path)
    {
        for (auto& [id, s] : m_stashed)
        {
            if (!IsSameOrUnder(s.file, path)) continue;
            s.file.clear();
            s.text.clear();
            s.savedText.clear();
            s.dirty = false;
            s.fileTime.reset();
            m_hooks.infoChanged(id, s.file, false);
        }
        if (IsSameOrUnder(m_currentFile, path)) ShowEmpty();   // 保留歷史，← 可以回到其他檔案
    }

    std::wstring Editor::UnsavedFileUnder(fs::path const& path) const
    {
        if (m_dirty && IsSameOrUnder(m_currentFile, path)) return m_currentFile.filename().wstring();
        for (auto const& [id, s] : m_stashed)
        {
            if (s.dirty && IsSameOrUnder(s.file, path)) return s.file.filename().wstring();
        }
        return {};
    }

    void Editor::NotifyInfo()
    {
        if (m_activeId != 0) m_hooks.infoChanged(m_activeId, m_currentFile, m_dirty);
    }

    void Editor::NotifyHistory()
    {
        bool canBack = m_historyIndex > 0 && m_historyIndex < m_history.size();
        bool canForward = m_historyIndex + 1 < m_history.size();
        m_hooks.historyChanged(canBack, canForward);
    }
}
