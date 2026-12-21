#pragma once
// 職責：MCP（Model Context Protocol）的 JSON-RPC 2.0 訊息：解析請求、產生 initialize／tools/list／tools/call 的回應。
//       傳輸格式是「一行一則 JSON」（stdio transport）；這裡只處理單行文字，不碰 I/O。
// 依賴：無

#include <optional>
#include <string>
#include <vector>

namespace Core
{
    struct McpRequest
    {
        winrt::Windows::Data::Json::IJsonValue id{ nullptr };       // nullptr＝通知（不需回應）
        std::wstring method;
        winrt::Windows::Data::Json::JsonObject params{ nullptr };   // 一定有值（沒有 params 時是空物件）
    };

    // 不是 JSON-RPC 請求或通知（例如回應、壞掉的 JSON）回傳 nullopt
    std::optional<McpRequest> ParseMcpRequest(std::wstring const& line);

    // 回應／通知：回傳單行 JSON（不含換行）
    std::wstring McpResponse(winrt::Windows::Data::Json::IJsonValue const& id, winrt::Windows::Data::Json::JsonObject const& result);
    std::wstring McpErrorResponse(winrt::Windows::Data::Json::IJsonValue const& id, int code, std::wstring const& message);
    std::wstring McpNotification(std::wstring const& method);

    constexpr int McpMethodNotFound = -32601;
    constexpr int McpInvalidParams = -32602;

    struct McpToolInfo
    {
        std::wstring name;
        std::wstring description;
        winrt::Windows::Data::Json::JsonObject inputSchema{ nullptr };   // JSON Schema（type＝object）
    };

    // requestedVersion：用戶端要求的協定版本；支援就沿用，否則回傳伺服器支援的最新版
    winrt::Windows::Data::Json::JsonObject McpInitializeResult(std::wstring const& requestedVersion, std::wstring const& serverName,
        std::wstring const& instructions);
    winrt::Windows::Data::Json::JsonObject McpToolsListResult(std::vector<McpToolInfo> const& tools);
    winrt::Windows::Data::Json::JsonObject McpToolCallResult(std::wstring const& text, bool isError);

    bool IsValidMcpToolName(std::wstring const& name);   // ^[A-Za-z0-9_-]{1,64}$
}
