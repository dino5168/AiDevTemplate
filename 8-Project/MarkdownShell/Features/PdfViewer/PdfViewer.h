#pragma once
// 職責：PDF 分頁的檢視：用 WebView2 內建的 PDF 檢視器（翻頁、縮放、搜尋、列印由檢視器提供）開啟本機 PDF；
//       第一次顯示時才初始化 WebView2；PDF 內的網址連結交給預設瀏覽器。
// 依賴：Core/FileUrl、Platform/Shell、Ui/WebViewHost、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace Features
{
    class PdfViewer : public std::enable_shared_from_this<PdfViewer>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::WebView2 view{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法顯示時的錯誤
        };

        struct Hooks
        {
            std::function<void(std::wstring const&)> status;
        };

        static std::shared_ptr<PdfViewer> Create(Views views, Hooks hooks);

        void Show(std::filesystem::path const& path, bool reload);   // reload＝檔案在外部被修改，同一路徑也重新載入
        void Clear();   // 切到非 PDF 文件：取消尚未完成的載入。已載入的 PDF 保留（不鎖檔），切回同一個檔案時保持原本的頁面位置

    private:
        PdfViewer(Views views, Hooks hooks);
        winrt::fire_and_forget Initialize();
        void Navigate();
        void ShowMessage(std::wstring const& text);

        Views m_views;
        Hooks m_hooks;
        std::filesystem::path m_path;     // 要顯示的 PDF（空白＝不顯示）
        std::filesystem::path m_shown;    // 目前 WebView2 載入的 PDF
        bool m_initializing{ false };
        bool m_ready{ false };
    };
}
