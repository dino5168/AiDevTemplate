#include "pch.h"
#include "Platform/McpServer.h"
#include "Core/McpProtocol.h"

using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace Platform
{
    namespace
    {
        std::vector<fs::path> LuaFiles(fs::path const& folder)
        {
            std::vector<fs::path> files;
            std::error_code ec;
            for (auto it = fs::directory_iterator(folder, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
            {
                auto const& path = it->path();
                std::error_code fileError;
                if (it->is_regular_file(fileError) && _wcsicmp(path.extension().c_str(), L".lua") == 0) files.push_back(path);
            }
            std::ranges::sort(files);
            return files;
        }

        std::wstring StringParam(JsonObject const& params, wchar_t const* name)
        {
            auto value = params.TryLookup(name);
            return value && value.ValueType() == JsonValueType::String ? std::wstring(value.GetString()) : L"";
        }
    }

    McpServer::~McpServer()
    {
        Stop();
    }

    bool McpServer::Start(std::wstring const& pipeName, Options options)
    {
        m_options = std::move(options);
        m_started = m_channel.Start(pipeName, {
            .message = [this](int connection, std::wstring const& line) { OnMessage(connection, line); },
            .closed = [](int) {} });
        return m_started;
    }

    void McpServer::Stop()
    {
        if (!m_started) return;
        m_stop.request_stop();
        m_channel.Stop();
        m_started = false;
    }

    void McpServer::SetEnabled(bool enabled)
    {
        if (m_enabled.exchange(enabled) != enabled) NotifyToolsChanged();
    }

    void McpServer::NotifyToolsChanged()
    {
        if (m_started) m_channel.Broadcast(Core::McpNotification(L"notifications/tools/list_changed"));
    }

    std::vector<LuaTool> McpServer::ScanTools(LuaEnvironment const& environment)
    {
        std::vector<LuaTool> tools;
        for (auto const& folder : m_options.toolFolders)
        {
            for (auto const& file : LuaFiles(folder))
            {
                auto tool = LoadLuaTool(file, environment, m_stop.get_token());
                if (!tool)
                {
                    m_options.log(L"Lua 工具載入失敗（" + file.filename().wstring() + L"）：" + tool.error());
                    continue;
                }
                if (!Core::IsValidMcpToolName(tool->name))
                {
                    m_options.log(L"Lua 工具名稱只能用英數字、_、-（" + file.filename().wstring() + L"）");
                    continue;
                }
                std::erase_if(tools, [&](LuaTool const& existing) { return existing.name == tool->name; });
                tools.push_back(std::move(*tool));
            }
        }
        return tools;
    }

    void McpServer::OnMessage(int connection, std::wstring const& line)
    {
        auto request = Core::ParseMcpRequest(line);
        if (!request || !request->id) return;   // 通知（notifications/initialized、cancelled…）與回應不需處理
        auto const& id = request->id;
        auto const& method = request->method;
        auto const& params = request->params;

        if (method == L"initialize")
        {
            auto result = Core::McpInitializeResult(StringParam(params, L"protocolVersion"), m_options.serverName, m_options.instructions);
            m_channel.Send(connection, Core::McpResponse(id, result));
        }
        else if (method == L"ping")
        {
            m_channel.Send(connection, Core::McpResponse(id, JsonObject{}));
        }
        else if (method == L"tools/list")
        {
            std::vector<Core::McpToolInfo> infos;
            if (m_enabled)
            {
                for (auto const& tool : ScanTools(m_options.environment())) infos.push_back({ tool.name, tool.description, tool.inputSchema });
            }
            m_channel.Send(connection, Core::McpResponse(id, Core::McpToolsListResult(infos)));
        }
        else if (method == L"tools/call")
        {
            auto name = StringParam(params, L"name");
            auto arguments = params.TryLookup(L"arguments");
            auto args = arguments && arguments.ValueType() == JsonValueType::Object ? arguments.GetObject() : JsonObject{};
            if (!m_enabled)
            {
                m_channel.Send(connection, Core::McpResponse(id, Core::McpToolCallResult(L"Markdown Shell 的 MCP 工具已在設定中關閉", true)));
                return;
            }

            auto environment = m_options.environment();
            auto tools = ScanTools(environment);
            auto tool = std::ranges::find(tools, name, &LuaTool::name);
            if (tool == tools.end())
            {
                m_channel.Send(connection, Core::McpErrorResponse(id, Core::McpInvalidParams, L"找不到工具：" + name));
                return;
            }
            m_options.log(L"MCP：執行 Lua 工具 " + name);
            auto result = RunLuaTool(*tool, args, environment, m_stop.get_token());
            if (result.isError) m_options.log(L"MCP：" + name + L" 失敗");   // 成功時不寫，以免蓋掉工具自己顯示的狀態訊息
            m_channel.Send(connection, Core::McpResponse(id, Core::McpToolCallResult(result.text, result.isError)));
        }
        else
        {
            m_channel.Send(connection, Core::McpErrorResponse(id, Core::McpMethodNotFound, L"不支援的方法：" + method));
        }
    }
}
