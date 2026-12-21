#include "pch.h"
#include "Core/AgentConfig.h"

using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace Core
{
    namespace
    {
        // App 會監聽的 hook 事件（見 Core/AgentState）
        constexpr wchar_t const* HookEvents[] = {
            L"SessionStart", L"UserPromptSubmit", L"PreToolUse", L"PostToolUse", L"PermissionRequest",
            L"Notification", L"Stop", L"SubagentStop", L"SessionEnd",
        };

        std::wstring ForwardSlashes(fs::path const& path)
        {
            auto text = path.wstring();
            std::ranges::replace(text, L'\\', L'/');
            return text;
        }

        // exec 形式：不經過 Git Bash／PowerShell，直接啟動 AgentBridge.exe
        JsonArray HookEntry(std::wstring const& bridge)
        {
            JsonArray args;
            args.Append(JsonValue::CreateStringValue(L"hook"));
            JsonObject command;
            command.SetNamedValue(L"type", JsonValue::CreateStringValue(L"command"));
            command.SetNamedValue(L"command", JsonValue::CreateStringValue(bridge));
            command.SetNamedValue(L"args", args);
            command.SetNamedValue(L"timeout", JsonValue::CreateNumberValue(10));
            JsonArray hooks;
            hooks.Append(command);
            JsonObject group;
            group.SetNamedValue(L"hooks", hooks);
            JsonArray groups;
            groups.Append(group);
            return groups;
        }

        std::wstring PowerShellLiteral(std::wstring const& text)
        {
            std::wstring out = L"'";
            for (wchar_t c : text)
            {
                out.push_back(c);
                if (c == L'\'' || c == L'\u2018' || c == L'\u2019') out.push_back(c);
            }
            return out + L"'";
        }
    }

    AgentSettings BuildAgentSettings(fs::path const& bridgePath, std::wstring const& userSettingsJson)
    {
        AgentSettings result;
        auto bridge = ForwardSlashes(bridgePath);

        JsonObject hooks;
        for (auto name : HookEvents) hooks.SetNamedValue(name, HookEntry(bridge));

        // statusLine：沿用使用者原本的設定（padding、refreshInterval…），只把指令換成 AgentBridge
        JsonObject statusLine;
        JsonObject user{ nullptr };
        if (!userSettingsJson.empty() && JsonObject::TryParse(userSettingsJson, user))
        {
            auto original = user.TryLookup(L"statusLine");
            if (original && original.ValueType() == JsonValueType::Object)
            {
                JsonObject::TryParse(original.Stringify(), statusLine);
                auto command = statusLine.TryLookup(L"command");
                if (command && command.ValueType() == JsonValueType::String) result.originalStatusLine = command.GetString();
            }
        }
        statusLine.SetNamedValue(L"type", JsonValue::CreateStringValue(L"command"));
        statusLine.SetNamedValue(L"command", JsonValue::CreateStringValue(L"\"" + bridge + L"\" statusline"));

        JsonObject settings;
        settings.SetNamedValue(L"hooks", hooks);
        settings.SetNamedValue(L"statusLine", statusLine);
        result.json = settings.Stringify();
        return result;
    }

    std::wstring BuildMcpConfig(fs::path const& bridgePath, std::wstring const& serverName, std::wstring const& pipeName)
    {
        JsonArray args;
        args.Append(JsonValue::CreateStringValue(L"mcp"));
        args.Append(JsonValue::CreateStringValue(pipeName));
        JsonObject server;
        server.SetNamedValue(L"type", JsonValue::CreateStringValue(L"stdio"));
        server.SetNamedValue(L"command", JsonValue::CreateStringValue(ForwardSlashes(bridgePath)));
        server.SetNamedValue(L"args", args);
        JsonObject servers;
        servers.SetNamedValue(serverName, server);
        JsonObject config;
        config.SetNamedValue(L"mcpServers", servers);
        return std::wstring(config.Stringify());
    }

    std::wstring BuildAgentInitCommand(fs::path const& settingsFile, fs::path const& mcpConfigFile)
    {
        std::wstring mcp = mcpConfigFile.empty() ? L"" : L" --mcp-config " + PowerShellLiteral(mcpConfigFile.wstring());
        // 找 PATH 上真正的 claude（.exe／.cmd），不會呼叫到這個函式自己
        return
            L"function global:claude { "
            L"$exe = Get-Command claude -CommandType Application -ErrorAction SilentlyContinue | "
            L"Where-Object { $_.Extension -in '.exe', '.cmd', '.bat' } | Select-Object -First 1; "
            L"if (-not $exe) { Write-Error '找不到 claude（Claude Code）'; return }; "
            L"& $exe.Source --settings " + PowerShellLiteral(settingsFile.wstring()) + mcp + L" @args }";
    }
}
