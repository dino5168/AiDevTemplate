#pragma once
// 職責：提醒使用者：閃工作列按鈕、Windows 通知（WinAppSDK AppNotification）。
// 依賴：無
// 執行緒：UI 執行緒呼叫；clicked 回呼在背景執行緒

#include <functional>
#include <string>

namespace Platform
{
    class Notifier
    {
    public:
        Notifier() = default;
        Notifier(Notifier const&) = delete;
        Notifier& operator=(Notifier const&) = delete;
        ~Notifier();

        // 註冊 Windows 通知；clicked 在使用者點通知時呼叫（背景執行緒）。失敗回傳 false（之後只會閃工作列）
        bool Register(std::function<void()> clicked);
        void Unregister();

        void Show(std::wstring const& title, std::wstring const& body);   // 沒註冊成功時不做事
        static void FlashTaskbar(HWND window);                            // 閃到視窗回到前景為止

    private:
        bool m_registered{ false };
        winrt::event_token m_token{};
        std::function<void()> m_clicked;
    };
}
