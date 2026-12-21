#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Ui/Dialog.h"
#include "Ui/XamlHelpers.h"

// Editor 的外部修改偵測：磁碟上的檔案被其他程式修改或刪除時，決定重新載入或保留目前版本。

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
