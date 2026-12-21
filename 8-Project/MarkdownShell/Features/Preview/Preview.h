#pragma once
// 職責：Markdown 預覽（WebView2 + Preview/index.html）：繪製、延遲更新、捲動同步、提供本機圖片、處理連結。
// 依賴：Core/Embeds、Core/FileUrl、Core/PathUtil、Core/Text、Platform/Shell、Ui/WebViewHost、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include "Core/Embeds.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace Features
{
    class Preview : public std::enable_shared_from_this<Preview>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::WebView2 view{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法載入時顯示錯誤
        };

        struct Document
        {
            std::filesystem::path file;   // 空＝沒有開啟檔案
            std::wstring text;
        };

        struct Hooks
        {
            std::function<Document()> document;
            std::function<std::optional<double>()> scrollRatio;      // 編輯器捲動比例
            std::function<void(std::filesystem::path const&)> openFile;
            std::function<void()> save;                              // 預覽頁按 Ctrl+S
            std::function<void(int mode)> setViewMode;               // 預覽頁按 Ctrl+1/2/3
            std::function<void(std::wstring const&)> status;
        };

        static std::shared_ptr<Preview> Create(Views views, Hooks hooks);

        winrt::fire_and_forget Initialize();
        void SetRoot(std::filesystem::path const& root);   // 開啟的資料夾：其下的檔案可被預覽頁讀取
        void SetViewMode(int mode);                        // 0＝隱藏、1＝分割（同步捲動）、2＝只有預覽
        void Schedule();                                   // 300ms 後更新（編輯中）
        void Update(bool resetScroll = false);
        void SyncScroll();
        void ClearCache();                                 // 檔案有增刪時，重新解析 ![[嵌入]]

    private:
        Preview(Views views, Hooks hooks);
        void Attach();
        void OnMessage(winrt::hstring const& json);
        void OnLink(std::wstring const& url);
        void OnResourceRequested(winrt::Microsoft::Web::WebView2::Core::CoreWebView2WebResourceRequestedEventArgs const& args);

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_timer{ nullptr };
        int m_viewMode{ 1 };
        bool m_ready{ false };   // 預覽頁已載入並送出 ready
        std::filesystem::path m_root;
        std::filesystem::path m_docFolder;   // 目前檔案所在資料夾（相對路徑的基準）
        Core::EmbedResolver m_embeds;
    };
}
