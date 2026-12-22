#pragma once
// 職責：Content 區的分頁（Obsidian 風格）：分頁列（TabView）、← →、依分頁種類切換內容面板（文字檔／圖片／PDF／網頁／畫布／新分頁／設定）、分頁快捷鍵；網頁與畫布分頁可切換到原始碼（每個分頁各自記住）。
//       只管分頁與 UI；文件內容由 Editor 管理，彼此透過 App 接線。
// 依賴：Core/PathUtil、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Features
{
    class Tabs : public std::enable_shared_from_this<Tabs>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::TabView tabView{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase backButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase forwardButton{ nullptr };
            winrt::Microsoft::UI::Xaml::UIElement documentPanel{ nullptr };   // 編輯器＋預覽
            winrt::Microsoft::UI::Xaml::UIElement imagePanel{ nullptr };      // 圖片檢視
            winrt::Microsoft::UI::Xaml::UIElement pdfPanel{ nullptr };        // PDF 檢視
            winrt::Microsoft::UI::Xaml::UIElement webPanel{ nullptr };        // 網頁檢視
            winrt::Microsoft::UI::Xaml::UIElement canvasPanel{ nullptr };     // 畫布
            winrt::Microsoft::UI::Xaml::UIElement webButtons{ nullptr };      // 網頁的重新載入、開發人員工具
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ToggleButton sourceButton{ nullptr };   // 網頁或畫布／原始碼切換
            winrt::Microsoft::UI::Xaml::UIElement newTabPanel{ nullptr };     // 空白分頁的捷徑
            winrt::Microsoft::UI::Xaml::UIElement settingsPanel{ nullptr };
            winrt::Microsoft::UI::Xaml::UIElement documentHeader{ nullptr };  // 檔名與未儲存標記
            winrt::Microsoft::UI::Xaml::UIElement modeButtons{ nullptr };     // 編輯／分割／預覽
            winrt::Microsoft::UI::Xaml::Controls::TextBlock pageTitle{ nullptr };   // 「新分頁」「設定」
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase closeTabButton{ nullptr };   // 新分頁上的「關閉分頁」
            winrt::Microsoft::UI::Xaml::UIElement acceleratorHost{ nullptr };   // 掛分頁快捷鍵的元素
        };

        struct Hooks
        {
            std::function<void(int id, bool isSettings)> activated;      // 切換到分頁（文件分頁要叫 Editor 切換）
            std::function<void(int id, bool isSettings)> closeRequested; // 使用者要關閉分頁；確認後呼叫 Remove()
            std::function<void()> back;
            std::function<void()> forward;
        };

        static std::shared_ptr<Tabs> Create(Views views, Hooks hooks);

        int NewTab();                 // 新增空白文件分頁並切過去，回傳 id
        void ShowSettings();          // 開啟（或切到）設定分頁
        void Select(int id);
        void Remove(int id);          // 移除分頁；移除最後一個時自動補一個新分頁
        void RequestClose(int id);    // 等同按分頁上的 ✕
        void SetDocumentInfo(int id, std::filesystem::path const& file, bool dirty);
        void SetHistory(bool canBack, bool canForward);
        void ShowSource(int id, bool source);   // 網頁、畫布分頁切到原始碼（true）或檢視（false）

        int ActiveId() const { return m_activeId; }
        bool IsSettings(int id) const;
        std::vector<int> DocumentIds() const;   // 依分頁列順序

    private:
        struct Tab
        {
            int id{ 0 };
            bool isSettings{ false };
            std::filesystem::path file;
            bool dirty{ false };
            bool showSource{ false };   // 網頁、畫布分頁目前顯示原始碼
            winrt::Microsoft::UI::Xaml::Controls::TabViewItem item{ nullptr };
        };

        Tabs(Views views, Hooks hooks);
        void Attach();
        void AddAccelerator(winrt::Windows::System::VirtualKey key, winrt::Windows::System::VirtualKeyModifiers modifiers, std::function<void(Tabs&)> action);
        int Add(bool isSettings);
        Tab* Find(int id);
        Tab const* Find(int id) const;
        int IdOf(winrt::Windows::Foundation::IInspectable const& item) const;
        void Activate(int id);
        void UpdateHeader(Tab const& tab);
        void UpdatePanels();
        void Cycle(int step);

        Views m_views;
        Hooks m_hooks;
        std::vector<Tab> m_tabs;
        int m_nextId{ 1 };
        int m_activeId{ 0 };
        bool m_canBack{ false };
        bool m_canForward{ false };
    };
}
