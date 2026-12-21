#pragma once
// 職責：執行 Lua 5.4 寫的 MCP 工具腳本。每次載入／呼叫都建立全新的 lua_State（腳本改了立即生效、呼叫之間互不影響）。
//       腳本可用：Lua 標準函式（string、table、math、utf8、coroutine）、app.*（App 提供的函式）、
//       fs.* 與 io.open／os.remove／os.rename（只限 root 資料夾內）、os.execute／sys.exec（外部指令）、json.*、print（收集到結果）。
//       Lua API 詳見 MarkdownShell/Mcp/README.md。
// 依賴：Core/Text、Core/PathUtil、Platform/ProcessRunner（實作在 LuaEngine.cpp、LuaToolDefinition.cpp、LuaJson.cpp、LuaFiles.cpp、LuaSystem.cpp）
// 執行緒：任何執行緒（會阻塞到腳本結束）；app.* 的函式在呼叫端的執行緒上執行

#include <chrono>
#include <expected>
#include <filesystem>
#include <functional>
#include <map>
#include <stop_token>
#include <string>

namespace Platform
{
    // app.<name>(...) 的實作：引數轉成 JSON 陣列，回傳值轉回 Lua（nullptr＝nil）；回傳錯誤時在 Lua 端丟出 error
    using LuaHostFunction = std::function<std::expected<winrt::Windows::Data::Json::IJsonValue, std::wstring>(
        winrt::Windows::Data::Json::JsonArray const& args, std::stop_token stop)>;

    struct LuaEnvironment
    {
        std::filesystem::path root;                   // 檔案存取限制在這個資料夾內；空＝不能存取檔案
        std::map<std::string, LuaHostFunction> app;   // app.<name>
    };

    struct LuaTool
    {
        std::filesystem::path script;
        std::wstring name;          // 預設是檔名（不含 .lua）
        std::wstring description;
        winrt::Windows::Data::Json::JsonObject inputSchema{ nullptr };
        std::chrono::seconds timeout{ 120 };
    };

    struct LuaToolResult
    {
        std::wstring text;
        bool isError{ false };
    };

    // 執行腳本、讀出工具定義（return { name, description, params／inputSchema, timeout, run }）；失敗回傳錯誤訊息
    std::expected<LuaTool, std::wstring> LoadLuaTool(std::filesystem::path const& script, LuaEnvironment const& environment, std::stop_token stop);

    // 重新載入腳本並呼叫 run(arguments)；逾時、取消、Lua 錯誤都會變成 isError 的結果
    LuaToolResult RunLuaTool(LuaTool const& tool, winrt::Windows::Data::Json::JsonObject const& arguments,
        LuaEnvironment const& environment, std::stop_token stop);
}
