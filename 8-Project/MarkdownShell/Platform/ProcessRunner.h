#pragma once
// 職責：執行外部指令並取得輸出（stdout＋stderr 合併），有逾時與取消；整個行程樹放在 Job 中，逾時或取消時一起結束。
// 依賴：Core/Text
// 執行緒：任何執行緒（會阻塞到行程結束、逾時或取消）

#include <chrono>
#include <expected>
#include <filesystem>
#include <stop_token>
#include <string>

namespace Platform
{
    enum class CommandShell { PowerShell, Cmd, None };   // None＝commandLine 直接交給 CreateProcess

    struct ProcessResult
    {
        DWORD exitCode{ 0 };
        std::string output;      // UTF-8（不是合法 UTF-8 的輸出視為 OEM 字碼頁並轉換）；超過上限時截斷
        bool timedOut{ false };
        bool canceled{ false };
    };

    // workingDirectory 空＝目前資料夾；無法啟動時回傳錯誤訊息
    std::expected<ProcessResult, std::wstring> RunProcess(std::wstring const& command, CommandShell shell,
        std::filesystem::path const& workingDirectory, std::chrono::milliseconds timeout, std::stop_token stop);
}
