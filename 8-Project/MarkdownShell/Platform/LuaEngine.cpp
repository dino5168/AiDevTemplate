#include "pch.h"
#include "Platform/LuaRuntime.h"
#include "Core/BinaryFile.h"
#include "Core/Text.h"

// Lua 以 C++ 編譯（見 Lua/Lua.vcxproj），所以直接 include、不加 extern "C"；lua_error 以 C++ 例外展開。
// 所有 Lua API 都在 lua_pcall 保護的函式（LoadProtected／RunProtected）裡呼叫，避免未保護的錯誤讓程式 abort。
#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace Platform
{
    LuaRuntime::Call& LuaRuntime::CallOf(lua_State* L)
    {
        return **static_cast<Call**>(lua_getextraspace(L));
    }

    namespace
    {
        using LuaRuntime::Call;
        using LuaRuntime::CallOf;

        constexpr size_t MaxMemory = 256 * 1024 * 1024;
        constexpr int HookInterval = 10000;   // 每執行這麼多個指令檢查一次逾時／取消
        constexpr std::chrono::seconds LoadTimeout{ 10 };
        constexpr size_t MaxLog = 1024 * 1024;

        void* Allocate(void* ud, void* ptr, size_t oldSize, size_t newSize)
        {
            auto& call = *static_cast<Call*>(ud);
            if (!ptr) oldSize = 0;   // ptr 為 NULL 時 oldSize 代表物件種類，不是大小
            if (newSize == 0)
            {
                free(ptr);
                call.memory -= oldSize;
                return nullptr;
            }
            if (newSize > oldSize && call.memory + (newSize - oldSize) > MaxMemory) return nullptr;
            void* block = realloc(ptr, newSize);
            if (block) call.memory = call.memory - oldSize + newSize;
            return block;
        }

        void Hook(lua_State* L, lua_Debug*)
        {
            auto& call = CallOf(L);
            if (call.stop.stop_requested()) luaL_error(L, "已取消");
            if (std::chrono::steady_clock::now() > call.deadline) luaL_error(L, "執行逾時");
        }

        // lua_State 的 RAII 包裝
        class State
        {
        public:
            explicit State(Call& call) : m_state(lua_newstate(Allocate, &call))
            {
                if (!m_state) return;
                *static_cast<Call**>(lua_getextraspace(m_state)) = &call;
                lua_sethook(m_state, Hook, LUA_MASKCOUNT, HookInterval);
            }
            ~State()
            {
                if (m_state) lua_close(m_state);
            }
            State(State const&) = delete;
            State& operator=(State const&) = delete;
            lua_State* get() const { return m_state; }

        private:
            lua_State* m_state;
        };

        // app.<name>(...)：upvalue 1 是 LuaHostFunction 的指標（LuaEnvironment 活得比 lua_State 久）
        int AppFunction(lua_State* L)
        {
            auto const& function = *static_cast<LuaHostFunction const*>(lua_touserdata(L, lua_upvalueindex(1)));
            JsonArray args;
            int count = lua_gettop(L);
            for (int i = 1; i <= count; ++i) args.Append(LuaRuntime::ToJson(L, i));

            std::expected<IJsonValue, std::wstring> result = std::unexpected(std::wstring(L"App 函式發生例外"));
            try
            {
                result = function(args, CallOf(L).stop);   // 不會呼叫 Lua，所以可以接住所有例外
            }
            catch (...)
            {
            }
            if (!result) return luaL_error(L, "%s", Core::ToUtf8(result.error()).c_str());
            LuaRuntime::PushJson(L, *result);
            return 1;
        }

        void OpenLibraries(lua_State* L)
        {
            static constexpr luaL_Reg Libraries[] = {
                { LUA_GNAME, luaopen_base }, { LUA_COLIBNAME, luaopen_coroutine }, { LUA_TABLIBNAME, luaopen_table },
                { LUA_STRLIBNAME, luaopen_string }, { LUA_MATHLIBNAME, luaopen_math }, { LUA_UTF8LIBNAME, luaopen_utf8 },
                { LUA_IOLIBNAME, luaopen_io }, { LUA_OSLIBNAME, luaopen_os },
            };
            for (auto const& library : Libraries)
            {
                luaL_requiref(L, library.name, library.func, 1);
                lua_pop(L, 1);
            }
            LuaRuntime::OpenJson(L);
            LuaRuntime::OpenFiles(L);
            LuaRuntime::OpenSystem(L);

            auto const& app = CallOf(L).environment->app;
            lua_createtable(L, 0, static_cast<int>(app.size()));
            for (auto const& [name, function] : app)
            {
                lua_pushlightuserdata(L, const_cast<LuaHostFunction*>(&function));
                lua_pushcclosure(L, AppFunction, 1);
                lua_setfield(L, -2, name.c_str());
            }
            lua_setglobal(L, "app");
        }

        // 執行腳本，把它 return 的工具定義表格留在堆疊頂端
        void LoadScript(lua_State* L, fs::path const& script)
        {
            auto bytes = Core::ReadBinaryFile(script);
            if (!bytes) luaL_error(L, "無法讀取 %s：%s", Core::ToUtf8(script.filename().wstring()).c_str(), Core::ToUtf8(bytes.error()).c_str());
            std::string_view code(reinterpret_cast<char const*>(bytes->data()), bytes->size());
            if (code.starts_with("\xEF\xBB\xBF")) code.remove_prefix(3);
            auto chunkName = "@" + Core::ToUtf8(script.filename().wstring());
            if (luaL_loadbufferx(L, code.data(), code.size(), chunkName.c_str(), "t") != LUA_OK) lua_error(L);
            lua_call(L, 0, 1);
            if (!lua_istable(L, -1)) luaL_error(L, "腳本必須 return 一個表格（工具定義）");
        }

        struct LoadContext
        {
            fs::path script;
            LuaTool tool;
        };

        int LoadProtected(lua_State* L)
        {
            auto& context = *static_cast<LoadContext*>(lua_touserdata(L, 1));
            OpenLibraries(L);
            LoadScript(L, context.script);
            int table = lua_gettop(L);

            context.tool.script = context.script;
            LuaRuntime::ReadToolDefinition(L, table, context.tool);
            return 0;
        }

        struct RunContext
        {
            fs::path script;
            JsonObject arguments{ nullptr };
            std::wstring text;
            bool isError{ false };
        };

        int RunProtected(lua_State* L)
        {
            auto& context = *static_cast<RunContext*>(lua_touserdata(L, 1));
            OpenLibraries(L);
            LoadScript(L, context.script);
            lua_getfield(L, -1, "run");
            luaL_checktype(L, -1, LUA_TFUNCTION);
            LuaRuntime::PushJson(L, context.arguments);
            if (lua_isnil(L, -1))
            {
                lua_pop(L, 1);
                lua_newtable(L);
            }
            lua_call(L, 1, 2);

            int first = lua_gettop(L) - 1;
            if (lua_isnil(L, first) && lua_type(L, first + 1) == LUA_TSTRING)   // return nil, "錯誤訊息"
            {
                context.isError = true;
                context.text = Core::FromUtf8(lua_tostring(L, first + 1));
            }
            else if (lua_istable(L, first))
            {
                context.text = std::wstring(LuaRuntime::ToJson(L, first).Stringify());
            }
            else if (!lua_isnil(L, first))
            {
                size_t len = 0;
                char const* text = luaL_tolstring(L, first, &len);
                context.text = Core::FromUtf8({ text, len });
            }
            return 0;
        }

        int Traceback(lua_State* L)
        {
            char const* message = lua_tostring(L, 1);
            luaL_traceback(L, L, message ? message : "(錯誤物件不是字串)", 1);
            return 1;
        }

        // 在保護模式下執行 body；失敗回傳錯誤訊息（含 traceback）
        std::optional<std::wstring> Protected(lua_State* L, lua_CFunction body, void* context)
        {
            lua_pushcfunction(L, Traceback);
            lua_pushcfunction(L, body);
            lua_pushlightuserdata(L, context);
            if (lua_pcall(L, 1, 0, 1) == LUA_OK) return std::nullopt;
            char const* message = lua_tostring(L, -1);
            return message ? Core::FromUtf8(message) : L"Lua 執行失敗";
        }
    }

    std::expected<LuaTool, std::wstring> LoadLuaTool(fs::path const& script, LuaEnvironment const& environment, std::stop_token stop)
    {
        Call call{ .environment = &environment, .stop = stop, .deadline = std::chrono::steady_clock::now() + LoadTimeout };
        State state(call);
        if (!state.get()) return std::unexpected(L"無法建立 Lua 執行環境");
        LoadContext context{ .script = script };
        if (auto error = Protected(state.get(), LoadProtected, &context)) return std::unexpected(*error);
        return context.tool;
    }

    LuaToolResult RunLuaTool(LuaTool const& tool, JsonObject const& arguments, LuaEnvironment const& environment, std::stop_token stop)
    {
        Call call{ .environment = &environment, .stop = stop, .deadline = std::chrono::steady_clock::now() + tool.timeout };
        LuaToolResult result;
        {
            State state(call);
            if (!state.get()) return { L"無法建立 Lua 執行環境", true };
            RunContext context{ .script = tool.script, .arguments = arguments };
            if (auto error = Protected(state.get(), RunProtected, &context))
            {
                result = { *error, true };
            }
            else
            {
                result = { context.text, context.isError };
            }
        }
        if (call.log.size() > MaxLog) call.log.resize(MaxLog);
        if (!call.log.empty())
        {
            auto log = Core::FromUtf8(call.log);
            result.text = result.text.empty() ? log : result.text + L"\n\n--- print ---\n" + log;
        }
        if (result.text.empty()) result.text = L"（完成，沒有回傳值）";
        return result;
    }
}
