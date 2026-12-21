#include "pch.h"
#include "Platform/AgentChannel.h"

namespace Platform
{
    namespace
    {
        constexpr DWORD BufferSize = 64 * 1024;
        constexpr size_t MaxMessage = 16 * 1024 * 1024;   // 太大的訊息（例如巨大的 tool_response）直接丟棄

        std::wstring FromUtf8(std::string_view bytes)
        {
            if (bytes.empty()) return {};
            int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>(len), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), out.data(), len);
            return out;
        }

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

    AgentChannel::~AgentChannel()
    {
        Stop();
    }

    bool AgentChannel::Start(std::wstring const& name, MessageCallback callback)
    {
        Stop();
        m_path = L"\\\\.\\pipe\\" + name;
        m_callback = std::move(callback);
        m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!m_stopEvent) return false;
        m_thread = std::thread([this] { Loop(); });
        return true;
    }

    void AgentChannel::Stop()
    {
        if (!m_stopEvent) return;
        SetEvent(m_stopEvent);
        if (m_thread.joinable()) m_thread.join();
        CloseHandle(m_stopEvent);
        m_stopEvent = nullptr;
    }

    void AgentChannel::Loop()
    {
        wil::unique_event ioEvent(wil::EventOptions::ManualReset);
        while (WaitForSingleObject(m_stopEvent, 0) == WAIT_TIMEOUT)
        {
            wil::unique_hfile pipe(CreateNamedPipeW(m_path.c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED,
                PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS,
                PIPE_UNLIMITED_INSTANCES, 0, BufferSize, 0, nullptr));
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

            // 讀到用戶端關閉（ERROR_BROKEN_PIPE）為止
            std::string data;
            std::string buffer(BufferSize, '\0');
            bool ok = true;
            for (;;)
            {
                ov = {};
                ov.hEvent = ioEvent.get();
                ioEvent.ResetEvent();
                DWORD read = 0;
                if (!ReadFile(pipe.get(), buffer.data(), BufferSize, &read, &ov))
                {
                    DWORD error = GetLastError();
                    if (error == ERROR_BROKEN_PIPE) break;
                    if (error != ERROR_IO_PENDING || !Wait(pipe.get(), ov, m_stopEvent, read))
                    {
                        ok = GetLastError() == ERROR_BROKEN_PIPE;
                        break;
                    }
                }
                if (read == 0) continue;
                if (data.size() + read > MaxMessage)
                {
                    ok = false;
                    break;
                }
                data.append(buffer.data(), read);
            }
            if (WaitForSingleObject(m_stopEvent, 0) != WAIT_TIMEOUT) return;
            if (!ok || data.empty()) continue;

            auto newline = data.find('\n');
            if (newline == std::string::npos) continue;
            std::string kind = data.substr(0, newline);
            if (!kind.empty() && kind.back() == '\r') kind.pop_back();
            m_callback(FromUtf8(kind), FromUtf8(std::string_view(data).substr(newline + 1)));
        }
    }
}
