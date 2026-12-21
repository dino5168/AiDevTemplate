#pragma once
// 職責：雙向 named pipe 伺服器（MCP 用）：可同時多個連線，每則訊息是一行 UTF-8 文字（以 \n 分隔）。
//       用戶端是 AgentBridge.exe mcp（把 Claude Code 的 stdio 轉到這個 pipe）。
// 依賴：無
// 執行緒：每個連線一條背景執行緒；Callbacks 在該連線的執行緒上依序呼叫。Send／Broadcast 可在任何執行緒呼叫。

#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace Platform
{
    class McpChannel
    {
    public:
        struct Callbacks
        {
            std::function<void(int connection, std::wstring const& line)> message;   // 背景執行緒（該連線的）
            std::function<void(int connection)> closed;                              // 背景執行緒
        };

        McpChannel() = default;
        McpChannel(McpChannel const&) = delete;
        McpChannel& operator=(McpChannel const&) = delete;
        ~McpChannel();

        // name 是 pipe 名稱（不含 \\.\pipe\ 前綴）；失敗回傳 false
        bool Start(std::wstring const& name, Callbacks callbacks);
        void Stop();   // 會等所有連線的執行緒結束（Callbacks 要能被中斷）

        void Send(int connection, std::wstring const& line);   // line 不可含換行；連線已關閉時忽略
        void Broadcast(std::wstring const& line);

    private:
        struct Connection
        {
            int id{ 0 };
            HANDLE pipe{ nullptr };
            std::mutex writeLock;
            std::thread thread;
            std::atomic<bool> finished{ false };
        };

        void AcceptLoop();
        void ReadLoop(std::shared_ptr<Connection> connection);
        void Write(Connection& connection, std::string const& bytes);
        void ReapFinished();

        std::wstring m_path;
        Callbacks m_callbacks;
        HANDLE m_stopEvent{ nullptr };
        std::thread m_acceptThread;
        std::mutex m_lock;
        std::map<int, std::shared_ptr<Connection>> m_connections;
        int m_nextId{ 1 };
    };
}
