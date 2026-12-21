#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/PathUtil.h"
#include "Platform/Shell.h"
#include "Ui/Dialog.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
namespace fs = std::filesystem;

namespace Features
{
    std::shared_ptr<Editor> Editor::Create(Views views, Hooks hooks)
    {
        auto editor = std::shared_ptr<Editor>(new Editor(std::move(views), std::move(hooks)));
        editor->Attach();
        return editor;
    }

    Editor::Editor(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void Editor::Attach()
    {
        m_views.editor.TextChanged(Ui::Weak(this, [](Editor& self, auto&&, auto&&)
        {
            if (self.m_currentFile.empty()) return;
            // TextChanged 是非同步觸發的，直接比對內容判斷是否有變更最可靠
            self.SetDirty(self.m_views.editor.Text() != self.m_savedText);
            self.m_hooks.textEdited();
        }));
        m_views.editor.Loaded(Ui::Weak(this, [](Editor& self, auto&&, auto&&)
        {
            if (self.m_scroller) return;
            self.m_scroller = Ui::FindDescendant<ScrollViewer>(self.m_views.editor);
            if (!self.m_scroller) return;
            self.m_scroller.ViewChanged(Ui::Weak(&self, [](Editor& s, auto&&, auto&&) { s.m_hooks.scrolled(); }));
        }));

        m_recheckTimer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
        m_recheckTimer.Interval(std::chrono::milliseconds(300));
        m_recheckTimer.IsRepeating(false);
        m_recheckTimer.Tick(Ui::Weak(this, [](Editor& self, auto&&, auto&&) { self.CheckExternalChange(); }));

        UpdateTitle();
    }

    fire_and_forget Editor::OpenFile(fs::path path)
    {
        auto self = shared_from_this();
        if (path == m_currentFile) co_return;
        if (!co_await ConfirmDiscardAsync()) co_return;

        auto result = Core::TextFile::Load(path);
        if (!result.ok)
        {
            m_hooks.status(L"無法開啟 " + path.filename().wstring() + L"：" + result.error);
            co_return;
        }

        m_currentFile = path;   // 先設定，TextChanged 才會比對內容
        m_views.editor.Text(result.text);
        m_savedText = m_views.editor.Text();
        m_format = result.format;
        m_fileTime = Core::WriteTime(path);
        m_fileMissing = false;
        m_views.editor.IsReadOnly(false);
        m_views.saveButton.IsEnabled(true);
        m_views.title.Text(path.filename().wstring());
        SetDirty(false);
        UpdateTitle();   // SetDirty 狀態沒變時不會更新標題
        m_hooks.status(path.wstring());
        m_hooks.documentChanged(true);
        if (m_views.editor.Visibility() == Visibility::Visible) m_views.editor.Focus(FocusState::Programmatic);
    }

    winrt::Windows::Foundation::IAsyncOperation<bool> Editor::ConfirmDiscardAsync()
    {
        auto self = shared_from_this();
        if (!m_dirty) co_return true;
        if (Ui::IsDialogOpen()) co_return false;

        auto result = co_await Ui::ShowDialogAsync(m_views.editor.XamlRoot(), {
            .title = L"尚未儲存",
            .content = L"「" + m_currentFile.filename().wstring() + L"」有未儲存的變更，要先儲存嗎？",
            .primary = L"儲存",
            .secondary = L"不儲存",
            .close = L"取消",
            .defaultButton = ContentDialogButton::Primary });

        if (result == ContentDialogResult::Primary) co_return Save();
        co_return result == ContentDialogResult::Secondary;
    }

    bool Editor::Save()
    {
        if (m_currentFile.empty()) return false;
        auto text = m_views.editor.Text();
        std::wstring error;
        if (!Core::TextFile::Save(m_currentFile, text, m_format, error))
        {
            m_hooks.status(L"儲存失敗：" + error);
            return false;
        }
        m_savedText = text;
        m_fileTime = Core::WriteTime(m_currentFile);
        m_fileMissing = false;
        SetDirty(false);
        m_hooks.status(L"已儲存 " + m_currentFile.filename().wstring() + L"（" + Platform::LocalTimeText() + L"）");
        return true;
    }

    void Editor::Close()
    {
        m_currentFile.clear();   // 先清除，TextChanged 才不會把清空當成編輯
        m_fileTime.reset();
        m_fileMissing = false;
        m_savedText.clear();
        m_views.editor.Text(L"");
        m_views.editor.IsReadOnly(true);
        m_views.saveButton.IsEnabled(false);
        m_views.title.Text(L"");
        SetDirty(false);
        UpdateTitle();
        m_hooks.documentChanged(true);
    }

    void Editor::OnPathMoved(fs::path const& from, fs::path const& to)
    {
        if (m_currentFile.empty()) return;
        if (Core::SamePath(m_currentFile, from)) m_currentFile = to;
        else if (Core::IsUnder(m_currentFile, from)) m_currentFile = to / m_currentFile.lexically_relative(from);
        else return;

        m_views.title.Text(m_currentFile.filename().wstring());
        UpdateTitle();
        m_hooks.documentChanged(false);
    }

    void Editor::OnPathDeleted(fs::path const& path)
    {
        if (m_currentFile.empty()) return;
        if (Core::SamePath(m_currentFile, path) || Core::IsUnder(m_currentFile, path)) Close();
    }

    std::wstring Editor::UnsavedFileUnder(fs::path const& path) const
    {
        if (!m_dirty || m_currentFile.empty()) return {};
        if (!Core::SamePath(m_currentFile, path) && !Core::IsUnder(m_currentFile, path)) return {};
        return m_currentFile.filename().wstring();
    }

    std::wstring Editor::Text() const
    {
        return std::wstring(m_views.editor.Text());
    }

    std::optional<double> Editor::ScrollRatio() const
    {
        if (!m_scroller) return std::nullopt;
        double scrollable = m_scroller.ScrollableHeight();
        return scrollable > 0 ? m_scroller.VerticalOffset() / scrollable : 0.0;
    }

    void Editor::SetDirty(bool dirty)
    {
        if (m_dirty == dirty) return;
        m_dirty = dirty;
        m_views.dirtyMark.Visibility(dirty ? Visibility::Visible : Visibility::Collapsed);
        UpdateTitle();
    }

    void Editor::UpdateTitle()
    {
        std::wstring title = L"Markdown Shell";
        if (!m_currentFile.empty())
        {
            title = (m_dirty ? L"● " : L"") + m_currentFile.filename().wstring() + L" — " + title;
        }
        m_hooks.titleChanged(title);
    }
}
