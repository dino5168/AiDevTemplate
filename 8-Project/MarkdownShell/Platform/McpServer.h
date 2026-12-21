#pragma once
// 職責：MCP 伺服器：透過 McpChannel 接收 JSON-RPC，回應 initialize／ping／tools/list／tools/call；
//       工具＝工具資料夾中的 *.lua（每次 tools/list、tools/call 都重新掃描，腳本改了立即生效）。
// 依賴：Core/McpProtocol、Platform/McpChannel、Platform/LuaEngine
// 執行緒：每個連線一條背景執行緒，同一連線的請求依序處理；Options 的回呼都在背景執行緒呼叫

#include "Platform/LuaEngine.h"
#include "Platform/McpChannel.h"

#include <atomic>
#include <filesystem>
#include <functional>
#include <stop_token>
#include <string>
#include <vector>

namespace Platform
{
    class McpServer
    {
    public:
        struct Options
        {
            std::wstring serverName;                         // 例如 markdown-shell（Claude Code 的工具名稱是 mcp__<serverName>__<tool>）
            std::wstring instructions;                       // initialize 回應中給模型看的說明
            std::vector<std::filesystem::path> toolFolders;  // 依序掃描；後面資料夾的同名工具覆蓋前面的
            std::function<LuaEnvironment()> environment;     // 背景執行緒：每次載入／呼叫工具前取得
            std::function<void(std::wstring const&)> log;    // 背景執行緒：工具呼叫與錯誤
        };

        McpServer() = default;
        McpServer(McpServer const&) = delete;
        McpServer& operator=(McpServer const&) = delete;
        ~McpServer();

        bool Start(std::wstring const& pipeName, Options options);   // 失敗回傳 false
        void Stop();   // 取消執行中的工具並等連線結束；之後不能再 Start

        void SetEnabled(bool enabled);   // 關閉時工具清單是空的；會通知用戶端重新取得工具清單
        void NotifyToolsChanged();       // 送 notifications/tools/list_changed 給所有連線

    private:
        void OnMessage(int connection, std::wstring const& line);
        std::vector<LuaTool> ScanTools(LuaEnvironment const& environment);

        McpChannel m_channel;
        Options m_options;
        std::stop_source m_stop;
        std::atomic<bool> m_enabled{ true };
        bool m_started{ false };
    };
}
