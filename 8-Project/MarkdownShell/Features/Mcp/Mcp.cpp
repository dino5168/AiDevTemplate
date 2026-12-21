#include "pch.h"
#include "Features/Mcp/Mcp.h"
#include "Core/AgentConfig.h"
#include "Core/TextFile.h"
#include "Platform/Shell.h"

#include <future>

// MCP 伺服器的生命週期與設定檔；app.* 函式的內容在 McpAppFunctions.cpp。

namespace fs = std::filesystem;

namespace Features
{
    namespace
    {
        constexpr wchar_t ServerName[] = L"markdown-shell";
        constexpr wchar_t Instructions[] =
            L"Markdown Shell 是使用者正在用的 Markdown 編輯器（Windows 桌面程式），你在它內建的終端機中執行。"
            L"這些工具由 Lua 腳本提供，可以讀取／修改編輯器中目前開啟的文件、把檔案開到分頁、搜尋筆記、在狀態列顯示訊息。"
            L"set_text 類的工具只改編輯器內容（標成未儲存），要寫入磁碟需再呼叫儲存。檔案存取限制在 App 開啟的資料夾內。";
        constexpr auto UiTimeout = std::chrono::seconds(10);

        // 刪掉已結束的 App 留下的 mcp-<pid>.json
        void RemoveStaleConfigs(fs::path const& folder)
        {
            std::error_code ec;
            for (auto it = fs::directory_iterator(folder, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            {
                auto name = it->path().filename().wstring();
                if (!name.starts_with(L"mcp-") || !name.ends_with(L".json")) continue;
                DWORD pid = static_cast<DWORD>(wcstoul(name.c_str() + 4, nullptr, 10));
                if (pid == GetCurrentProcessId()) continue;
                wil::unique_handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid));
                DWORD code = 0;
                bool running = process && GetExitCodeProcess(process.get(), &code) && code == STILL_ACTIVE;
                if (!running)
                {
                    std::error_code removeError;
                    fs::remove(it->path(), removeError);
                }
            }
        }
    }

    std::shared_ptr<Mcp> Mcp::Create(Hooks hooks)
    {
        auto mcp = std::shared_ptr<Mcp>(new Mcp(std::move(hooks)));
        mcp->Attach();
        return mcp;
    }

    Mcp::Mcp(Hooks hooks)
        : m_hooks(std::move(hooks))
    {
    }

    void Mcp::Attach()
    {
        m_dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_appFunctions = AppFunctions();
        m_notifyTimer = m_dispatcher.CreateTimer();
        m_notifyTimer.Interval(std::chrono::milliseconds(300));
        m_notifyTimer.IsRepeating(false);
        m_notifyTimer.Tick([weak = weak_from_this()](auto&&, auto&&)
        {
            if (auto self = weak.lock()) self->m_server.NotifyToolsChanged();
        });
    }

    void Mcp::SetRoot(fs::path const& folder)
    {
        std::lock_guard lock(m_rootLock);
        m_root = folder;
    }

    fs::path Mcp::Root()
    {
        std::lock_guard lock(m_rootLock);
        return m_root;
    }

    void Mcp::SetEnabled(bool enabled)
    {
        m_enabled = enabled;
        m_server.SetEnabled(enabled);
    }

    fs::path Mcp::UserToolsFolder() const
    {
        auto local = Platform::LocalAppDataFolder();
        return local.empty() ? fs::path() : local / L"MarkdownShell" / L"mcp-tools";
    }

    void Mcp::OpenToolsFolder()
    {
        auto folder = UserToolsFolder();
        std::error_code ec;
        fs::create_directories(folder, ec);
        if (ec || folder.empty())
        {
            m_hooks.status(L"無法建立 Lua 工具資料夾");
            return;
        }
        Platform::ShowInExplorer(folder, false);
    }

    fs::path Mcp::ConfigFile()
    {
        if (!m_startTried)
        {
            m_startTried = true;
            if (!Start()) m_configFile.clear();
        }
        return m_configFile;
    }

    bool Mcp::Start()
    {
        auto bridge = Platform::ExecutableFolder() / L"AgentBridge.exe";
        auto local = Platform::LocalAppDataFolder();
        std::error_code ec;
        if (local.empty() || !fs::exists(bridge, ec)) return false;
        auto folder = local / L"MarkdownShell";
        fs::create_directories(folder, ec);
        RemoveStaleConfigs(folder);

        auto pid = std::to_wstring(GetCurrentProcessId());
        auto pipeName = L"MarkdownShell-" + pid + L"-mcp";
        auto configFile = folder / (L"mcp-" + pid + L".json");
        std::wstring error;
        if (!Core::TextFile::Save(configFile, Core::BuildMcpConfig(bridge, ServerName, pipeName), { .utf8Bom = false, .crlf = false }, error))
        {
            m_hooks.status(L"無法寫入 MCP 設定檔：" + error);
            return false;
        }

        auto userTools = UserToolsFolder();
        fs::create_directories(userTools, ec);
        m_server.SetEnabled(m_enabled);
        bool started = m_server.Start(pipeName, {
            .serverName = ServerName,
            .instructions = Instructions,
            .toolFolders = { Platform::ExecutableFolder() / L"Mcp" / L"tools", userTools },
            .environment = [weak = weak_from_this()]
            {
                auto self = weak.lock();
                return self ? self->Environment() : Platform::LuaEnvironment{};
            },
            .log = [weak = weak_from_this(), dispatcher = m_dispatcher](std::wstring const& text)
            {
                dispatcher.TryEnqueue([weak, text]
                {
                    if (auto self = weak.lock()) self->m_hooks.status(text);
                });
            } });
        if (!started)
        {
            m_hooks.status(L"無法啟動 MCP 伺服器");
            return false;
        }
        // 使用者改了工具腳本：通知 claude 重新取得工具清單（存檔常觸發多次變更，等 300ms 沒有新變更才送）
        m_watcher.Start(userTools, [weak = weak_from_this(), dispatcher = m_dispatcher](std::vector<std::wstring> const&)
        {
            dispatcher.TryEnqueue([weak]
            {
                if (auto self = weak.lock()) self->m_notifyTimer.Start();
            });
        });
        m_configFile = configFile;
        return true;
    }

    void Mcp::Stop()
    {
        m_notifyTimer.Stop();
        m_watcher.Stop();
        m_server.Stop();
        if (!m_configFile.empty())
        {
            std::error_code ec;
            fs::remove(m_configFile, ec);
        }
    }

    Platform::LuaEnvironment Mcp::Environment()
    {
        return { .root = Root(), .app = m_appFunctions };
    }

    // 背景執行緒呼叫 → 送到 UI 執行緒執行 function → 等結果（可取消、最多 UiTimeout）
    Platform::LuaHostFunction Mcp::OnUiThread(UiFunction function)
    {
        return [weak = weak_from_this(), dispatcher = m_dispatcher, function = std::move(function)](
            winrt::Windows::Data::Json::JsonArray const& args, std::stop_token stop) -> Result
        {
            auto promise = std::make_shared<std::promise<Result>>();
            auto future = promise->get_future();
            bool queued = dispatcher.TryEnqueue([weak, function, args, promise]
            {
                auto self = weak.lock();
                if (!self)
                {
                    promise->set_value(std::unexpected(std::wstring(L"App 正在關閉")));
                    return;
                }
                Result result = std::unexpected(std::wstring(L"App 函式發生錯誤"));
                try
                {
                    result = function(*self, args);
                }
                catch (winrt::hresult_error const& e)
                {
                    result = std::unexpected(std::wstring(e.message()));
                }
                promise->set_value(std::move(result));
            });
            if (!queued) return std::unexpected(std::wstring(L"App 正在關閉"));

            auto deadline = std::chrono::steady_clock::now() + UiTimeout;
            while (future.wait_for(std::chrono::milliseconds(50)) != std::future_status::ready)
            {
                if (stop.stop_requested()) return std::unexpected(std::wstring(L"已取消"));
                if (std::chrono::steady_clock::now() > deadline) return std::unexpected(std::wstring(L"App 沒有回應（可能有對話框開著）"));
            }
            return future.get();
        };
    }
}
