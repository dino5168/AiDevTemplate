// AgentBridge.exe：Claude Code 的 hook／statusLine 指令，把 stdin 的 JSON 轉送給 Markdown Shell。
//
//   AgentBridge.exe hook         讀 stdin → 送到 \\.\pipe\%MDSHELL_PIPE%；不輸出、一律 exit 0
//   AgentBridge.exe statusline   同上，另外執行使用者原本的 statusLine 指令並印出它的輸出
//
// 傳給 App 的格式：第一行是種類（hook / statusline），其餘是 JSON 原文；一次連線一則訊息。
// 這個程式絕不能擋住 Claude Code：任何失敗都安靜地結束（exit 0）。

#define NOMINMAX
#include <windows.h>

#include <algorithm>

#include <string>

namespace
{
    std::string ReadAll(HANDLE handle)
    {
        std::string data;
        char buffer[16384];
        DWORD read = 0;
        while (ReadFile(handle, buffer, sizeof(buffer), &read, nullptr) && read > 0) data.append(buffer, read);
        return data;
    }

    std::wstring GetEnv(wchar_t const* name)
    {
        DWORD len = GetEnvironmentVariableW(name, nullptr, 0);
        if (len == 0) return {};
        std::wstring value(len, L'\0');
        len = GetEnvironmentVariableW(name, value.data(), len);
        value.resize(len);
        return value;
    }

    void SendToApp(std::string const& kind, std::string const& json)
    {
        auto name = GetEnv(L"MDSHELL_PIPE");
        if (name.empty()) return;   // 不是在 Markdown Shell 的終端機裡執行
        std::wstring path = L"\\\\.\\pipe\\" + name;

        HANDLE pipe = INVALID_HANDLE_VALUE;
        for (int attempt = 0; attempt < 50 && pipe == INVALID_HANDLE_VALUE; ++attempt)   // 最多約 1 秒
        {
            pipe = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
            if (pipe != INVALID_HANDLE_VALUE) break;
            DWORD error = GetLastError();
            if (error == ERROR_PIPE_BUSY) WaitNamedPipeW(path.c_str(), 20);
            else if (error == ERROR_FILE_NOT_FOUND) Sleep(20);   // App 正在建立下一個 pipe 實體，或 App 已關閉
            else return;
        }
        if (pipe == INVALID_HANDLE_VALUE) return;

        std::string message = kind + "\n" + json;
        size_t offset = 0;
        while (offset < message.size())
        {
            DWORD written = 0;
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(message.size() - offset, 1 << 20));
            if (!WriteFile(pipe, message.data() + offset, chunk, &written, nullptr)) break;
            offset += written;
        }
        CloseHandle(pipe);
    }

    // 使用者原本的 statusLine 指令由 App 寫在 %LOCALAPPDATA%\MarkdownShell\statusline-original.txt（UTF-8 一行）
    std::wstring OriginalStatusLineCommand()
    {
        auto folder = GetEnv(L"LOCALAPPDATA");
        if (folder.empty()) return {};
        HANDLE file = CreateFileW((folder + L"\\MarkdownShell\\statusline-original.txt").c_str(), GENERIC_READ,
            FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (file == INVALID_HANDLE_VALUE) return {};
        auto bytes = ReadAll(file);
        CloseHandle(file);
        if (bytes.starts_with("\xEF\xBB\xBF")) bytes.erase(0, 3);
        while (!bytes.empty() && (bytes.back() == '\r' || bytes.back() == '\n' || bytes.back() == ' ')) bytes.pop_back();
        if (bytes.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
        std::wstring text(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), text.data(), len);
        return text;
    }

    // 看起來是給 bash 用的指令（~/、$HOME、.sh）就交給 Git Bash，否則用 cmd.exe
    std::wstring ShellCommandLine(std::wstring const& command)
    {
        bool posix = command.find(L"~/") != std::wstring::npos || command.find(L"$HOME") != std::wstring::npos ||
            command.find(L".sh") != std::wstring::npos;
        if (posix)
        {
            for (auto bash : { L"C:\\Program Files\\Git\\bin\\bash.exe", L"C:\\Program Files (x86)\\Git\\bin\\bash.exe" })
            {
                if (GetFileAttributesW(bash) != INVALID_FILE_ATTRIBUTES)
                {
                    std::wstring escaped;
                    for (wchar_t c : command)
                    {
                        if (c == L'"' || c == L'\\') escaped.push_back(L'\\');
                        escaped.push_back(c);
                    }
                    return L"\"" + std::wstring(bash) + L"\" -c \"" + escaped + L"\"";
                }
            }
        }
        return L"cmd.exe /d /s /c \"" + command + L"\"";
    }

    // 執行原本的 statusLine 指令：stdin 給同一份 JSON，stdout 原樣印出；最多等 5 秒
    void RunOriginalStatusLine(std::string const& json)
    {
        auto command = OriginalStatusLineCommand();
        if (command.empty()) return;

        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        HANDLE inRead = nullptr, inWrite = nullptr;
        if (!CreatePipe(&inRead, &inWrite, &sa, 0)) return;
        SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si{};
        si.cb = sizeof(si);
        si.dwFlags = STARTF_USESTDHANDLES;
        si.hStdInput = inRead;
        si.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);   // 子行程直接寫到 Claude Code 讀的 stdout
        si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

        auto commandLine = ShellCommandLine(command);
        PROCESS_INFORMATION pi{};
        BOOL ok = CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
        CloseHandle(inRead);
        if (!ok)
        {
            CloseHandle(inWrite);
            return;
        }
        DWORD written = 0;
        WriteFile(inWrite, json.data(), static_cast<DWORD>(json.size()), &written, nullptr);
        CloseHandle(inWrite);
        if (WaitForSingleObject(pi.hProcess, 5000) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

int wmain(int argc, wchar_t** argv)
{
    std::wstring mode = argc > 1 ? argv[1] : L"hook";
    auto json = ReadAll(GetStdHandle(STD_INPUT_HANDLE));

    if (mode == L"statusline")
    {
        SendToApp("statusline", json);
        RunOriginalStatusLine(json);
    }
    else
    {
        SendToApp("hook", json);
    }
    return 0;
}
