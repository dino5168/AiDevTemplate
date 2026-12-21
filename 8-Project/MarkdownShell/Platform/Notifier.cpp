#include "pch.h"
#include "Platform/Notifier.h"

#include <winrt/Microsoft.Windows.AppNotifications.h>
#include <winrt/Microsoft.Windows.AppNotifications.Builder.h>

using namespace winrt::Microsoft::Windows::AppNotifications;
using namespace winrt::Microsoft::Windows::AppNotifications::Builder;

namespace Platform
{
    Notifier::~Notifier()
    {
        Unregister();
    }

    bool Notifier::Register(std::function<void()> clicked)
    {
        if (m_registered) return true;
        m_clicked = std::move(clicked);
        try
        {
            if (!AppNotificationManager::IsSupported()) return false;
            auto manager = AppNotificationManager::Default();
            // 必須在 Register() 之前訂閱
            m_token = manager.NotificationInvoked([this](auto&&, auto&&)
            {
                if (m_clicked) m_clicked();
            });
            manager.Register();
            m_registered = true;
        }
        catch (winrt::hresult_error const&)
        {
            m_registered = false;
        }
        return m_registered;
    }

    void Notifier::Unregister()
    {
        if (!m_registered) return;
        m_registered = false;
        try
        {
            auto manager = AppNotificationManager::Default();
            manager.NotificationInvoked(m_token);
            manager.Unregister();
        }
        catch (winrt::hresult_error const&)
        {
        }
    }

    void Notifier::Show(std::wstring const& title, std::wstring const& body)
    {
        if (!m_registered) return;
        try
        {
            auto notification = AppNotificationBuilder()
                .AddText(winrt::hstring(title))
                .AddText(winrt::hstring(body))
                .BuildNotification();
            notification.Tag(L"agent");   // 同一個 tag 會取代舊的通知，不會堆積
            notification.Group(L"agent");
            AppNotificationManager::Default().Show(notification);
        }
        catch (winrt::hresult_error const&)
        {
        }
    }

    void Notifier::FlashTaskbar(HWND window)
    {
        FLASHWINFO info{ sizeof(info), window, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0 };
        FlashWindowEx(&info);
    }
}
