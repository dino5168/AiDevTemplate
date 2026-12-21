#pragma once
// 職責：named pipe 伺服器，接收 AgentBridge.exe 轉送的 Claude Code hook／statusLine 訊息。
// 依賴：無
// 執行緒：Callbacks 在背景執行緒呼叫

#include <functional>
#include <string>
#include <thread>

namespace Platform
{
    // 每個連線是一則訊息：第一行是種類（hook / statusline），其餘是 JSON 原文（UTF-8）。
    class AgentChannel
    {
    public:
        using MessageCallback = std::function<void(std::wstring kind, std::wstring json)>;   // 背景執行緒

        AgentChannel() = default;
        AgentChannel(AgentChannel const&) = delete;
        AgentChannel& operator=(AgentChannel const&) = delete;
        ~AgentChannel();

        // name 是 pipe 名稱（不含 \\.\pipe\ 前綴）；失敗回傳 false
        bool Start(std::wstring const& name, MessageCallback callback);
        void Stop();

    private:
        void Loop();

        std::wstring m_path;
        MessageCallback m_callback;
        HANDLE m_stopEvent{ nullptr };
        std::thread m_thread;
    };
}
