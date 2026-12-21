#include "pch.h"
#include "Features/Agent/Agent.h"

#include <format>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Media;

namespace Features
{
    namespace
    {
        constexpr double WarnPercent = 80;

        SolidColorBrush Brush(uint8_t r, uint8_t g, uint8_t b)
        {
            return SolidColorBrush(winrt::Windows::UI::Color{ 255, r, g, b });
        }

        std::wstring Duration(std::chrono::seconds total)
        {
            auto s = std::max<long long>(total.count(), 0);
            if (s >= 3600) return std::format(L"{}:{:02}:{:02}", s / 3600, s / 60 % 60, s % 60);
            return std::format(L"{}:{:02}", s / 60, s % 60);
        }

        std::wstring Percent(double value)
        {
            return std::format(L"{:.0f}%", value);
        }

        // 額度時段：「5h 42% · 2:15 後重置」
        std::wstring WindowText(wchar_t const* label, Core::RateWindow const& window, bool withReset)
        {
            std::wstring text = std::wstring(label) + L" " + Percent(window.usedPercent);
            if (withReset && window.resetsAt > 0)
            {
                auto now = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
                auto left = window.resetsAt - now;
                if (left > 0)
                {
                    auto days = left / 86400, hours = left / 3600 % 24, minutes = left / 60 % 60;
                    if (days > 0) text += std::format(L" · {} 天 {} 小時後重置", days, hours);
                    else if (hours > 0) text += std::format(L" · {}:{:02} 後重置", hours, minutes);
                    else text += std::format(L" · {} 分後重置", std::max<long long>(minutes, 1));
                }
            }
            return text;
        }
    }

    void Agent::Render()
    {
        using Core::AgentStatus;
        auto status = m_state.Status();
        auto now = Core::AgentState::Clock::now();
        auto elapsed = [&](auto from) { return Duration(std::chrono::duration_cast<std::chrono::seconds>(now - from)); };

        std::wstring text = Core::AgentStatusText(status);
        auto const& detail = m_state.Detail();
        switch (status)
        {
        case AgentStatus::Working:
            if (!detail.empty()) text += L" · " + detail;
            text += L" · " + elapsed(m_state.WorkStarted());
            m_views.dot.Fill(Brush(0x3B, 0x82, 0xF6));
            break;
        case AgentStatus::NeedsYou:
            if (!detail.empty()) text += L"：" + detail;
            m_views.dot.Fill(Brush(0xF5, 0x9E, 0x0B));
            break;
        case AgentStatus::Done:
            text += L"（" + Duration(std::chrono::duration_cast<std::chrono::seconds>(m_state.Finished() - m_state.WorkStarted())) + L"）";
            if (!detail.empty()) text += L" · " + detail;
            m_views.dot.Fill(Brush(0x22, 0xC5, 0x5E));
            break;
        default:
            m_views.dot.Fill(Brush(0x8A, 0x8A, 0x8A));
            break;
        }
        m_views.text.Text(text);
        Controls::ToolTipService::SetToolTip(m_views.text, box_value(text));
        m_views.panel.Visibility(status == AgentStatus::Off ? Visibility::Collapsed : Visibility::Visible);
        RenderUsage();
        UpdateTimer();
    }

    void Agent::RenderUsage()
    {
        if (!m_usage || !m_options.showUsage)
        {
            m_views.usage.Text(L"");
            return;
        }
        auto const& usage = *m_usage;
        std::wstring text;
        bool warn = false;
        if (usage.fiveHour)
        {
            text = WindowText(L"5h", *usage.fiveHour, true);
            warn = usage.fiveHour->usedPercent >= WarnPercent;
        }
        if (usage.sevenDay)
        {
            if (!text.empty()) text += L" ｜ ";
            text += WindowText(L"7d", *usage.sevenDay, usage.sevenDay->usedPercent >= WarnPercent);
            warn = warn || usage.sevenDay->usedPercent >= WarnPercent;
        }
        if (text.empty())
        {
            // 沒有訂閱額度資料（例如 API key）：改顯示 context 與費用
            if (usage.contextPercent) text = L"context " + Percent(*usage.contextPercent);
            if (usage.costUsd)
            {
                if (!text.empty()) text += L" · ";
                text += std::format(L"${:.2f}", *usage.costUsd);
            }
        }
        m_views.usage.Text(text);
        if (warn) m_views.usage.Foreground(Brush(0xF5, 0x9E, 0x0B));
        else m_views.usage.Foreground(m_usageBrush);
        auto tip = usage.model.empty() ? text : usage.model + L"\n" + text;
        Controls::ToolTipService::SetToolTip(m_views.usage, tip.empty() ? nullptr : box_value(tip));
    }

    // 執行中要每秒更新經過時間；有額度資料時更新重置倒數
    void Agent::UpdateTimer()
    {
        bool needed = m_state.Status() == Core::AgentStatus::Working || (m_usage && (m_usage->fiveHour || m_usage->sevenDay));
        if (needed && !m_timer.IsRunning()) m_timer.Start();
        else if (!needed && m_timer.IsRunning()) m_timer.Stop();
    }
}
