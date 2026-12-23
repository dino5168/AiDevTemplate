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
        m_views.editor.PreviewKeyDown(Ui::Weak(this, [](Editor& self, auto&&, Input::KeyRoutedEventArgs const& args) { self.OnPreviewKeyDown(args); }));
        // handledEventsToo：TextBox 內建的拖放處理可能先標記為已處理
        m_views.editor.AddHandler(UIElement::DragOverEvent(), box_value(DragEventHandler(Ui::Weak(this, [](Editor& self, auto&&, DragEventArgs const& args) { self.OnDragOver(args); }))), true);
        m_views.editor.AddHandler(UIElement::DropEvent(), box_value(DragEventHandler(Ui::Weak(this, [](Editor& self, auto&&, DragEventArgs const& args) { self.OnDrop(args); }))), true);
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
        NotifyHistory();
    }

    void Editor::OpenFile(fs::path path)
    {
        Navigate(std::move(path), HistoryMove::Push);
    }

    fire_and_forget Editor::Navigate(fs::path path, HistoryMove move)
    {
        auto self = shared_from_this();
        if (move == HistoryMove::Push && path == m_currentFile) co_return;
        if (int other = DocumentWith(path); other != 0 && other != m_activeId)
        {
            m_hooks.showDocument(other);   // 同一個檔案只在一個分頁編輯，避免兩份內容互相覆蓋
            co_return;
        }
        int id = m_activeId;
        if (!co_await ConfirmDiscardAsync() || id != m_activeId) co_return;

        // 圖片／PDF 不讀文字，內容由圖片或 PDF 檢視（App 接線）載入；這裡只當成一份不能編輯的文件
        bool viewOnly = Core::IsViewOnly(path);
        Core::TextFile::LoadResult result;
        if (viewOnly)
        {
            std::error_code ec;
            result.ok = fs::is_regular_file(path, ec);
            if (!result.ok) result.error = L"找不到檔案";
        }
        else
        {
            result = Core::TextFile::Load(path);
        }
        if (!result.ok)
        {
            m_hooks.status(L"無法開啟 " + path.filename().wstring() + L"：" + result.error);
            co_return;
        }

        switch (move)
        {
        case HistoryMove::Push:
            if (!m_history.empty()) m_history.resize(m_historyIndex + 1);
            m_history.push_back(path);
            m_historyIndex = m_history.size() - 1;
            break;
        case HistoryMove::Back: --m_historyIndex; break;
        case HistoryMove::Forward: ++m_historyIndex; break;
        }
        Load(path, result);
        m_hooks.status(path.wstring());
        NotifyHistory();
        if (m_views.editor.Visibility() == Visibility::Visible) m_views.editor.Focus(FocusState::Programmatic);
    }

    void Editor::Load(fs::path const& path, Core::TextFile::LoadResult const& result)
    {
        m_currentFile = path;   // 先設定，TextChanged 才會比對內容
        m_views.editor.Text(result.text);
        m_savedText = m_views.editor.Text();
        m_format = result.format;
        m_fileTime = Core::WriteTime(path);
        m_fileMissing = false;
        bool viewOnly = Core::IsViewOnly(path);
        m_views.editor.IsReadOnly(viewOnly);
        m_views.saveButton.IsEnabled(!viewOnly);
        m_views.title.Text(path.filename().wstring());
        m_dirty = true;   // 強制 SetDirty 更新標記與標題
        SetDirty(false);
        m_hooks.documentChanged(true);
    }

    void Editor::SetAppearance(std::wstring const& fontFamily, double fontSize, bool wrap)
    {
        m_views.editor.FontFamily(Media::FontFamily(fontFamily));
        m_views.editor.FontSize(fontSize);
        m_views.editor.TextWrapping(wrap ? TextWrapping::Wrap : TextWrapping::NoWrap);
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
        if (m_currentFile.empty() || IsViewOnly()) return false;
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

    // 空白文件（新分頁）
    void Editor::ShowEmpty()
    {
        m_currentFile.clear();   // 先清除，TextChanged 才不會把清空當成編輯
        m_fileTime.reset();
        m_fileMissing = false;
        m_savedText.clear();
        m_views.editor.Text(L"");
        m_views.editor.IsReadOnly(true);
        m_views.saveButton.IsEnabled(false);
        m_views.title.Text(L"");
        m_dirty = true;
        SetDirty(false);
        m_hooks.documentChanged(true);
    }

    bool Editor::IsViewOnly() const
    {
        return Core::IsViewOnly(m_currentFile);
    }

    bool Editor::ReplaceText(std::wstring const& text)
    {
        if (m_currentFile.empty() || IsViewOnly()) return false;
        m_views.editor.Text(text);   // TextChanged 會更新預覽
        SetDirty(m_views.editor.Text() != m_savedText);   // TextChanged 是非同步的，呼叫端可能馬上要看未儲存標記
        return true;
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
        NotifyInfo();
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
