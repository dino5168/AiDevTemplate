#pragma once
// 職責：MCP（Lua 工具）：啟動 MCP 伺服器、產生 --mcp-config 檔、提供 Lua 的 app.* 函式（轉到 UI 執行緒執行）、
//       監看使用者工具資料夾並通知 claude 重新取得工具清單。沒有畫面。
// 依賴：Core/AgentConfig、Core/PathUtil、Core/TextFile、Platform/McpServer、Platform/LuaEngine、Platform/FolderWatcher、Platform/Shell
// 執行緒：UI 執行緒（MCP 請求在背景執行緒處理；app.* 會送到 UI 執行緒並等待結果，最多 10 秒）

#include "Platform/FolderWatcher.h"
#include "Platform/LuaEngine.h"
#include "Platform/McpServer.h"

#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace Features
{
    class Mcp : public std::enable_shared_from_this<Mcp>
    {
    public:
        struct Hooks   // 都在 UI 執行緒呼叫
        {
            std::function<std::filesystem::path()> activeFile;                // 空＝沒有文件
            std::function<std::optional<std::wstring>()> activeText;          // 沒有可編輯的文字文件回傳 nullopt；換行是 \n
            std::function<bool(std::wstring const&)> replaceText;             // 取代目前文件的文字
            std::function<bool()> save;
            std::function<void(std::filesystem::path const&, bool newTab)> openFile;
            std::function<std::vector<std::filesystem::path>()> openFiles;    // 分頁中的檔案（依順序）
            std::function<void(std::wstring const&)> status;
        };

        static std::shared_ptr<Mcp> Create(Hooks hooks);

        void SetRoot(std::filesystem::path const& folder);   // 開啟的資料夾（Lua 的檔案存取範圍）
        void SetEnabled(bool enabled);
        std::filesystem::path ConfigFile();                  // 第一次呼叫時啟動伺服器；失敗回傳空路徑
        std::filesystem::path UserToolsFolder() const;       // %LOCALAPPDATA%\MarkdownShell\mcp-tools
        void OpenToolsFolder();
        void Stop();

    private:
        using Result = std::expected<winrt::Windows::Data::Json::IJsonValue, std::wstring>;
        using UiFunction = std::function<Result(Mcp& self, winrt::Windows::Data::Json::JsonArray const& args)>;

        explicit Mcp(Hooks hooks);
        void Attach();
        bool Start();
        Platform::LuaHostFunction OnUiThread(UiFunction function);   // 包成在背景執行緒呼叫、在 UI 執行緒執行的函式
        std::map<std::string, Platform::LuaHostFunction> AppFunctions();
        Platform::LuaEnvironment Environment();   // 背景執行緒
        std::filesystem::path Root();             // 任何執行緒

        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_notifyTimer{ nullptr };   // 工具資料夾變更的去抖動
        Platform::McpServer m_server;
        Platform::FolderWatcher m_watcher;
        std::map<std::string, Platform::LuaHostFunction> m_appFunctions;
        std::mutex m_rootLock;
        std::filesystem::path m_root;
        std::filesystem::path m_configFile;
        bool m_enabled{ true };
        bool m_startTried{ false };
    };
}
