#include "pch.h"
#include "Features/Layout/Layout.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;

namespace
{
    constexpr double MinTreeWidth = 140;
    constexpr double MaxCollapsedStatusWidth = 260;   // 摺疊後底部列左段的上限（資料夾名稱可能很長）
    constexpr double MinEditorWidth = 320;
    constexpr double MinShellHeight = 90;
    constexpr double MinEditorHeight = 120;
    constexpr double MinPreviewPane = 160;
    constexpr double PreviewSplitterWidth = 9;
}

namespace Features
{
    std::shared_ptr<Layout> Layout::Create(Views views, Hooks hooks, State initial)
    {
        auto layout = std::shared_ptr<Layout>(new Layout(std::move(views), std::move(hooks), initial));
        layout->Attach();
        return layout;
    }

    Layout::Layout(Views views, Hooks hooks, State initial)
        : m_views(std::move(views)), m_hooks(std::move(hooks)), m_state(initial)
    {
    }

    void Layout::Attach()
    {
        m_state.treeWidth = std::max(MinTreeWidth, m_state.treeWidth);
        SetTreeCollapsed(m_state.treeCollapsed);
        m_views.treeToggle.Click(Ui::Weak(this, [](Layout& self, auto&&, auto&&) { self.SetTreeCollapsed(!self.m_state.treeCollapsed); }));
        m_views.shellRow.Height(GridLengthHelper::FromPixels(std::max(MinShellHeight, m_state.shellHeight)));

        for (auto const& splitter : { m_views.treeSplitter, m_views.shellSplitter, m_views.previewSplitter })
        {
            splitter.PointerPressed(Ui::Weak(this, [](Layout& self, winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
            {
                self.OnSplitterPressed(sender, e);
            }));
        }

        // 拖曳時由 mainGrid 擷取指標：分隔條很窄，指標很快就會移到其他元素上，
        // 因此 Moved／Released 註冊在 mainGrid（含已處理的事件）。
        auto grid = m_views.mainGrid;
        grid.AddHandler(UIElement::PointerMovedEvent(), box_value(PointerEventHandler(
            Ui::Weak(this, [](Layout& self, auto&&, PointerRoutedEventArgs const& e) { self.OnPointerMoved(e); }))), true);
        grid.AddHandler(UIElement::PointerReleasedEvent(), box_value(PointerEventHandler(
            Ui::Weak(this, [](Layout& self, auto&&, PointerRoutedEventArgs const& e) { self.OnPointerReleased(e); }))), true);
        grid.AddHandler(UIElement::PointerCaptureLostEvent(), box_value(PointerEventHandler(
            Ui::Weak(this, [](Layout& self, auto&&, auto&&) { self.m_dragging = false; }))), true);

        for (auto const& button : { m_views.modeEdit, m_views.modeSplit, m_views.modePreview })
        {
            button.Click(Ui::Weak(this, [](Layout& self, winrt::Windows::Foundation::IInspectable const& sender, auto&&)
            {
                auto tag = sender.as<FrameworkElement>().Tag();
                self.SetViewMode(std::stoi(std::wstring(unbox_value<hstring>(tag))));
            }));
        }

        int mode = m_state.viewMode;
        m_state.viewMode = -1;   // 強制套用
        SetViewMode(mode);
    }

    void Layout::SetViewMode(int mode)
    {
        mode = std::clamp(mode, 0, 2);
        m_state.viewMode = mode;

        m_views.modeEdit.IsChecked(mode == EditOnly);
        m_views.modeSplit.IsChecked(mode == Split);
        m_views.modePreview.IsChecked(mode == PreviewOnly);

        m_views.editor.Visibility(mode == PreviewOnly ? Visibility::Collapsed : Visibility::Visible);
        m_views.previewSplitter.Visibility(mode == Split ? Visibility::Visible : Visibility::Collapsed);
        m_views.previewHost.Visibility(mode == EditOnly ? Visibility::Collapsed : Visibility::Visible);
        m_views.previewSplitterColumn.Width(GridLengthHelper::FromPixels(mode == Split ? PreviewSplitterWidth : 0));

        if (mode == EditOnly)
        {
            m_views.editorColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            m_views.previewColumn.Width(GridLengthHelper::FromPixels(0));
        }
        else if (mode == PreviewOnly)
        {
            m_views.editorColumn.Width(GridLengthHelper::FromPixels(0));
            m_views.previewColumn.Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        }
        else
        {
            ApplyPreviewRatio();
        }
        m_hooks.viewModeChanged(mode);
    }

    Layout::State Layout::Current() const
    {
        State s = m_state;
        s.shellHeight = m_views.shellRow.ActualHeight();
        return s;
    }

    void Layout::SetTreeCollapsed(bool collapsed)
    {
        m_state.treeCollapsed = collapsed;
        auto visibility = collapsed ? Visibility::Collapsed : Visibility::Visible;
        m_views.treePanel.Visibility(visibility);
        m_views.treeSplitter.Visibility(visibility);
        if (!collapsed)
        {
            m_views.statusTreeColumn.MaxWidth(std::numeric_limits<double>::infinity());
            SetTreeWidth(m_state.treeWidth);
            return;
        }
        // 底部列左段改為依內容調整寬度，摺疊後仍看得到資料夾名稱、按得到設定
        m_views.treeColumn.Width(GridLengthHelper::FromPixels(0));
        m_views.statusTreeColumn.MaxWidth(MaxCollapsedStatusWidth);
        m_views.statusTreeColumn.Width(GridLengthHelper::Auto());
    }

    void Layout::SetTreeWidth(double width)
    {
        m_state.treeWidth = width;
        m_views.treeColumn.Width(GridLengthHelper::FromPixels(width));
        m_views.statusTreeColumn.Width(GridLengthHelper::FromPixels(width));
    }

    void Layout::ApplyPreviewRatio()
    {
        if (m_state.viewMode != Split) return;
        m_state.previewRatio = std::clamp(m_state.previewRatio, 0.1, 0.9);
        m_views.editorColumn.Width(GridLengthHelper::FromValueAndType(m_state.previewRatio, GridUnitType::Star));
        m_views.previewColumn.Width(GridLengthHelper::FromValueAndType(1 - m_state.previewRatio, GridUnitType::Star));
    }

    void Layout::OnSplitterPressed(winrt::Windows::Foundation::IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        auto element = sender.as<UIElement>();
        m_dragTarget = element == m_views.previewSplitter ? DragTarget::Preview
            : element == m_views.shellSplitter ? DragTarget::Shell : DragTarget::Tree;
        auto pt = e.GetCurrentPoint(m_views.mainGrid).Position();
        m_dragStart = m_dragTarget == DragTarget::Shell ? pt.Y : pt.X;
        switch (m_dragTarget)
        {
        case DragTarget::Tree: m_dragOrigin = m_views.treeColumn.ActualWidth(); break;
        case DragTarget::Shell: m_dragOrigin = m_views.shellRow.ActualHeight(); break;
        case DragTarget::Preview: m_dragOrigin = m_views.editor.ActualWidth(); break;
        }
        m_dragging = true;
        m_views.mainGrid.CapturePointer(e.Pointer());
        e.Handled(true);
    }

    void Layout::OnPointerMoved(PointerRoutedEventArgs const& e)
    {
        if (!m_dragging) return;
        auto pt = e.GetCurrentPoint(m_views.mainGrid).Position();
        switch (m_dragTarget)
        {
        case DragTarget::Preview:
        {
            double total = m_views.editorArea.ActualWidth() - PreviewSplitterWidth;
            if (total > 2 * MinPreviewPane)
            {
                double width = std::clamp(m_dragOrigin + (pt.X - m_dragStart), MinPreviewPane, total - MinPreviewPane);
                m_state.previewRatio = width / total;
                ApplyPreviewRatio();
            }
            break;
        }
        case DragTarget::Tree:
        {
            double maxWidth = std::max(MinTreeWidth, m_views.mainGrid.ActualWidth() - MinEditorWidth);
            double width = std::clamp(m_dragOrigin + (pt.X - m_dragStart), MinTreeWidth, maxWidth);
            SetTreeWidth(width);
            break;
        }
        case DragTarget::Shell:
        {
            double maxHeight = std::max(MinShellHeight, m_views.rightGrid.ActualHeight() - MinEditorHeight);
            double height = std::clamp(m_dragOrigin - (pt.Y - m_dragStart), MinShellHeight, maxHeight);
            m_views.shellRow.Height(GridLengthHelper::FromPixels(height));
            break;
        }
        }
        e.Handled(true);
    }

    void Layout::OnPointerReleased(PointerRoutedEventArgs const& e)
    {
        if (!m_dragging) return;
        m_dragging = false;
        m_views.mainGrid.ReleasePointerCapture(e.Pointer());
        e.Handled(true);
    }
}
