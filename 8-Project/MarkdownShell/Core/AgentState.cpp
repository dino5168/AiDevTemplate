#include "pch.h"
#include "Core/AgentState.h"

namespace Core
{
    namespace
    {
        // 需要使用者回應的通知種類
        bool NeedsInput(std::wstring const& type)
        {
            return type == L"permission_prompt" || type == L"agent_needs_input" || type == L"elicitation_dialog" ||
                type == L"elicitation_url_dialog";
        }

        // 回覆摘要：第一個非空白行，最多 80 字
        std::wstring Summary(std::wstring const& text)
        {
            size_t start = text.find_first_not_of(L" \t\r\n");
            if (start == std::wstring::npos) return {};
            size_t end = text.find_first_of(L"\r\n", start);
            auto line = text.substr(start, end == std::wstring::npos ? std::wstring::npos : end - start);
            if (line.size() > 80) line = line.substr(0, 79) + L"…";
            return line;
        }
    }

    AgentState::Change AgentState::Set(AgentStatus status, std::wstring detail, Clock::time_point now)
    {
        Change change;
        change.changed = status != m_status || detail != m_detail;
        change.notify = status != m_status && (status == AgentStatus::NeedsYou || status == AgentStatus::Done);
        if (status == AgentStatus::Working && m_status != AgentStatus::Working && m_status != AgentStatus::NeedsYou)
        {
            m_workStarted = now;
        }
        if (status == AgentStatus::Done) m_finished = now;
        m_status = status;
        m_detail = std::move(detail);
        return change;
    }

    AgentState::Change AgentState::Apply(AgentEvent const& event, Clock::time_point now)
    {
        auto const& name = event.name;
        if (name == L"SessionStart")
        {
            m_sessionId = event.sessionId;
            m_cwd = event.cwd;
            return Set(AgentStatus::Idle, {}, now);
        }

        // 只追蹤主 session；SessionStart 之前（例如 App 晚啟動）收到的事件就採用它的 session
        if (m_sessionId.empty()) m_sessionId = event.sessionId;
        else if (!event.sessionId.empty() && event.sessionId != m_sessionId) return {};
        if (m_cwd.empty()) m_cwd = event.cwd;

        if (name == L"SessionEnd")
        {
            m_sessionId.clear();
            return Set(AgentStatus::Off, {}, now);
        }
        if (event.subagent || name == L"SubagentStop") return {};   // subagent 的事件不改變主狀態

        if (name == L"UserPromptSubmit") return Set(AgentStatus::Working, {}, now);
        if (name == L"PreToolUse" || name == L"PostToolUse") return Set(AgentStatus::Working, event.toolName, now);
        if (name == L"PermissionRequest") return Set(AgentStatus::NeedsYou, L"要求使用 " + event.toolName, now);
        if (name == L"Notification")
        {
            if (NeedsInput(event.notificationType)) return Set(AgentStatus::NeedsYou, event.message, now);
            if (event.notificationType == L"idle_prompt" && m_status != AgentStatus::Done) return Set(AgentStatus::Idle, {}, now);
            return {};
        }
        if (name == L"Stop") return Set(AgentStatus::Done, Summary(event.lastMessage), now);
        return {};
    }

    void AgentState::Reset()
    {
        m_status = AgentStatus::Off;
        m_detail.clear();
        m_sessionId.clear();
        m_cwd.clear();
    }

    std::wstring AgentStatusText(AgentStatus status)
    {
        switch (status)
        {
        case AgentStatus::Idle: return L"Claude 就緒";
        case AgentStatus::Working: return L"執行中";
        case AgentStatus::NeedsYou: return L"需要你";
        case AgentStatus::Done: return L"已完成";
        default: return {};
        }
    }
}
