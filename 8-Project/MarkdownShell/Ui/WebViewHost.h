#pragma once
// 職責：WebView2 共用初始化：檢查本機頁面、關閉瀏覽器功能、對應虛擬主機、攔截站外導覽。
// 依賴：Platform/Shell
// 執行緒：UI 執行緒

#include <filesystem>
#include <functional>
#include <string>

namespace Ui
{
    struct WebViewSetup
    {
        std::wstring hostName;          // 虛擬主機名稱，例如 preview.example
        std::filesystem::path folder;   // 對應的本機資料夾（需含 index.html）
        std::wstring label;             // 錯誤訊息用的名稱：「預覽」「終端機」
        bool pageHandlesInput{ false }; // true：關閉預設右鍵選單與縮放，交給頁面處理
    };

    // 成功回傳空字串，失敗回傳給使用者看的錯誤訊息。
    // 站外導覽（含開新視窗）會被取消並交給 onExternal。成功後由呼叫端註冊其他事件再 Navigate(HomeUrl())。
    winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> PrepareWebViewAsync(
        winrt::Microsoft::UI::Xaml::Controls::WebView2 view, WebViewSetup setup, std::function<void(std::wstring const&)> onExternal);

    std::wstring HomeUrl(std::wstring const& hostName);   // https://<host>/index.html
}
