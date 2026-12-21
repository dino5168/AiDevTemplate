#pragma once
// 職責：Claude Code 監控：接收 hook／statusLine 訊息、更新狀態列（狀態、額度）、需要人時閃工作列並發 Windows 通知。
// 依賴：Core/AgentEvent、Core/AgentState、Core/AgentConfig、Core/TextFile、Platform/AgentChannel、Platform/Notifier、
//       Platform/PseudoTerminal、Platform/Shell、Ui/XamlHelpers
// 執行緒：UI 執行緒（pipe 訊息在背景執行緒收到，再送回 UI 執行緒）

#include "Core/AgentEvent.h"
#include "Core/AgentState.h"
#include "Platform/AgentChannel.h"
#include "Platform/Notifier.h"
#include "Platform/PseudoTerminal.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace Features
{
    class Agent : public std::enable_shared_from_this<Agent>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::FrameworkElement panel{ nullptr };            // 狀態列左側的整塊區域
            winrt::Microsoft::UI::Xaml::Shapes::Ellipse dot{ nullptr };               // 狀態燈號
            winrt::Microsoft::UI::Xaml::Controls::TextBlock text{ nullptr };          // 狀態文字
            winrt::Microsoft::UI::Xaml::Controls::TextBlock usage{ nullptr };         // 額度／用量
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase launchButton{ nullptr };   // 啟動 Claude Code
        };

        struct Hooks
        {
            std::function<bool(std::wstring const&)> runInShell;   // 當成使用者輸入送出一行指令；shell 沒在執行回傳 false
            std::function<void()> focusShell;
            std::function<bool()> isWindowActive;                  // App 視窗是否在前景
            std::function<void()> activateWindow;                  // 把 App 視窗帶到前景
            std::function<HWND()> window;
            std::function<void(std::wstring const&)> status;
            std::function<std::filesystem::path()> mcpConfig;      // claude 的 --mcp-config 檔；空＝不加
        };

        struct Options
        {
            bool notify{ true };      // App 不在前景時發 Windows 通知
            bool flash{ true };       // App 不在前景時閃工作列
            bool showUsage{ true };   // 狀態列顯示額度
        };

        static std::shared_ptr<Agent> Create(Views views, Hooks hooks);

        void SetOptions(Options options);

        // 給終端機啟動 shell 用：產生設定檔、啟動 pipe，回傳要加的環境變數與 claude 函式（含 --settings 與 --mcp-config）
        Platform::PseudoTerminal::Options ShellOptions();
        void ShellStopped();   // shell 結束或重新啟動：狀態歸零
        void Stop();

    private:
        Agent(Views views, Hooks hooks);
        void Attach();
        bool PrepareFiles();
        void OnMessage(std::wstring const& kind, std::wstring const& json);
        void Notify();
        void Render();
        void RenderUsage();
        void UpdateTimer();

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_timer{ nullptr };
        winrt::Microsoft::UI::Xaml::Media::Brush m_usageBrush{ nullptr };   // 額度文字的預設顏色
        Platform::AgentChannel m_channel;
        Platform::Notifier m_notifier;
        Options m_options;
        Core::AgentState m_state;
        std::optional<Core::AgentUsage> m_usage;
        std::wstring m_pipeName;
        std::wstring m_settingsFile;
        bool m_channelStarted{ false };
        bool m_notifierRegistered{ false };
    };
}
