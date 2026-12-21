#include "pch.h"
#include "Core/AgentEvent.h"

using namespace winrt::Windows::Data::Json;

namespace Core
{
    namespace
    {
        std::wstring String(JsonObject const& obj, wchar_t const* name)
        {
            auto value = obj.TryLookup(name);
            if (!value || value.ValueType() != JsonValueType::String) return {};
            return std::wstring(value.GetString());
        }

        std::optional<double> Number(JsonObject const& obj, wchar_t const* name)
        {
            auto value = obj.TryLookup(name);
            if (!value || value.ValueType() != JsonValueType::Number) return std::nullopt;
            return value.GetNumber();
        }

        JsonObject Object(JsonObject const& obj, wchar_t const* name)
        {
            auto value = obj.TryLookup(name);
            if (!value || value.ValueType() != JsonValueType::Object) return nullptr;
            return value.GetObject();
        }

        std::optional<RateWindow> Window(JsonObject const& limits, wchar_t const* name)
        {
            if (!limits) return std::nullopt;
            auto window = Object(limits, name);
            if (!window) return std::nullopt;
            auto used = Number(window, L"used_percentage");
            if (!used) return std::nullopt;
            return RateWindow{ *used, static_cast<std::int64_t>(Number(window, L"resets_at").value_or(0)) };
        }
    }

    std::optional<AgentEvent> ParseAgentEvent(std::wstring const& json)
    {
        JsonObject obj{ nullptr };
        if (!JsonObject::TryParse(json, obj)) return std::nullopt;
        AgentEvent event;
        event.name = String(obj, L"hook_event_name");
        if (event.name.empty()) return std::nullopt;
        event.sessionId = String(obj, L"session_id");
        event.cwd = String(obj, L"cwd");
        event.toolName = String(obj, L"tool_name");
        event.message = String(obj, L"message");
        event.notificationType = String(obj, L"notification_type");
        event.lastMessage = String(obj, L"last_assistant_message");
        event.subagent = !String(obj, L"agent_id").empty();
        return event;
    }

    std::optional<AgentUsage> ParseAgentUsage(std::wstring const& json)
    {
        JsonObject obj{ nullptr };
        if (!JsonObject::TryParse(json, obj)) return std::nullopt;
        AgentUsage usage;
        auto limits = Object(obj, L"rate_limits");
        usage.fiveHour = Window(limits, L"five_hour");
        usage.sevenDay = Window(limits, L"seven_day");
        if (auto context = Object(obj, L"context_window")) usage.contextPercent = Number(context, L"used_percentage");
        if (auto cost = Object(obj, L"cost")) usage.costUsd = Number(cost, L"total_cost_usd");
        if (auto model = Object(obj, L"model")) usage.model = String(model, L"display_name");
        return usage;
    }
}
