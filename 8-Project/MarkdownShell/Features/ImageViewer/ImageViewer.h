#pragma once
// 職責：圖片分頁的檢視：在背景讀檔、顯示（預設縮放到符合視窗）、Ctrl+滾輪縮放、雙擊切換「符合視窗／100%」、顯示尺寸與縮放比例。
// 依賴：Core/BinaryFile、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace Features
{
    class ImageViewer : public std::enable_shared_from_this<ImageViewer>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::ScrollViewer scroller{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Image image{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock info{ nullptr };      // 右下角：尺寸、大小、縮放
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法顯示時的錯誤
        };

        struct Hooks
        {
            std::function<void(std::wstring const&)> status;
        };

        static std::shared_ptr<ImageViewer> Create(Views views, Hooks hooks);

        void Show(std::filesystem::path const& path, bool reload);   // reload＝檔案在外部被修改，同一路徑也重新讀取
        void Clear();                                                // 釋放圖片（切到非圖片文件時）

    private:
        ImageViewer(Views views, Hooks hooks);
        void Attach();
        winrt::fire_and_forget Load(std::filesystem::path path);
        void OnOpened();
        void ShowMessage(std::wstring const& text);
        void Fit();
        void ZoomTo(float factor);
        void UpdateInfo();

        Views m_views;
        Hooks m_hooks;
        std::filesystem::path m_path;
        int m_loadId{ 0 };          // 只採用最後一次 Load 的結果
        std::uintmax_t m_fileSize{ 0 };
        int m_pixelWidth{ 0 };
        int m_pixelHeight{ 0 };
        bool m_fit{ true };         // 目前是「符合視窗」：視窗大小改變時重新計算
        float m_fitFactor{ 1.0f };
    };
}
