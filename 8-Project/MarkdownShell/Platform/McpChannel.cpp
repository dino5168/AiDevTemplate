#include "pch.h"
#include "Platform/McpChannel.h"
#include "Core/Text.h"

namespace Platform
{
    namespace
    {
        constexpr DWORD BufferSize = 64 * 1024;
        constexpr size_t MaxLine = 32 * 1024 * 1024;

        // 等待 overlapped 操作完成或 stop 事件；回傳 false 代表要停止或發生錯誤
        bool Wait(HANDLE pipe, OVERLAPPED& ov, HANDLE stopEvent, DWORD& transferred)
        {
            HANDLE handles[] = { ov.hEvent, stopEvent };
            if (WaitForMultipleObjects(2, handles, FALSE, INFINITE) != WAIT_OBJECT_0)
            {
                CancelIoEx(pipe, &ov);
                GetOverlappedResult(pipe, &ov, &transferred, TRUE);
                return false;
            }
            return GetOverlappedResult(pipe, &ov, &transferred, FALSE) != FALSE;
        }
    }

    McpChannel::~McpChannel()
    {
        Stop();
    }

    bool McpChannel::Start(std::wstring const& name, Callbacks callbacks)
    {
        Stop();
        m_path = L"\\\\.\\pipe\\" + name;
        m_callbacks = std::move(callbacks);
        m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!m_stopEvent) return false;
        m_acceptThread = std::thread([this] { AcceptLoop(); });
        return true;
    }

    void McpChannel::Stop()
    {
        if (!m_stopEvent) return;
        SetEvent(m_stopEvent);
        if (m_acceptThread.joinable()) m_acceptThread.join();

        std::map<int, std::shared_ptr<Connection>> connections;
        {
            std::lock_guard lock(m_lock);
            connections.swap(m_connections);
        }
        for (auto& [id, connection] : connections)
        {
            CancelIoEx(connection->pipe, nullptr);
            if (connection->thread.joinable()) connection->thread.join();
            CloseHandle(connection->pipe);
        }
        CloseHandle(m_stopEvent);
        m_stopEvent = nullptr;
    }

    void McpChannel::Send(int id, std::wstring const& line)
    {
        std::shared_ptr<Connection> connection;
        {
            std::lock_guard lock(m_lock);
            auto it = m_connections.find(id);
            if (it == m_connections.end()) return;
            connection = it->second;
        }
        Write(*connection, Core::ToUtf8(line) + "\n");
    }

    void McpChannel::Broadcast(std::wstring const& line)
    {
        std::vector<std::shared_ptr<Connection>> connections;
        {
            std::lock_guard lock(m_lock);
            for (auto& [id, connection] : m_connections) connections.push_back(connection);
        }
        auto bytes = Core::ToUtf8(line) + "\n";
        for (auto& connection : connections) Write(*connection, bytes);
    }

    void McpChannel::Write(Connection& connection, std::string const& bytes)
    {
        if (connection.finished) return;
        std::lock_guard lock(connection.writeLock);
        wil::unique_event done(wil::EventOptions::ManualReset);
        size_t offset = 0;
        while (offset < bytes.size())
        {
            OVERLAPPED ov{};
            ov.hEvent = done.get();
            done.ResetEvent();
            DWORD written = 0;
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(bytes.size() - offset, 1 << 20));
            if (!WriteFile(connection.pipe, bytes.data() + offset, chunk, &written, &ov))
            {
                if (GetLastError() != ERROR_IO_PENDING || !Wait(connection.pipe, ov, m_stopEvent, written)) return;
            }
            offset += written;
        }
    }

    void McpChannel::ReapFinished()
    {
        std::vector<std::shared_ptr<Connection>> finished;
        {
            std::lock_guard lock(m_lock);
            for (auto it = m_connections.begin(); it != m_connections.end();)
            {
                if (it->second->finished)
                {
                    finished.push_back(it->second);
                    it = m_connections.erase(it);
                }
                else ++it;
            }
        }
        for (auto& connection : finished)
        {
            if (connection->thread.joinable()) connection->thread.join();
            CloseHandle(connection->pipe);
        }
    }

    void McpChannel::AcceptLoop()
    {
        wil::unique_event ioEvent(wil::EventOptions::ManualReset);
        while (WaitForSingleObject(m_stopEvent, 0) == WAIT_TIMEOUT)
        {
            ReapFinished();
            wil::unique_hfile pipe(CreateNamedPipeW(m_path.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                PIPE_UNLIMITED_INSTANCES, BufferSize, BufferSize, 0, nullptr));
            if (!pipe)
            {
                if (WaitForSingleObject(m_stopEvent, 1000) != WAIT_TIMEOUT) return;   // 稍後重試
                continue;
            }

            OVERLAPPED ov{};
            ov.hEvent = ioEvent.get();
            ioEvent.ResetEvent();
            DWORD transferred = 0;
            if (!ConnectNamedPipe(pipe.get(), &ov))
            {
                DWORD error = GetLastError();
                if (error == ERROR_IO_PENDING)
                {
                    if (!Wait(pipe.get(), ov, m_stopEvent, transferred)) continue;
                }
                else if (error != ERROR_PIPE_CONNECTED)
                {
                    continue;
                }
            }

            auto connection = std::make_shared<Connection>();
            connection->pipe = pipe.release();
            std::lock_guard lock(m_lock);
            connection->id = m_nextId++;
            m_connections[connection->id] = connection;
            connection->thread = std::thread([this, connection] { ReadLoop(connection); });
        }
    }

    // 讀到用戶端關閉為止；每遇到 \n 就交出一行
    void McpChannel::ReadLoop(std::shared_ptr<Connection> connection)
    {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);   // 回呼會用到 Windows.Data.Json
        wil::unique_event ioEvent(wil::EventOptions::ManualReset);
        std::string pending;
        std::string buffer(BufferSize, '\0');
        for (;;)
        {
            OVERLAPPED ov{};
            ov.hEvent = ioEvent.get();
            ioEvent.ResetEvent();
            DWORD read = 0;
            if (!ReadFile(connection->pipe, buffer.data(), BufferSize, &read, &ov))
            {
                if (GetLastError() != ERROR_IO_PENDING || !Wait(connection->pipe, ov, m_stopEvent, read)) break;
            }
            if (read == 0) continue;
            pending.append(buffer.data(), read);

            size_t start = 0;
            for (size_t newline; (newline = pending.find('\n', start)) != std::string::npos; start = newline + 1)
            {
                std::string_view line(pending.data() + start, newline - start);
                if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
                if (!line.empty()) m_callbacks.message(connection->id, Core::FromUtf8(line));
                if (WaitForSingleObject(m_stopEvent, 0) != WAIT_TIMEOUT) break;
            }
            pending.erase(0, start);
            if (pending.size() > MaxLine || WaitForSingleObject(m_stopEvent, 0) != WAIT_TIMEOUT) break;
        }
        connection->finished = true;
        if (WaitForSingleObject(m_stopEvent, 0) == WAIT_TIMEOUT) m_callbacks.closed(connection->id);
        winrt::uninit_apartment();
    }
}
