#pragma once
// 職責：終端機：xterm.js（WebView2 + Terminal/index.html）與 ConPTY 之間轉送輸入輸出、shell 啟動／重啟。
// 依賴：Platform/PseudoTerminal、Platform/Settings、Platform/Shell、Core/FileUrl、Core/PathUtil、Ui/WebViewHost、Ui/XamlHelpers
// 執行緒：UI 執行緒（shell 輸出在背景執行緒累積，再批次送回 UI 執行緒）

#include "Platform/PseudoTerminal.h"
#include "Platform/Settings.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace Features
{
    class Terminal : public std::enable_shared_from_this<Terminal>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::WebView2 view{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法載入時顯示錯誤
            winrt::Microsoft::UI::Xaml::Controls::TextBlock title{ nullptr };     // shell 名稱
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase clearButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase restartButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Border dropZone{ nullptr };      // 拖曳檔案時疊在終端機上的放置區
            winrt::Microsoft::UI::Xaml::Controls::TextBlock dropText{ nullptr };
        };

        struct Hooks
        {
            std::function<std::filesystem::path()> startFolder;   // shell 的起始資料夾；空＝使用者資料夾
            std::function<void(int mode)> setViewMode;            // 終端機頁按 Ctrl+1/2/3
            std::function<Platform::PseudoTerminal::Options()> shellOptions;   // 啟動 shell 時加的環境變數與啟動指令
            std::function<void()> shellStopped;                   // shell 結束或被重新啟動
        };

        static std::shared_ptr<Terminal> Create(Views views, Hooks hooks, Platform::Settings const& settings);

        winrt::fire_and_forget Initialize();   // 頁面載入並量好行列數後才啟動 shell
        void Stop();
        bool IsRunning() const { return m_shell.IsRunning(); }
        void SetLocation(std::filesystem::path const& folder);   // 當成使用者輸入送出 Set-Location
        bool RunCommand(std::wstring const& command);            // 當成使用者輸入送出一行指令；shell 沒在執行回傳 false
        void Focus();
        void SetAppearance(Platform::Settings const& settings);   // 字型、字級、主題、自訂顏色（立即套用）
        // 開始／結束拖曳檔案：顯示放置區；放開時把「@路徑 」貼到輸入列（不按 Enter，給 claude 的 @檔案 用）
        void BeginFileDrag(std::filesystem::path const& path);
        void EndFileDrag();

    private:
        Terminal(Views views, Hooks hooks, Platform::Settings const& settings);
        void Attach();
        void OnMessage(winrt::hstring const& json);
        void Post(winrt::hstring const& json);
        void PostText(std::wstring const& type, std::wstring const& text);
        void SendConfig();
        winrt::fire_and_forget Paste();
        void StartShell();
        void RestartShell();
        void OnShellExited(DWORD code);
        void QueueOutput(std::wstring text);   // 背景執行緒
        void FlushOutput();
        void DropFile();

        Views m_views;
        Hooks m_hooks;
        Platform::Settings m_settings;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        Platform::PseudoTerminal m_shell;
        bool m_ready{ false };         // 終端機頁已載入並回報行列數
        bool m_shellExited{ false };   // shell 已結束，等使用者按 Enter 重新啟動
        short m_cols{ 120 };
        short m_rows{ 30 };
        std::mutex m_pendingLock;
        std::wstring m_pendingOutput;
        bool m_flushScheduled{ false };
        std::filesystem::path m_dragPath;   // 拖曳中的檔案（空＝沒有拖曳）
    };
}
