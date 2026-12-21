#include "pch.h"
#include "Features/Agent/Agent.h"
#include "Core/AgentConfig.h"
#include "Core/TextFile.h"
#include "Platform/Shell.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
namespace fs = std::filesystem;

namespace Features
{
    std::shared_ptr<Agent> Agent::Create(Views views, Hooks hooks)
    {
        auto agent = std::shared_ptr<Agent>(new Agent(std::move(views), std::move(hooks)));
        agent->Attach();
        return agent;
    }

    Agent::Agent(Views views, Hooks hooks)
        : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void Agent::Attach()
    {
        m_dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_usageBrush = m_views.usage.Foreground();
        m_pipeName = L"MarkdownShell-" + std::to_wstring(GetCurrentProcessId());

        m_views.launchButton.Click(Ui::Weak(this, [](Agent& self, auto&&, auto&&)
        {
            if (!self.m_hooks.runInShell(L"claude"))
            {
                self.m_hooks.status(L"PowerShell 未執行，無法啟動 Claude Code");
                return;
            }
            self.m_hooks.focusShell();
        }));

        m_timer = m_dispatcher.CreateTimer();
        m_timer.Interval(std::chrono::seconds(1));
        m_timer.Tick(Ui::Weak(this, [](Agent& self, auto&&, auto&&) { self.Render(); }));

        m_notifierRegistered = m_notifier.Register([weak = weak_from_this(), dispatcher = m_dispatcher]
        {
            dispatcher.TryEnqueue([weak]
            {
                auto self = weak.lock();
                if (!self) return;
                self->m_hooks.activateWindow();
                self->m_hooks.focusShell();
            });
        });
        Render();
    }

    // 產生 agent-settings.json 與 statusline-original.txt（%LOCALAPPDATA%\MarkdownShell）
    bool Agent::PrepareFiles()
    {
        auto bridge = Platform::ExecutableFolder() / L"AgentBridge.exe";
        std::error_code ec;
        if (!fs::exists(bridge, ec))
        {
            m_hooks.status(L"找不到 AgentBridge.exe，無法監控 Claude Code");
            return false;
        }
        auto local = Platform::LocalAppDataFolder();
        if (local.empty()) return false;
        auto folder = local / L"MarkdownShell";
        fs::create_directories(folder, ec);

        std::wstring userSettings;
        auto profile = Platform::ProfileFolder();
        if (!profile.empty())
        {
            auto loaded = Core::TextFile::Load(profile / L".claude" / L"settings.json");
            if (loaded.ok) userSettings = loaded.text;
        }
        auto settings = Core::BuildAgentSettings(bridge, userSettings);

        Core::TextFile::Format format{ .utf8Bom = false, .crlf = false };
        std::wstring error;
        auto settingsFile = folder / L"agent-settings.json";
        if (!Core::TextFile::Save(settingsFile, settings.json, format, error) ||
            !Core::TextFile::Save(folder / L"statusline-original.txt", settings.originalStatusLine, format, error))
        {
            m_hooks.status(L"無法寫入 Claude Code 監控設定：" + error);
            return false;
        }
        m_settingsFile = settingsFile.wstring();
        return true;
    }

    Platform::PseudoTerminal::Options Agent::ShellOptions()
    {
        Platform::PseudoTerminal::Options options;
        if (!PrepareFiles()) return options;
        if (!m_channelStarted)
        {
            m_channelStarted = m_channel.Start(m_pipeName, [weak = weak_from_this(), dispatcher = m_dispatcher](std::wstring kind, std::wstring json)
            {
                dispatcher.TryEnqueue([weak, kind = std::move(kind), json = std::move(json)]
                {
                    if (auto self = weak.lock()) self->OnMessage(kind, json);
                });
            });
        }
        if (!m_channelStarted) return options;
        options.environment.emplace_back(L"MDSHELL_PIPE", m_pipeName);
        options.startupCommand = Core::BuildAgentInitCommand(m_settingsFile, m_hooks.mcpConfig());
        return options;
    }

    void Agent::ShellStopped()
    {
        m_state.Reset();
        m_usage.reset();
        Render();
    }

    void Agent::Stop()
    {
        m_timer.Stop();
        m_channel.Stop();
        m_notifier.Unregister();
    }

    void Agent::OnMessage(std::wstring const& kind, std::wstring const& json)
    {
        if (kind == L"statusline")
        {
            if (auto usage = Core::ParseAgentUsage(json))
            {
                // 每個額度時段可能單獨缺少：缺少時保留上一次的值
                if (!usage->fiveHour && m_usage) usage->fiveHour = m_usage->fiveHour;
                if (!usage->sevenDay && m_usage) usage->sevenDay = m_usage->sevenDay;
                m_usage = std::move(usage);
                Render();
            }
            return;
        }

        auto event = Core::ParseAgentEvent(json);
        if (!event) return;
        auto change = m_state.Apply(*event, Core::AgentState::Clock::now());
        if (m_state.Status() == Core::AgentStatus::Off) m_usage.reset();
        if (change.changed) Render();
        if (change.notify) Notify();
    }

    void Agent::SetOptions(Options options)
    {
        m_options = options;
        RenderUsage();
    }

    // 只在 App 不在前景時提醒
    void Agent::Notify()
    {
        if (m_hooks.isWindowActive()) return;
        if (m_options.flash) Platform::Notifier::FlashTaskbar(m_hooks.window());
        if (!m_options.notify) return;

        bool needsYou = m_state.Status() == Core::AgentStatus::NeedsYou;
        std::wstring title = needsYou ? L"Claude 需要你" : L"Claude 已完成";
        std::wstring body = m_state.Detail();
        if (body.empty()) body = needsYou ? L"等待你的確認" : L"這一輪工作已完成";
        auto folder = fs::path(m_state.Cwd()).filename().wstring();
        if (!folder.empty()) title += L" — " + folder;
        m_notifier.Show(title, body);
    }
}
