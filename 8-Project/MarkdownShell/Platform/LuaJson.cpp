#include "pch.h"
#include "Platform/LuaRuntime.h"
#include "Core/Text.h"

#include "lua.h"
#include "lauxlib.h"

// JSON（Windows.Data.Json）↔ Lua 值。物件 → 表格；陣列 → 序列（1 起算）；陣列中的 null → json.null；物件中的 null 欄位省略。
// Lua → JSON：1..n 連續整數鍵（n > 0）的表格是陣列，其他表格（含空表格）是物件；
// 但由 JSON 陣列轉來的表格與 json.array() 標記過的表格（metatable 有 __jsonarray）一律是陣列（空的也是 []）。

using namespace winrt::Windows::Data::Json;

namespace Platform::LuaRuntime
{
    namespace
    {
        constexpr int MaxDepth = 100;
        constexpr char NullTag = 0;   // json.null 的 light userdata 位址

        void* NullSentinel()
        {
            return const_cast<char*>(&NullTag);
        }

        constexpr char ArrayMeta[] = "MarkdownShell.json.array";

        // 把堆疊頂端的表格標成 JSON 陣列
        void MarkArray(lua_State* L)
        {
            if (luaL_newmetatable(L, ArrayMeta))
            {
                lua_pushboolean(L, 1);
                lua_setfield(L, -2, "__jsonarray");
            }
            lua_setmetatable(L, -2);
        }

        bool IsMarkedArray(lua_State* L, int index)
        {
            if (!lua_getmetatable(L, index)) return false;
            bool marked = lua_getfield(L, -1, "__jsonarray") == LUA_TBOOLEAN && lua_toboolean(L, -1);
            lua_pop(L, 2);
            return marked;
        }

        void PushString(lua_State* L, std::wstring_view text)
        {
            auto bytes = Core::ToUtf8(text);
            lua_pushlstring(L, bytes.data(), bytes.size());
        }

        void Push(lua_State* L, IJsonValue const& value, int depth)
        {
            if (depth > MaxDepth) luaL_error(L, "JSON 太深");
            luaL_checkstack(L, 4, "JSON 太深");
            if (!value)
            {
                lua_pushnil(L);
                return;
            }
            switch (value.ValueType())
            {
            case JsonValueType::Boolean:
                lua_pushboolean(L, value.GetBoolean());
                break;
            case JsonValueType::Number:
            {
                double number = value.GetNumber();
                if (std::isfinite(number) && std::floor(number) == number && std::abs(number) < 9.0e15)
                    lua_pushinteger(L, static_cast<lua_Integer>(number));
                else
                    lua_pushnumber(L, number);
                break;
            }
            case JsonValueType::String:
                PushString(L, value.GetString());
                break;
            case JsonValueType::Array:
            {
                auto array = value.GetArray();
                lua_createtable(L, static_cast<int>(array.Size()), 0);
                MarkArray(L);
                lua_Integer index = 1;
                for (auto const& item : array)
                {
                    if (item.ValueType() == JsonValueType::Null) lua_pushlightuserdata(L, NullSentinel());
                    else Push(L, item, depth + 1);
                    lua_rawseti(L, -2, index++);
                }
                break;
            }
            case JsonValueType::Object:
            {
                auto object = value.GetObject();
                lua_createtable(L, 0, static_cast<int>(object.Size()));
                for (auto const& pair : object)
                {
                    if (pair.Value().ValueType() == JsonValueType::Null) continue;
                    PushString(L, pair.Key());
                    Push(L, pair.Value(), depth + 1);
                    lua_rawset(L, -3);
                }
                break;
            }
            default:
                lua_pushnil(L);
                break;
            }
        }

        IJsonValue Convert(lua_State* L, int index, int depth)
        {
            index = lua_absindex(L, index);
            if (depth > MaxDepth) luaL_error(L, "表格太深（或有循環參照），無法轉成 JSON");
            luaL_checkstack(L, 4, "表格太深");
            switch (lua_type(L, index))
            {
            case LUA_TNONE:
            case LUA_TNIL:
                return JsonValue::CreateNullValue();
            case LUA_TBOOLEAN:
                return JsonValue::CreateBooleanValue(lua_toboolean(L, index) != 0);
            case LUA_TNUMBER:
            {
                double number = lua_tonumber(L, index);
                return std::isfinite(number) ? JsonValue::CreateNumberValue(number) : JsonValue::CreateNullValue();
            }
            case LUA_TSTRING:
            {
                size_t len = 0;
                char const* text = lua_tolstring(L, index, &len);
                return JsonValue::CreateStringValue(Core::FromUtf8({ text, len }));
            }
            case LUA_TLIGHTUSERDATA:
                if (lua_touserdata(L, index) == NullSentinel()) return JsonValue::CreateNullValue();
                break;
            case LUA_TTABLE:
            {
                lua_Unsigned length = lua_rawlen(L, index);
                lua_Unsigned keys = 0;
                lua_pushnil(L);
                while (lua_next(L, index))
                {
                    ++keys;
                    lua_pop(L, 1);
                }
                if ((length > 0 && keys == length) || (keys == 0 && IsMarkedArray(L, index)))
                {
                    JsonArray array;
                    for (lua_Unsigned i = 1; i <= length; ++i)
                    {
                        lua_rawgeti(L, index, static_cast<lua_Integer>(i));
                        array.Append(Convert(L, -1, depth + 1));
                        lua_pop(L, 1);
                    }
                    return array;
                }
                JsonObject object;
                lua_pushnil(L);
                while (lua_next(L, index))
                {
                    lua_pushvalue(L, -2);   // 複製鍵再轉字串，不影響 lua_next
                    size_t len = 0;
                    char const* key = lua_type(L, -1) == LUA_TSTRING || lua_type(L, -1) == LUA_TNUMBER ? lua_tolstring(L, -1, &len) : nullptr;
                    if (!key) luaL_error(L, "表格的鍵必須是字串或數字才能轉成 JSON");
                    auto name = Core::FromUtf8({ key, len });
                    lua_pop(L, 1);
                    object.SetNamedValue(name, Convert(L, -1, depth + 1));
                    lua_pop(L, 1);
                }
                return object;
            }
            default:
                break;
            }
            luaL_error(L, "無法轉成 JSON 的型別：%s", luaL_typename(L, index));
            return nullptr;
        }

        int Encode(lua_State* L)
        {
            luaL_checkany(L, 1);
            auto text = Core::ToUtf8(Convert(L, 1, 0).Stringify());
            lua_pushlstring(L, text.data(), text.size());
            return 1;
        }

        // json.array([t])：把 t（預設新表格）標成 JSON 陣列並回傳，讓空表格編成 []
        int Array(lua_State* L)
        {
            if (lua_isnoneornil(L, 1))
            {
                lua_settop(L, 0);
                lua_newtable(L);
            }
            luaL_checktype(L, 1, LUA_TTABLE);
            lua_settop(L, 1);
            MarkArray(L);
            return 1;
        }

        int Decode(lua_State* L)
        {
            size_t len = 0;
            char const* text = luaL_checklstring(L, 1, &len);
            JsonValue value{ nullptr };
            if (!JsonValue::TryParse(Core::FromUtf8({ text, len }), value))
            {
                lua_pushnil(L);
                lua_pushstring(L, "JSON 格式錯誤");
                return 2;
            }
            if (value.ValueType() == JsonValueType::Null) lua_pushlightuserdata(L, NullSentinel());
            else Push(L, value, 0);
            return 1;
        }
    }

    void PushJson(lua_State* L, IJsonValue const& value)
    {
        Push(L, value, 0);
    }

    IJsonValue ToJson(lua_State* L, int index)
    {
        return Convert(L, index, 0);
    }

    void OpenJson(lua_State* L)
    {
        static constexpr luaL_Reg Functions[] = { { "encode", Encode }, { "decode", Decode }, { "array", Array }, { nullptr, nullptr } };
        luaL_newlib(L, Functions);
        lua_pushlightuserdata(L, NullSentinel());
        lua_setfield(L, -2, "null");
        lua_setglobal(L, "json");
    }
}
