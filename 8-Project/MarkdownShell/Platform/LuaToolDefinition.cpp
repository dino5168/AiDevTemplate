#include "pch.h"
#include "Platform/LuaRuntime.h"
#include "Core/Text.h"

#include "lua.h"
#include "lauxlib.h"

// 工具定義表格 → LuaTool（name、description、timeout、params／inputSchema；run 必須是函式）。

using namespace winrt::Windows::Data::Json;

namespace Platform::LuaRuntime
{
    namespace
    {
        // params ＝ { 名稱 = { type=, description=, required=true, enum=…, … } 或 名稱 = "string" }
        JsonObject BuildSchema(JsonObject const& params)
        {
            JsonObject properties;
            JsonArray required;
            for (auto const& pair : params)
            {
                JsonObject property;
                auto value = pair.Value();
                if (value.ValueType() == JsonValueType::String)
                {
                    property.SetNamedValue(L"type", JsonValue::CreateStringValue(value.GetString()));
                }
                else if (value.ValueType() == JsonValueType::Object)
                {
                    for (auto const& field : value.GetObject())
                    {
                        if (field.Key() != L"required") property.SetNamedValue(field.Key(), JsonValue::Parse(field.Value().Stringify()));
                        else if (field.Value().ValueType() == JsonValueType::Boolean && field.Value().GetBoolean())
                            required.Append(JsonValue::CreateStringValue(pair.Key()));
                    }
                }
                properties.SetNamedValue(pair.Key(), property);
            }
            JsonObject schema;
            schema.SetNamedValue(L"type", JsonValue::CreateStringValue(L"object"));
            schema.SetNamedValue(L"properties", properties);
            if (required.Size() > 0) schema.SetNamedValue(L"required", required);
            return schema;
        }

        std::optional<std::wstring> StringField(lua_State* L, int table, char const* name)
        {
            lua_getfield(L, table, name);
            std::optional<std::wstring> value;
            if (lua_type(L, -1) == LUA_TSTRING) value = Core::FromUtf8(lua_tostring(L, -1));
            lua_pop(L, 1);
            return value;
        }
    }

    void ReadToolDefinition(lua_State* L, int table, LuaTool& tool)
    {
        tool.name = StringField(L, table, "name").value_or(tool.script.stem().wstring());
        tool.description = StringField(L, table, "description").value_or(L"");

        lua_getfield(L, table, "timeout");
        if (lua_isnumber(L, -1)) tool.timeout = std::chrono::seconds(std::clamp<lua_Integer>(static_cast<lua_Integer>(lua_tonumber(L, -1)), 1, 3600));
        lua_pop(L, 1);

        if (lua_getfield(L, table, "run") != LUA_TFUNCTION) luaL_error(L, "工具定義缺少 run 函式");
        lua_pop(L, 1);

        if (lua_getfield(L, table, "inputSchema") == LUA_TTABLE)
        {
            auto schema = ToJson(L, -1);
            if (schema.ValueType() != JsonValueType::Object) luaL_error(L, "inputSchema 必須是物件");
            tool.inputSchema = schema.GetObject();
        }
        else if (lua_getfield(L, table, "params") == LUA_TTABLE)
        {
            auto params = ToJson(L, -1);
            tool.inputSchema = BuildSchema(params.ValueType() == JsonValueType::Object ? params.GetObject() : JsonObject{});
        }
        else
        {
            tool.inputSchema = BuildSchema(JsonObject{});
        }
    }
}
