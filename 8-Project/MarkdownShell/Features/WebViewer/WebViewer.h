#pragma once
// 職責：網頁分頁：用 WebView2 顯示本機 .html。網站根目錄＝點開的 .html 所在資料夾（經由站內連結開的頁面沿用原本的根目錄），
//       檔案由 https://site.example/ 提供（WebResourceRequested、不快取）；站內連到其他檔案時交給 App 在分頁中開啟（記入 ← →），
//       站外網址交給預設瀏覽器；根目錄內檔案變更時自動重新載入；F5 重新載入、F12 開發人員工具。第一次顯示時才初始化 WebView2。
// 依賴：Core/SiteUrl、Core/PathUtil、Core/FileUrl、Platform/FolderWatcher、Platform/Shell、Ui/WebViewHost、Ui/XamlHelpers
// 執行緒：UI 執行緒（監看回呼在背景執行緒，會切回 UI 執行緒）

#include "Platform/FolderWatcher.h"

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>

namespace Features
{
    class WebViewer : public std::enable_shared_from_this<WebViewer>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::WebView2 view{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法顯示時的錯誤
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase reloadButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase devToolsButton{ nullptr };
        };

        struct Hooks
        {
            std::function<void(std::wstring const&)> status;
            std::function<void(std::filesystem::path const&, bool newTab)> openFile;   // 站內連結指向的檔案（.html、圖片、PDF、文字檔）
        };

        static std::shared_ptr<WebViewer> Create(Views views, Hooks hooks);

        void Show(std::filesystem::path const& path, bool reload);   // reload＝檔案在外部被修改，同一頁也重新載入
        void Clear();       // 切到非網頁文件：不再自動重新載入（已載入的頁面保留，切回同一頁時保持捲動位置）
        void Reload();
        void OpenDevTools();
        void Stop();        // 停止監看（視窗關閉時）

    private:
        WebViewer(Views views, Hooks hooks);
        void Attach();
        winrt::fire_and_forget Initialize();
        void Navigate();
        void ShowMessage(std::wstring const& text);
        void OnNavigationStarting(winrt::Microsoft::Web::WebView2::Core::CoreWebView2NavigationStartingEventArgs const& args);
        void OnExternal(std::wstring const& uri);
        bool OpenLinked(std::wstring const& uri, bool newTab);   // 站內連結 → 交給 App 開啟；不是可開啟的檔案回傳 false
        void WatchRoot();
        void ScheduleReload();

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_reloadTimer{ nullptr };   // 合併短時間內的多次變更

        std::filesystem::path m_path;     // 要顯示的頁面（空白＝目前不是網頁分頁）
        std::filesystem::path m_shown;    // 目前 WebView2 載入的頁面
        std::wstring m_fragment;          // 下次導覽要加的 #錨點
        std::filesystem::path m_root;     // 網站根目錄（https://site.example/ 對應的資料夾）
        std::filesystem::path m_linkTarget;   // 從站內連結要求開啟、還沒顯示的檔案
        std::wstring m_linkFragment;          // 該連結的 #錨點
        std::map<std::wstring, std::filesystem::path> m_linkRoots;   // 經由連結開過的頁面（小寫路徑）→ 當時的根目錄，← → 回來時沿用
        bool m_stale{ false };            // 隱藏期間檔案有變更，再顯示時重新載入
        bool m_initializing{ false };
        bool m_ready{ false };

        Platform::FolderWatcher m_watcher;
        std::filesystem::path m_watchedRoot;
    };
}
