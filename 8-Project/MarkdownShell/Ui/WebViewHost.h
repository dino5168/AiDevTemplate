#pragma once
// 職責：WebView2 共用初始化：檢查本機頁面、關閉瀏覽器功能、對應虛擬主機、攔截站外導覽；網頁的深淺色；本機檔案回應。
// 依賴：Core/FileUrl、Platform/Shell
// 執行緒：UI 執行緒

#include <filesystem>
#include <functional>
#include <initializer_list>
#include <string>

namespace Ui
{
    struct WebViewSetup
    {
        std::wstring hostName;          // 虛擬主機名稱，例如 preview.example；空白＝沒有本機頁面（例如 PDF 檢視）
        std::filesystem::path folder;   // 對應的本機資料夾（需含 index.html）；hostName 空白時不使用
        std::wstring label;             // 錯誤訊息用的名稱：「預覽」「終端機」
        bool pageHandlesInput{ false }; // true：關閉預設右鍵選單與縮放，交給頁面處理
        std::wstring allowedPrefix;     // 允許的導覽網址開頭；空白＝https://<hostName>/
        bool devTools{ false };         // Release 也允許開發人員工具（Debug 一律允許）
    };

    // 成功回傳空字串，失敗回傳給使用者看的錯誤訊息。
    // 站外導覽（含開新視窗）會被取消並交給 onExternal。成功後由呼叫端註冊其他事件再 Navigate(HomeUrl())。
    winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> PrepareWebViewAsync(
        winrt::Microsoft::UI::Xaml::Controls::WebView2 view, WebViewSetup setup, std::function<void(std::wstring const&)> onExternal);

    std::wstring HomeUrl(std::wstring const& hostName);   // https://<host>/index.html

    // WebResourceRequested 用：把本機檔案當成回應（不鎖檔）；file 空白或讀不到回傳 404
    winrt::Microsoft::Web::WebView2::Core::CoreWebView2WebResourceResponse FileResponse(
        winrt::Microsoft::Web::WebView2::Core::CoreWebView2Environment const& env, std::filesystem::path const& file,
        std::wstring const& cacheControl = L"no-cache");

    // 網頁的 prefers-color-scheme：auto（跟隨系統）| light | dark。之後才初始化的 WebView2 也會套用。
    void SetColorScheme(std::wstring const& theme, std::initializer_list<winrt::Microsoft::UI::Xaml::Controls::WebView2> views);
}
