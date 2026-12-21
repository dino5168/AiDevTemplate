#include "pch.h"
#include "Core/McpProtocol.h"

using namespace winrt::Windows::Data::Json;

namespace Core
{
    namespace
    {
        // 由新到舊；第一個是預設
        constexpr wchar_t const* SupportedVersions[] = { L"2025-06-18", L"2025-03-26", L"2024-11-05" };

        JsonObject Envelope(IJsonValue const& id)
        {
            JsonObject message;
            message.SetNamedValue(L"jsonrpc", JsonValue::CreateStringValue(L"2.0"));
            message.SetNamedValue(L"id", id ? id : JsonValue::CreateNullValue());
            return message;
        }
    }

    std::optional<McpRequest> ParseMcpRequest(std::wstring const& line)
    {
        JsonObject message{ nullptr };
        if (!JsonObject::TryParse(line, message)) return std::nullopt;
        auto method = message.TryLookup(L"method");
        if (!method || method.ValueType() != JsonValueType::String) return std::nullopt;

        McpRequest request;
        request.method = method.GetString();
        auto id = message.TryLookup(L"id");
        if (id && (id.ValueType() == JsonValueType::String || id.ValueType() == JsonValueType::Number)) request.id = id;
        auto params = message.TryLookup(L"params");
        request.params = params && params.ValueType() == JsonValueType::Object ? params.GetObject() : JsonObject{};
        return request;
    }

    std::wstring McpResponse(IJsonValue const& id, JsonObject const& result)
    {
        auto message = Envelope(id);
        message.SetNamedValue(L"result", result);
        return std::wstring(message.Stringify());
    }

    std::wstring McpErrorResponse(IJsonValue const& id, int code, std::wstring const& text)
    {
        JsonObject error;
        error.SetNamedValue(L"code", JsonValue::CreateNumberValue(code));
        error.SetNamedValue(L"message", JsonValue::CreateStringValue(text));
        auto message = Envelope(id);
        message.SetNamedValue(L"error", error);
        return std::wstring(message.Stringify());
    }

    std::wstring McpNotification(std::wstring const& method)
    {
        JsonObject message;
        message.SetNamedValue(L"jsonrpc", JsonValue::CreateStringValue(L"2.0"));
        message.SetNamedValue(L"method", JsonValue::CreateStringValue(method));
        return std::wstring(message.Stringify());
    }

    JsonObject McpInitializeResult(std::wstring const& requestedVersion, std::wstring const& serverName, std::wstring const& instructions)
    {
        std::wstring version = SupportedVersions[0];
        for (auto supported : SupportedVersions)
        {
            if (requestedVersion == supported) version = supported;
        }

        JsonObject tools;
        tools.SetNamedValue(L"listChanged", JsonValue::CreateBooleanValue(true));
        JsonObject capabilities;
        capabilities.SetNamedValue(L"tools", tools);
        JsonObject info;
        info.SetNamedValue(L"name", JsonValue::CreateStringValue(serverName));
        info.SetNamedValue(L"version", JsonValue::CreateStringValue(L"1.0.0"));

        JsonObject result;
        result.SetNamedValue(L"protocolVersion", JsonValue::CreateStringValue(version));
        result.SetNamedValue(L"capabilities", capabilities);
        result.SetNamedValue(L"serverInfo", info);
        if (!instructions.empty()) result.SetNamedValue(L"instructions", JsonValue::CreateStringValue(instructions));
        return result;
    }

    JsonObject McpToolsListResult(std::vector<McpToolInfo> const& tools)
    {
        JsonArray list;
        for (auto const& tool : tools)
        {
            JsonObject item;
            item.SetNamedValue(L"name", JsonValue::CreateStringValue(tool.name));
            item.SetNamedValue(L"description", JsonValue::CreateStringValue(tool.description));
            item.SetNamedValue(L"inputSchema", tool.inputSchema ? tool.inputSchema : JsonObject{});
            list.Append(item);
        }
        JsonObject result;
        result.SetNamedValue(L"tools", list);
        return result;
    }

    JsonObject McpToolCallResult(std::wstring const& text, bool isError)
    {
        JsonObject content;
        content.SetNamedValue(L"type", JsonValue::CreateStringValue(L"text"));
        content.SetNamedValue(L"text", JsonValue::CreateStringValue(text));
        JsonArray list;
        list.Append(content);
        JsonObject result;
        result.SetNamedValue(L"content", list);
        result.SetNamedValue(L"isError", JsonValue::CreateBooleanValue(isError));
        return result;
    }

    bool IsValidMcpToolName(std::wstring const& name)
    {
        if (name.empty() || name.size() > 64) return false;
        return std::ranges::all_of(name, [](wchar_t c)
        {
            return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-';
        });
    }
}
