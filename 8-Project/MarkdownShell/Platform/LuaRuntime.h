#pragma once
// 職責：Platform/Lua*.cpp 內部共用的宣告（呼叫狀態、JSON 轉換、各函式庫的註冊）。只給 Lua*.cpp include，上層請用 LuaEngine.h。
// 依賴：Platform/LuaEngine

#include "Platform/LuaEngine.h"

#include <filesystem>
#include <stop_token>
#include <string>

struct lua_State;

namespace Platform::LuaRuntime
{
    // 一次載入或呼叫的狀態，存在 lua_State 的 extra space
    struct Call
    {
        LuaEnvironment const* environment{ nullptr };
        std::stop_token stop;
        std::chrono::steady_clock::time_point deadline;
        std::string log;      // print() 的輸出
        size_t memory{ 0 };   // 目前配置的位元組
    };

    Call& CallOf(lua_State* L);

    // LuaToolDefinition.cpp：堆疊上 table 位置的工具定義表格 → tool（tool.script 要先設好）；格式錯誤時丟出 Lua error
    void ReadToolDefinition(lua_State* L, int table, LuaTool& tool);

    // LuaJson.cpp
    void PushJson(lua_State* L, winrt::Windows::Data::Json::IJsonValue const& value);   // nullptr／null → nil
    winrt::Windows::Data::Json::IJsonValue ToJson(lua_State* L, int index);             // 無法轉換時丟出 Lua error
    void OpenJson(lua_State* L);                                                         // json.encode／decode／null

    // LuaFiles.cpp：fs.*、io.open／io.lines、os.remove／os.rename（只限 root 內）
    void OpenFiles(lua_State* L);
    std::filesystem::path CheckPath(lua_State* L, int index);   // 解析成絕對路徑並檢查在 root 內；否則丟出 Lua error

    // LuaSystem.cpp：print、os.execute、sys.exec，並移除不安全的標準函式
    void OpenSystem(lua_State* L);
}
