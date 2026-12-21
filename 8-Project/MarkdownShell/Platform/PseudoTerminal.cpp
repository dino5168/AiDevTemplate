#include "pch.h"
#include "Platform/PseudoTerminal.h"

namespace Platform
{
    namespace
    {
        std::string ToUtf8(std::wstring_view text)
        {
            if (text.empty()) return {};
            int len = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
            std::string out(static_cast<size_t>(len), '\0');
            WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), len, nullptr, nullptr);
            return out;
        }

        std::wstring FromUtf8(std::string_view bytes)
        {
            if (bytes.empty()) return {};
            int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
            std::wstring out(static_cast<size_t>(len), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), out.data(), len);
            return out;
        }

        // 回傳 bytes 中「完整 UTF-8 字元」的長度；結尾被切斷的多位元組字元留到下一次一起解碼
        size_t CompleteUtf8Length(std::string const& bytes)
        {
            size_t n = bytes.size();
            for (size_t back = 1; back <= 4 && back <= n; ++back)
            {
                auto c = static_cast<unsigned char>(bytes[n - back]);
                if ((c & 0xC0) == 0x80) continue;   // 延續位元組，繼續往前找開頭
                size_t need = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 1;
                return back >= need ? n : n - back;
            }
            return n;
        }

        std::wstring FindShell()
        {
            wchar_t buffer[MAX_PATH]{};
            if (SearchPathW(nullptr, L"pwsh.exe", nullptr, MAX_PATH, buffer, nullptr)) return buffer;
            wchar_t systemDir[MAX_PATH]{};
            GetSystemDirectoryW(systemDir, MAX_PATH);
            return std::wstring(systemDir) + L"\\WindowsPowerShell\\v1.0\\powershell.exe";
        }

        // 目前行程的環境變數＋overrides，組成 CreateProcess 用的環境區塊（名稱不分大小寫）
        std::wstring BuildEnvironment(std::vector<std::pair<std::wstring, std::wstring>> const& overrides)
        {
            std::wstring block;
            if (auto strings = GetEnvironmentStringsW())
            {
                for (auto p = strings; *p; p += wcslen(p) + 1)
                {
                    std::wstring_view entry(p);
                    auto eq = entry.find(L'=', 1);   // 開頭的 '=' 是隱藏變數（例如 =C:）
                    auto name = entry.substr(0, eq);
                    bool replaced = std::ranges::any_of(overrides, [&](auto const& o)
                    {
                        return CompareStringOrdinal(o.first.c_str(), static_cast<int>(o.first.size()),
                            name.data(), static_cast<int>(name.size()), TRUE) == CSTR_EQUAL;
                    });
                    if (!replaced) block.append(entry).push_back(L'\0');
                }
                FreeEnvironmentStringsW(strings);
            }
            for (auto const& [name, value] : overrides) block.append(name).append(L"=").append(value).push_back(L'\0');
            block.push_back(L'\0');
            return block;
        }

        void CloseIf(HANDLE& h)
        {
            if (h)
            {
                CloseHandle(h);
                h = nullptr;
            }
        }
    }

    PseudoTerminal::~PseudoTerminal()
    {
        Stop();
    }

    bool PseudoTerminal::Start(std::wstring const& workingDirectory, short cols, short rows, Callbacks callbacks, std::wstring& error,
        Options const& options)
    {
        Stop();
        m_callbacks = std::move(callbacks);
        m_stopping = false;
        m_exited = false;

        HANDLE inputRead = nullptr, outputWrite = nullptr;
        if (!CreatePipe(&inputRead, &m_inputWrite, nullptr, 0) || !CreatePipe(&m_outputRead, &outputWrite, nullptr, 0))
        {
            error = L"無法建立管線（錯誤碼 " + std::to_wstring(GetLastError()) + L"）";
            CloseIf(inputRead);
            CloseIf(m_inputWrite);
            CloseIf(m_outputRead);
            return false;
        }

        HRESULT hr = CreatePseudoConsole({ std::max<short>(cols, 2), std::max<short>(rows, 1) }, inputRead, outputWrite, 0, &m_console);
        // ConPTY 已複製這兩個 handle，自己這份要關掉，否則 shell 結束時讀取端收不到 broken pipe
        CloseHandle(inputRead);
        CloseHandle(outputWrite);
        if (FAILED(hr))
        {
            wchar_t code[16];
            swprintf_s(code, L"%08X", static_cast<uint32_t>(hr));
            error = L"無法建立虛擬主控台（ConPTY，HRESULT 0x" + std::wstring(code) + L"）";
            m_console = nullptr;
            CloseIf(m_inputWrite);
            CloseIf(m_outputRead);
            return false;
        }

        SIZE_T attrSize = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
        std::vector<std::byte> attrBuffer(attrSize);
        auto attrs = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuffer.data());
        InitializeProcThreadAttributeList(attrs, 1, 0, &attrSize);
        UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, m_console, sizeof(m_console), nullptr, nullptr);

        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        // 明確給空的標準 handle，避免子行程繼承到本程式自己的標準 handle 而不是 ConPTY
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.lpAttributeList = attrs;

        auto shellPath = FindShell();
        m_shellName = shellPath.ends_with(L"pwsh.exe") ? L"PowerShell 7" : L"Windows PowerShell";
        std::wstring commandLine = L"\"" + shellPath + L"\" -NoLogo";
        if (!options.startupCommand.empty())
        {
            // 在使用者的 profile 之後執行；-NoExit 讓 shell 留著給使用者操作
            commandLine += L" -NoExit -Command \"" + options.startupCommand + L"\"";
        }
        auto environment = options.environment.empty() ? std::wstring() : BuildEnvironment(options.environment);

        PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE,
            EXTENDED_STARTUPINFO_PRESENT | CREATE_UNICODE_ENVIRONMENT, environment.empty() ? nullptr : environment.data(),
            workingDirectory.empty() ? nullptr : workingDirectory.c_str(), &si.StartupInfo, &pi);
        DWORD lastError = GetLastError();
        DeleteProcThreadAttributeList(attrs);
        if (!ok)
        {
            error = L"無法啟動 " + shellPath + L"（錯誤碼 " + std::to_wstring(lastError) + L"）";
            ClosePseudoConsole(m_console);
            m_console = nullptr;
            CloseIf(m_inputWrite);
            CloseIf(m_outputRead);
            return false;
        }
        CloseHandle(pi.hThread);
        m_process = pi.hProcess;

        m_reader = std::thread([this] { ReadLoop(); });
        m_writer = std::thread([this] { WriteLoop(); });
        m_waiter = std::thread([this] { WaitLoop(); });
        return true;
    }

    void PseudoTerminal::Stop()
    {
        if (!m_process && !m_console) return;
        m_stopping = true;

        {
            std::lock_guard lock(m_writeLock);
            m_writeQueue.clear();
        }
        m_writeSignal.notify_all();
        if (m_writer.joinable())
        {
            CancelSynchronousIo(m_writer.native_handle());   // 管線滿時 WriteFile 可能卡住
            m_writer.join();
        }

        // 先直接結束 shell：若只關閉虛擬主控台，pwsh 收到 CTRL_CLOSE_EVENT 後系統會等滿 5 秒才強制結束，
        // 關視窗或重新啟動都會卡住。shell 底下其他還附在主控台上的程式，關閉主控台時會一併結束。
        if (m_process && WaitForSingleObject(m_process, 0) == WAIT_TIMEOUT)
        {
            TerminateProcess(m_process, 1);
            WaitForSingleObject(m_process, 2000);
        }
        if (m_waiter.joinable()) m_waiter.join();
        // 讀取執行緒還在跑，ConPTY 收尾時寫出的資料會被讀走，不會卡住
        if (m_console)
        {
            ClosePseudoConsole(m_console);
            m_console = nullptr;
        }
        if (m_reader.joinable())
        {
            CancelSynchronousIo(m_reader.native_handle());
            m_reader.join();
        }

        CloseIf(m_process);
        CloseIf(m_inputWrite);
        CloseIf(m_outputRead);
    }

    void PseudoTerminal::Write(std::wstring const& text)
    {
        if (text.empty() || !m_inputWrite || m_stopping) return;
        {
            std::lock_guard lock(m_writeLock);
            m_writeQueue.push_back(ToUtf8(text));
        }
        m_writeSignal.notify_one();
    }

    void PseudoTerminal::Resize(short cols, short rows)
    {
        if (m_console && cols > 0 && rows > 0)
        {
            ResizePseudoConsole(m_console, { cols, rows });
        }
    }

    void PseudoTerminal::ReadLoop()
    {
        std::vector<char> buffer(64 * 1024);
        std::string pending;
        for (;;)
        {
            DWORD read = 0;
            if (!ReadFile(m_outputRead, buffer.data(), static_cast<DWORD>(buffer.size()), &read, nullptr) || read == 0) break;
            pending.append(buffer.data(), read);
            size_t complete = CompleteUtf8Length(pending);
            if (complete == 0) continue;
            auto text = FromUtf8(std::string_view(pending).substr(0, complete));
            pending.erase(0, complete);
            // 停止中仍送出：shell 自己結束時最後的輸出（例如錯誤訊息）才不會遺失；
            // 重新啟動時由呼叫端在 Stop() 之後丟掉殘留輸出
            if (m_callbacks.output) m_callbacks.output(std::move(text));
        }
    }

    void PseudoTerminal::WriteLoop()
    {
        for (;;)
        {
            std::string data;
            {
                std::unique_lock lock(m_writeLock);
                m_writeSignal.wait(lock, [this] { return m_stopping || !m_writeQueue.empty(); });
                if (m_stopping) return;
                while (!m_writeQueue.empty())
                {
                    data += m_writeQueue.front();
                    m_writeQueue.pop_front();
                }
            }
            size_t offset = 0;
            while (offset < data.size())
            {
                DWORD written = 0;
                if (!WriteFile(m_inputWrite, data.data() + offset, static_cast<DWORD>(data.size() - offset), &written, nullptr)) return;
                offset += written;
            }
        }
    }

    void PseudoTerminal::WaitLoop()
    {
        WaitForSingleObject(m_process, INFINITE);
        m_exited = true;
        if (m_stopping) return;
        DWORD code = 0;
        GetExitCodeProcess(m_process, &code);
        if (m_callbacks.exited) m_callbacks.exited(code);
    }
}
