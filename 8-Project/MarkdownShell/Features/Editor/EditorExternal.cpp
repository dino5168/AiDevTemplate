#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Ui/Dialog.h"
#include "Ui/XamlHelpers.h"

// Editor 的外部修改偵測：磁碟上的檔案被其他程式修改或刪除時，決定重新載入或保留目前版本；
// 以及由其他檢視（畫布、可直接編輯的預覽）提供內容的存檔。

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml::Controls;
namespace fs = std::filesystem;

namespace Features
{
    fire_and_forget Editor::CheckExternalChange()
    {
        auto self = shared_from_this();
        if (m_currentFile.empty()) co_return;
        if (Ui::IsDialogOpen())
        {
            m_recheckTimer.Start();   // 對話框關閉後再檢查
            co_return;
        }

        auto path = m_currentFile;
        auto name = path.filename().wstring();
        std::error_code ec;
        if (!fs::exists(path, ec))
        {
            if (!m_fileMissing)
            {
                m_fileMissing = true;
                m_fileTime.reset();
                if (IsViewOnly())
                {
                    m_hooks.status(L"「" + name + L"」已被外部刪除或移走");
                    co_return;
                }
                m_savedText.clear();
                SetDirty(m_views.editor.Text() != m_savedText);
                m_hooks.status(L"「" + name + L"」已被外部刪除或移走，儲存即可重新建立");
            }
            co_return;
        }

        auto time = Core::WriteTime(path);
        if (!m_fileMissing && time == m_fileTime) co_return;

        if (IsViewOnly())   // 圖片／PDF 沒有未儲存的內容，直接重新顯示
        {
            m_fileTime = time;
            m_fileMissing = false;
            m_hooks.documentChanged(false);
            co_return;
        }

        auto result = Core::TextFile::Load(path);
        if (!result.ok) co_return;   // 可能正在寫入，下一次通知再檢查
        if (Core::NormalizeNewlines(result.text) == Core::NormalizeNewlines(m_savedText))
        {
            m_fileTime = time;
            m_fileMissing = false;
            co_return;
        }

        bool reload = !m_dirty;
        if (!reload)
        {
            auto choice = co_await Ui::ShowDialogAsync(m_views.editor.XamlRoot(), {
                .title = L"檔案已在外部修改",
                .content = L"「" + name + L"」已被其他程式修改，但你有未儲存的變更。\n要重新載入磁碟上的版本，還是保留你目前的版本？",
                .primary = L"重新載入",
                .close = L"保留我的版本" });
            if (path != m_currentFile) co_return;   // 對話框期間已切換檔案
            reload = choice == ContentDialogResult::Primary;

            auto latest = Core::TextFile::Load(path);   // 對話框期間可能又被修改
            if (latest.ok) result = std::move(latest);
        }

        if (reload)
        {
            Reload(result);
            m_hooks.status(L"已重新載入（外部修改）：" + name);
        }
        else
        {
            // 以磁碟內容為比較基準，讓「未儲存」標記反映與磁碟的差異；下次存檔會覆蓋外部修改
            m_savedText = result.text;
            m_fileTime = Core::WriteTime(path);
            m_fileMissing = false;
            SetDirty(std::wstring_view(m_views.editor.Text()) != m_savedText);
            m_hooks.status(L"已保留目前版本，存檔時會覆蓋外部修改");
        }
    }

    bool Editor::SaveContent(fs::path const& file, std::wstring const& text)
    {
        auto content = text;
        std::ranges::replace(content, L'\n', L'\r');   // 與 TextBox 的內部格式一致，之後才能直接比對
        std::error_code ec;
        bool exists = fs::is_regular_file(file, ec);   // 已被刪除或移走的檔案不要自動重建
        auto name = file.filename().wstring();

        int id = DocumentWith(file);
        if (id != 0 && id == m_activeId)
        {
            m_views.editor.Text(content);
            if (exists) return Save();
            SetDirty(m_views.editor.Text() != m_savedText);
            m_hooks.status(L"「" + name + L"」已不在磁碟上，按 Ctrl+S 可重新建立");
            return false;
        }

        auto it = id != 0 ? m_stashed.find(id) : m_stashed.end();
        if (it != m_stashed.end()) it->second.text = content;
        std::wstring error = L"檔案已被刪除或移走";
        auto format = it != m_stashed.end() ? it->second.format : exists ? Core::TextFile::Load(file).format : Core::TextFile::Format{};
        bool saved = exists && Core::TextFile::Save(file, content, format, error);
        if (!saved) m_hooks.status(L"無法儲存「" + name + L"」：" + error);
        if (it != m_stashed.end())
        {
            auto& s = it->second;
            if (saved)
            {
                s.savedText = content;
                s.fileTime = Core::WriteTime(file);
            }
            s.dirty = !saved;
            m_hooks.infoChanged(id, s.file, s.dirty);
        }
        return saved;
    }

    void Editor::SaveEdited(fs::path const& file, std::wstring const& text)
    {
        int id = DocumentWith(file);
        std::error_code ec;
        auto changedOnDisk = [&](std::optional<fs::file_time_type> const& known) { return fs::is_regular_file(file, ec) && Core::WriteTime(file) != known; };
        if (id != 0 && id == m_activeId && changedOnDisk(m_fileTime))
        {
            ReplaceText(text);
            CheckExternalChange();   // 有未儲存的變更：詢問要用哪一個版本
            if (changedOnDisk(m_fileTime)) return;   // 詢問中；否則只是修改時間不同、內容沒變，照常存檔
        }
        if (auto it = m_stashed.find(id); it != m_stashed.end() && changedOnDisk(it->second.fileTime))
        {
            auto& s = it->second;
            s.text = text;
            std::ranges::replace(s.text, L'\n', L'\r');
            s.dirty = true;   // 切回該分頁時再詢問
            m_hooks.infoChanged(id, s.file, true);
            return;
        }
        SaveContent(file, text);
    }

    // 換成磁碟內容，盡量保留游標與捲動位置
    void Editor::Reload(Core::TextFile::LoadResult const& result)
    {
        auto editor = m_views.editor;
        int caret = editor.SelectionStart();
        double offset = m_scroller ? m_scroller.VerticalOffset() : 0;
        editor.Text(result.text);
        m_savedText = editor.Text();
        m_format = result.format;
        m_fileTime = Core::WriteTime(m_currentFile);
        m_fileMissing = false;
        SetDirty(false);
        editor.SelectionStart(std::min(caret, static_cast<int>(m_savedText.size())));
        if (m_scroller)
        {
            winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().TryEnqueue(Ui::Weak(this, [offset](Editor& self)
            {
                if (self.m_scroller) self.m_scroller.ChangeView(nullptr, winrt::Windows::Foundation::IReference<double>(offset), nullptr, true);
            }));
        }
        m_hooks.documentChanged(false);
    }
}
