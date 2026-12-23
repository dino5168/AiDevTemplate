#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/ImageLink.h"
#include "Core/PathUtil.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
namespace fs = std::filesystem;

// 把圖檔拖進編輯框：來源是資料夾樹（路徑由 BeginFileDrag 告知）或 Windows 檔案總管（StorageItems）
namespace Features
{
    void Editor::BeginFileDrag(fs::path const& path)
    {
        m_dragPath = path;
    }

    void Editor::EndFileDrag()
    {
        m_dragPath.clear();
    }

    void Editor::OnDragOver(DragEventArgs const& args)
    {
        bool fromTree = !m_dragPath.empty();
        if (!fromTree && !args.DataView().Contains(StandardDataFormats::StorageItems())) return;   // 拖曳文字等：維持內建行為
        args.Handled(true);
        bool accept = Core::IsMarkdown(m_currentFile) && !m_views.editor.IsReadOnly() && (!fromTree || Core::IsLinkableImage(m_dragPath));
        args.AcceptedOperation(accept ? DataPackageOperation::Copy : DataPackageOperation::None);
        if (!accept) return;
        auto ui = args.DragUIOverride();
        ui.Caption(fromTree ? L"插入 " + Core::DisplayName(m_dragPath) : std::wstring(L"插入圖片"));
        ui.IsCaptionVisible(true);
        ui.IsGlyphVisible(false);

        // 用游標顯示插入點（沒有焦點時看不到游標）
        auto const& editor = m_views.editor;
        if (editor.FocusState() == FocusState::Unfocused) editor.Focus(FocusState::Programmatic);
        int index = IndexAt(args.GetPosition(editor));
        if (editor.SelectionStart() != index || editor.SelectionLength() != 0) editor.Select(index, 0);
    }

    fire_and_forget Editor::OnDrop(DragEventArgs args)
    {
        auto self = shared_from_this();
        bool fromTree = !m_dragPath.empty();
        if (!fromTree && !args.DataView().Contains(StandardDataFormats::StorageItems())) co_return;
        args.Handled(true);
        if (!Core::IsMarkdown(m_currentFile) || m_views.editor.IsReadOnly()) co_return;

        auto document = m_currentFile;
        int index = IndexAt(args.GetPosition(m_views.editor));
        std::vector<fs::path> files;
        if (fromTree)
        {
            files.push_back(std::exchange(m_dragPath, {}));
        }
        else
        {
            for (auto const& path : co_await Ui::DroppedFilesAsync(args)) files.emplace_back(std::wstring(path));
        }
        if (document != m_currentFile) co_return;   // 讀取期間切換了文件
        if (files.empty())
        {
            m_hooks.status(L"無法讀取拖曳的檔案");
            co_return;
        }
        m_views.editor.Select(std::min(index, static_cast<int>(m_views.editor.Text().size())), 0);
        InsertImages(files);
        m_views.editor.Focus(FocusState::Programmatic);
    }

    void Editor::InsertImages(std::vector<fs::path> const& files)
    {
        auto links = Core::LinkImages(m_currentFile, m_hooks.rootFolder(), files);
        if (!links.markdown.empty())
        {
            auto const& editor = m_views.editor;
            int start = editor.SelectionStart();
            editor.SelectedText(links.markdown);
            editor.Select(start + static_cast<int>(links.markdown.size()), 0);
        }
        m_hooks.status(links.message);
    }

    // TextBox 沒有「座標 → 字元位置」的 API：字元先依行、再依 x 排序，用二分搜尋找第一個在該點之後的字元
    int Editor::IndexAt(winrt::Windows::Foundation::Point point) const
    {
        auto const& editor = m_views.editor;
        // GetRectFromCharacterIndex 的原點是整份內容的左上角：不含框線與內距，也不隨捲動改變（實測，與文件說明不同）
        auto padding = editor.Padding(), border = editor.BorderThickness();
        point.X += static_cast<float>((m_scroller ? m_scroller.HorizontalOffset() : 0) - padding.Left - border.Left);
        point.Y += static_cast<float>((m_scroller ? m_scroller.VerticalOffset() : 0) - padding.Top - border.Top);
        std::wstring text{ editor.Text() };
        int size = static_cast<int>(text.size());
        int low = 0, high = size;
        while (low < high)
        {
            int middle = (low + high) / 2;
            auto left = editor.GetRectFromCharacterIndex(middle, false);
            auto right = editor.GetRectFromCharacterIndex(middle, true);
            bool after = left.Y > point.Y || (left.Y + left.Height > point.Y && (left.X + right.X) / 2 > point.X);
            if (after) high = middle;
            else low = middle + 1;
        }
        // 點在行尾右側時會找到下一行的開頭：退回換行之前
        if (low > 0 && text[low - 1] == L'\r')
        {
            auto line = editor.GetRectFromCharacterIndex(low - 1, false);
            if (line.Y + line.Height > point.Y) --low;
        }
        // 不要插在代理對（emoji）中間
        if (low > 0 && low < size && IS_LOW_SURROGATE(text[low]) && IS_HIGH_SURROGATE(text[low - 1])) --low;
        return low;
    }
}
