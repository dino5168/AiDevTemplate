#pragma once
// 職責：把 Claude Code hook／statusLine 的 JSON 解析成 AgentEvent／AgentUsage。
// 依賴：無

#include <cstdint>
#include <optional>
#include <string>

namespace Core
{
    // hook 的 stdin JSON 中，App 用得到的欄位（見 code.claude.com/docs/en/hooks）
    struct AgentEvent
    {
        std::wstring name;               // hook_event_name：SessionStart、PreToolUse、Stop…
        std::wstring sessionId;          // session_id
        std::wstring cwd;
        std::wstring toolName;           // PreToolUse／PostToolUse／PermissionRequest 的 tool_name
        std::wstring message;            // Notification 的 message
        std::wstring notificationType;   // Notification 的 notification_type（permission_prompt、idle_prompt…）
        std::wstring lastMessage;        // Stop 的 last_assistant_message
        bool subagent{ false };          // 有 agent_id（subagent 內觸發）
    };

    // 某個額度時段（5 小時／7 天）
    struct RateWindow
    {
        double usedPercent{ 0 };
        std::int64_t resetsAt{ 0 };      // Unix 秒；0＝未知
    };

    // statusLine 的 stdin JSON 中，額度與用量相關的欄位（見 code.claude.com/docs/en/statusline）
    struct AgentUsage
    {
        std::optional<RateWindow> fiveHour;      // rate_limits.five_hour（只有 Pro／Max 才有）
        std::optional<RateWindow> sevenDay;      // rate_limits.seven_day
        std::optional<double> contextPercent;    // context_window.used_percentage
        std::optional<double> costUsd;           // cost.total_cost_usd
        std::wstring model;                      // model.display_name
    };

    std::optional<AgentEvent> ParseAgentEvent(std::wstring const& json);   // 不是合法的 hook JSON 回傳 nullopt
    std::optional<AgentUsage> ParseAgentUsage(std::wstring const& json);   // 不是合法 JSON 回傳 nullopt
}
