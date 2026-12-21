#pragma once
// 職責：Agent 狀態機：依 hook 事件決定 Off／Idle／Working／NeedsYou／Done，以及是否該通知使用者。
// 依賴：Core/AgentEvent

#include "Core/AgentEvent.h"

#include <chrono>
#include <string>

namespace Core
{
    enum class AgentStatus
    {
        Off,        // 沒有 claude 在執行
        Idle,       // 就緒／等待輸入
        Working,    // 執行中
        NeedsYou,   // 等使用者核准權限或回答問題
        Done,       // 這一輪完成，輪到使用者
    };

    class AgentState
    {
    public:
        using Clock = std::chrono::system_clock;

        struct Change
        {
            bool changed{ false };   // 狀態或顯示的細節有變
            bool notify{ false };    // 剛進入 NeedsYou 或 Done，應通知使用者
        };

        Change Apply(AgentEvent const& event, Clock::time_point now);
        void Reset();   // shell 結束或重新啟動

        AgentStatus Status() const { return m_status; }
        std::wstring const& Detail() const { return m_detail; }   // 工具名稱、通知訊息、回覆摘要
        Clock::time_point WorkStarted() const { return m_workStarted; }   // 這一輪開始的時間
        Clock::time_point Finished() const { return m_finished; }         // 這一輪結束的時間
        std::wstring const& Cwd() const { return m_cwd; }

    private:
        Change Set(AgentStatus status, std::wstring detail, Clock::time_point now);

        AgentStatus m_status{ AgentStatus::Off };
        std::wstring m_detail;
        std::wstring m_sessionId;
        std::wstring m_cwd;
        Clock::time_point m_workStarted{};
        Clock::time_point m_finished{};
    };

    std::wstring AgentStatusText(AgentStatus status);   // 狀態的中文名稱
}
