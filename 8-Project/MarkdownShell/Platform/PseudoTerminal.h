#pragma once
// 職責：以 ConPTY 執行 PowerShell，收送 VT 文字流。
// 依賴：無
// 執行緒：Callbacks 在背景執行緒呼叫

#include <condition_variable>
#include <deque>
#include <functional>
#include <string>
#include <thread>
#include <atomic>
#include <mutex>
#include <utility>
#include <vector>

namespace Platform
{
    // 以 ConPTY（CreatePseudoConsole）執行 PowerShell（pwsh.exe，找不到時用 powershell.exe）。
    // 輸出是含 VT/ANSI 控制序列的 UTF-8 文字流，直接交給終端機模擬器（xterm.js）顯示；
    // 輸入是使用者按鍵轉成的 VT 序列（UTF-8）。
    class PseudoTerminal
    {
    public:
        // 以下回呼都在背景執行緒上被呼叫，呼叫端需自行切回 UI 執行緒。
        struct Callbacks
        {
            std::function<void(std::wstring)> output;   // 已解碼的輸出（不會切在 UTF-8 字元中間）
            std::function<void(DWORD)> exited;          // shell 行程結束（參數為結束代碼）；Stop() 造成的結束不會通知
        };

        // 啟動 shell 的額外設定
        struct Options
        {
            std::vector<std::pair<std::wstring, std::wstring>> environment;   // 加入／覆寫的環境變數
            std::wstring startupCommand;   // 啟動後先執行的 PowerShell 指令（-NoExit -Command，不會顯示在畫面上；不可含雙引號）
        };

        PseudoTerminal() = default;
        PseudoTerminal(PseudoTerminal const&) = delete;
        PseudoTerminal& operator=(PseudoTerminal const&) = delete;
        ~PseudoTerminal();

        bool Start(std::wstring const& workingDirectory, short cols, short rows, Callbacks callbacks, std::wstring& error,
            Options const& options = {});
        void Stop();
        bool IsRunning() const { return m_process != nullptr && !m_exited; }

        // 送出輸入（按鍵、貼上的文字）；不會阻塞 UI 執行緒
        void Write(std::wstring const& text);
        void Resize(short cols, short rows);

        std::wstring const& ShellName() const { return m_shellName; }

    private:
        void ReadLoop();
        void WriteLoop();
        void WaitLoop();

        HPCON m_console{ nullptr };
        HANDLE m_process{ nullptr };
        HANDLE m_inputWrite{ nullptr };
        HANDLE m_outputRead{ nullptr };
        std::thread m_reader;
        std::thread m_writer;
        std::thread m_waiter;
        std::atomic<bool> m_stopping{ false };
        std::atomic<bool> m_exited{ false };
        Callbacks m_callbacks;
        std::wstring m_shellName;

        std::mutex m_writeLock;
        std::condition_variable m_writeSignal;
        std::deque<std::string> m_writeQueue;
    };
}
