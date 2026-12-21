#include "pch.h"
#include "Platform/LuaRuntime.h"
#include "Platform/ProcessRunner.h"
#include "Core/Text.h"

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

// print／io.write 收集到工具結果；os.execute／sys.exec 執行外部指令；sys.sleep；
// 移除會影響整個 App 或繞過沙箱的標準函式（os.exit、os.setlocale、dofile、loadfile、io.popen…）。

namespace fs = std::filesystem;

namespace Platform::LuaRuntime
{
    namespace
    {
        constexpr size_t MaxLog = 1024 * 1024;
        constexpr double DefaultTimeout = 60;

        void AppendLog(lua_State* L, std::string_view text)
        {
            auto& log = CallOf(L).log;
            if (log.size() < MaxLog) log.append(text.substr(0, MaxLog - log.size()));
        }

        int Print(lua_State* L)
        {
            int count = lua_gettop(L);
            for (int i = 1; i <= count; ++i)
            {
                size_t len = 0;
                char const* text = luaL_tolstring(L, i, &len);
                if (i > 1) AppendLog(L, "\t");
                AppendLog(L, { text, len });
                lua_pop(L, 1);
            }
            AppendLog(L, "\n");
            return 0;
        }

        int Write(lua_State* L)
        {
            int count = lua_gettop(L);
            for (int i = 1; i <= count; ++i)
            {
                size_t len = 0;
                char const* text = luaL_checklstring(L, i, &len);
                AppendLog(L, { text, len });
            }
            return 0;
        }

        // 逾時不超過整個工具呼叫剩下的時間
        std::chrono::milliseconds Timeout(lua_State* L, double seconds)
        {
            auto requested = std::chrono::milliseconds(static_cast<long long>(std::clamp(seconds, 0.1, 3600.0) * 1000));
            auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(CallOf(L).deadline - std::chrono::steady_clock::now());
            return std::max(std::chrono::milliseconds(0), std::min(requested, remaining));
        }

        fs::path DefaultDirectory(lua_State* L)
        {
            auto const& root = CallOf(L).environment->root;
            return root.empty() ? fs::path() : root;
        }

        ProcessResult Run(lua_State* L, std::wstring const& command, CommandShell shell, fs::path const& directory, std::chrono::milliseconds timeout)
        {
            auto result = RunProcess(command, shell, directory, timeout, CallOf(L).stop);
            if (!result) luaL_error(L, "%s", Core::ToUtf8(result.error()).c_str());
            if (result->canceled) luaL_error(L, "已取消");
            return std::move(*result);
        }

        // os.execute([command])：cmd.exe 執行，工作資料夾＝開啟的資料夾；輸出收集到結果；回傳 true|nil, "exit", 結束代碼
        int Execute(lua_State* L)
        {
            if (lua_isnoneornil(L, 1))
            {
                lua_pushboolean(L, 1);
                return 1;
            }
            auto command = Core::FromUtf8(luaL_checkstring(L, 1));
            auto result = Run(L, command, CommandShell::Cmd, DefaultDirectory(L), Timeout(L, DefaultTimeout));
            AppendLog(L, result.output);
            if (result.exitCode == 0) lua_pushboolean(L, 1);
            else lua_pushnil(L);
            lua_pushstring(L, "exit");
            lua_pushinteger(L, static_cast<lua_Integer>(result.exitCode));
            return 3;
        }

        // sys.exec(command [, { shell = "pwsh"|"cmd"|"none", timeout = 秒, cwd = 路徑 }]) → { code, output, timed_out }
        int Exec(lua_State* L)
        {
            auto command = Core::FromUtf8(luaL_checkstring(L, 1));
            auto shell = CommandShell::PowerShell;
            double seconds = DefaultTimeout;
            auto directory = DefaultDirectory(L);
            if (lua_istable(L, 2))
            {
                if (lua_getfield(L, 2, "shell") == LUA_TSTRING)
                {
                    std::string_view name = lua_tostring(L, -1);
                    if (name == "cmd") shell = CommandShell::Cmd;
                    else if (name == "none") shell = CommandShell::None;
                    else if (name != "pwsh" && name != "powershell") luaL_error(L, "shell 只能是 pwsh、cmd 或 none");
                }
                if (lua_getfield(L, 2, "timeout") == LUA_TNUMBER) seconds = lua_tonumber(L, -1);
                if (lua_getfield(L, 2, "cwd") == LUA_TSTRING) directory = CheckPath(L, -1);
                lua_pop(L, 3);
            }

            auto result = Run(L, command, shell, directory, Timeout(L, seconds));
            lua_createtable(L, 0, 3);
            lua_pushinteger(L, static_cast<lua_Integer>(result.exitCode));
            lua_setfield(L, -2, "code");
            lua_pushlstring(L, result.output.data(), result.output.size());
            lua_setfield(L, -2, "output");
            lua_pushboolean(L, result.timedOut);
            lua_setfield(L, -2, "timed_out");
            return 1;
        }

        // sys.sleep(毫秒)：可被取消
        int SleepFor(lua_State* L)
        {
            auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::max<lua_Integer>(0, luaL_checkinteger(L, 1)));
            auto& call = CallOf(L);
            while (std::chrono::steady_clock::now() < until)
            {
                if (call.stop.stop_requested()) return luaL_error(L, "已取消");
                if (std::chrono::steady_clock::now() > call.deadline) return luaL_error(L, "執行逾時");
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
            return 0;
        }

        void Remove(lua_State* L, char const* table, std::initializer_list<char const*> names)
        {
            if (table) lua_getglobal(L, table);
            else lua_pushglobaltable(L);
            for (auto name : names)
            {
                lua_pushnil(L);
                lua_setfield(L, -2, name);
            }
            lua_pop(L, 1);
        }
    }

    void OpenSystem(lua_State* L)
    {
        Remove(L, nullptr, { "dofile", "loadfile" });
        Remove(L, LUA_OSLIBNAME, { "exit", "setlocale", "tmpname" });
        Remove(L, LUA_IOLIBNAME, { "popen", "input", "output", "read", "tmpfile", "stdin", "stdout", "stderr" });

        lua_register(L, "print", Print);
        lua_getglobal(L, LUA_IOLIBNAME);
        lua_pushcfunction(L, Write);
        lua_setfield(L, -2, "write");
        lua_pop(L, 1);
        lua_getglobal(L, LUA_OSLIBNAME);
        lua_pushcfunction(L, Execute);
        lua_setfield(L, -2, "execute");
        lua_pop(L, 1);

        static constexpr luaL_Reg Functions[] = { { "exec", Exec }, { "sleep", SleepFor }, { nullptr, nullptr } };
        luaL_newlib(L, Functions);
        lua_setglobal(L, "sys");
    }
}
