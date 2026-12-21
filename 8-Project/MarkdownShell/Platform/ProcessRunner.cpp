#include "pch.h"
#include "Platform/ProcessRunner.h"
#include "Core/Text.h"

namespace Platform
{
    namespace
    {
        constexpr size_t MaxOutput = 4 * 1024 * 1024;

        std::wstring Base64(std::wstring const& text)
        {
            static constexpr char Table[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
            auto bytes = reinterpret_cast<unsigned char const*>(text.data());
            size_t size = text.size() * sizeof(wchar_t);   // UTF-16LE
            std::wstring out;
            out.reserve((size + 2) / 3 * 4);
            for (size_t i = 0; i < size; i += 3)
            {
                unsigned value = bytes[i] << 16;
                if (i + 1 < size) value |= bytes[i + 1] << 8;
                if (i + 2 < size) value |= bytes[i + 2];
                out.push_back(Table[(value >> 18) & 63]);
                out.push_back(Table[(value >> 12) & 63]);
                out.push_back(i + 1 < size ? Table[(value >> 6) & 63] : L'=');
                out.push_back(i + 2 < size ? Table[value & 63] : L'=');
            }
            return out;
        }

        // 不是合法 UTF-8（例如 cmd 的內建指令、舊程式用 OEM 字碼頁輸出）就從 OEM 字碼頁轉成 UTF-8
        std::string ToUtf8Output(std::string bytes)
        {
            if (bytes.empty()) return bytes;
            int size = static_cast<int>(bytes.size());
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), size, nullptr, 0) > 0) return bytes;
            int len = MultiByteToWideChar(CP_OEMCP, 0, bytes.data(), size, nullptr, 0);
            std::wstring text(static_cast<size_t>(len), L'\0');
            MultiByteToWideChar(CP_OEMCP, 0, bytes.data(), size, text.data(), len);
            return Core::ToUtf8(text);
        }

        std::wstring FindPowerShell()
        {
            wchar_t found[MAX_PATH]{};
            if (SearchPathW(nullptr, L"pwsh.exe", nullptr, MAX_PATH, found, nullptr)) return found;
            return L"powershell.exe";
        }

        std::wstring CommandLine(std::wstring const& command, CommandShell shell)
        {
            switch (shell)
            {
            case CommandShell::PowerShell:
            {
                // -EncodedCommand：不必處理引號跳脫；輸出一律 UTF-8
                auto script = L"[Console]::OutputEncoding = [Text.UTF8Encoding]::new($false); $ProgressPreference = 'SilentlyContinue'; " + command;
                return L"\"" + FindPowerShell() + L"\" -NoProfile -NonInteractive -ExecutionPolicy Bypass -EncodedCommand " + Base64(script);
            }
            case CommandShell::Cmd:
                return L"cmd.exe /d /s /c \"chcp 65001>nul & " + command + L"\"";
            default:
                return command;
            }
        }
    }

    std::expected<ProcessResult, std::wstring> RunProcess(std::wstring const& command, CommandShell shell,
        std::filesystem::path const& workingDirectory, std::chrono::milliseconds timeout, std::stop_token stop)
    {
        SECURITY_ATTRIBUTES sa{ sizeof(sa), nullptr, TRUE };
        wil::unique_handle readPipe, writePipe;
        if (!CreatePipe(readPipe.put(), writePipe.put(), &sa, 0)) return std::unexpected(L"無法建立管道");
        SetHandleInformation(readPipe.get(), HANDLE_FLAG_INHERIT, 0);
        wil::unique_hfile input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr));
        if (!input) return std::unexpected(L"無法開啟 NUL");

        // 只讓子行程繼承這兩個 handle
        SIZE_T attrSize = 0;
        InitializeProcThreadAttributeList(nullptr, 1, 0, &attrSize);
        std::vector<char> attrBuffer(attrSize);
        auto attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrBuffer.data());
        if (!InitializeProcThreadAttributeList(attributes, 1, 0, &attrSize)) return std::unexpected(L"無法建立行程屬性");
        auto cleanupAttributes = wil::scope_exit([&] { DeleteProcThreadAttributeList(attributes); });
        HANDLE inherited[] = { writePipe.get(), input.get() };
        UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherited, sizeof(inherited), nullptr, nullptr);

        STARTUPINFOEXW si{};
        si.StartupInfo.cb = sizeof(si);
        si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
        si.StartupInfo.hStdInput = input.get();
        si.StartupInfo.hStdOutput = writePipe.get();
        si.StartupInfo.hStdError = writePipe.get();
        si.lpAttributeList = attributes;

        wil::unique_handle job(CreateJobObjectW(nullptr, nullptr));
        if (!job) return std::unexpected(L"無法建立 Job 物件");
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
        limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job.get(), JobObjectExtendedLimitInformation, &limits, sizeof(limits));

        auto commandLine = CommandLine(command, shell);
        auto directory = workingDirectory.wstring();
        PROCESS_INFORMATION pi{};
        if (!CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, TRUE,
            CREATE_NO_WINDOW | CREATE_SUSPENDED | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, nullptr,
            directory.empty() ? nullptr : directory.c_str(), &si.StartupInfo, &pi))
        {
            DWORD error = GetLastError();
            return std::unexpected(L"無法執行指令（錯誤碼 " + std::to_wstring(error) + L"）");
        }
        wil::unique_handle process(pi.hProcess);
        wil::unique_handle thread(pi.hThread);
        AssignProcessToJobObject(job.get(), process.get());
        ResumeThread(thread.get());
        writePipe.reset();   // 只剩子行程持有寫入端，全部結束時 ReadFile 才會收到 EOF

        ProcessResult result;
        std::thread reader([&result, pipe = readPipe.get()]
        {
            char buffer[8192];
            DWORD read = 0;
            while (ReadFile(pipe, buffer, sizeof(buffer), &read, nullptr) && read > 0)
            {
                if (result.output.size() < MaxOutput) result.output.append(buffer, std::min<size_t>(read, MaxOutput - result.output.size()));
            }
        });

        auto deadline = std::chrono::steady_clock::now() + timeout;
        for (;;)
        {
            if (WaitForSingleObject(process.get(), 50) == WAIT_OBJECT_0) break;
            if (stop.stop_requested()) result.canceled = true;
            else if (std::chrono::steady_clock::now() >= deadline) result.timedOut = true;
            else continue;
            break;
        }
        // 主行程結束後，留在背景的子行程也一起結束（否則它們持有寫入端，讀取會一直等）
        TerminateJobObject(job.get(), 1);
        reader.join();
        result.output = ToUtf8Output(std::move(result.output));
        if (!result.timedOut && !result.canceled) GetExitCodeProcess(process.get(), &result.exitCode);
        else result.exitCode = 1;
        return result;
    }
}
