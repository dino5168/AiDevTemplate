#pragma once
// 職責：版面配置：三個分隔條的拖曳、左側面板的摺疊、編輯／分割／預覽三種模式、面板大小（狀態列左段跟著資料夾樹的寬度）。
// 依賴：Ui/XamlHelpers
// 執行緒：UI 執行緒

#include <functional>
#include <memory>

namespace Features
{
    class Layout : public std::enable_shared_from_this<Layout>
    {
    public:
        enum Mode { EditOnly = 0, Split = 1, PreviewOnly = 2 };

        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::Grid mainGrid{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Grid rightGrid{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Grid editorArea{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::ColumnDefinition treeColumn{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::ColumnDefinition statusTreeColumn{ nullptr };   // 狀態列左段，與資料夾樹同寬
            winrt::Microsoft::UI::Xaml::Controls::ColumnDefinition editorColumn{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::ColumnDefinition previewSplitterColumn{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::ColumnDefinition previewColumn{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::RowDefinition shellRow{ nullptr };
            winrt::Microsoft::UI::Xaml::UIElement treePanel{ nullptr };         // 左側面板（摺疊時隱藏）
            winrt::Microsoft::UI::Xaml::Controls::Button treeToggle{ nullptr };
            winrt::Microsoft::UI::Xaml::UIElement treeSplitter{ nullptr };      // 直的：樹｜右側
            winrt::Microsoft::UI::Xaml::UIElement shellSplitter{ nullptr };     // 橫的：編輯器／終端機
            winrt::Microsoft::UI::Xaml::UIElement previewSplitter{ nullptr };   // 直的：編輯器｜預覽
            winrt::Microsoft::UI::Xaml::FrameworkElement editor{ nullptr };
            winrt::Microsoft::UI::Xaml::FrameworkElement previewHost{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ToggleButton modeEdit{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ToggleButton modeSplit{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ToggleButton modePreview{ nullptr };
        };

        struct Hooks
        {
            std::function<void(int mode)> viewModeChanged;
        };

        struct State
        {
            double treeWidth{ 260 };
            double shellHeight{ 240 };
            int viewMode{ Split };
            double previewRatio{ 0.5 };   // 分割模式下編輯器所佔比例
            bool treeCollapsed{ false };
        };

        static std::shared_ptr<Layout> Create(Views views, Hooks hooks, State initial);

        void SetViewMode(int mode);   // 超出範圍會被限制在 0～2
        void SetTreeCollapsed(bool collapsed);   // 摺疊／展開左側面板；展開時恢復原本寬度
        int ViewMode() const { return m_state.viewMode; }
        State Current() const;        // 目前大小（存設定檔用）

    private:
        enum class DragTarget { Tree, Shell, Preview };

        Layout(Views views, Hooks hooks, State initial);
        void Attach();
        void ApplyPreviewRatio();
        void SetTreeWidth(double width);
        void OnSplitterPressed(winrt::Windows::Foundation::IInspectable const& sender, winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& e);
        void OnPointerMoved(winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& e);
        void OnPointerReleased(winrt::Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const& e);

        Views m_views;
        Hooks m_hooks;
        State m_state;
        DragTarget m_dragTarget{ DragTarget::Tree };
        bool m_dragging{ false };
        double m_dragStart{ 0 };
        double m_dragOrigin{ 0 };
    };
}
