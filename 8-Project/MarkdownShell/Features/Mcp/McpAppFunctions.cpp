#include "pch.h"
#include "Features/Mcp/Mcp.h"
#include "Core/PathUtil.h"

// Lua 的 app.* 函式（都在 UI 執行緒執行）。新增函式：在這裡加一項，並更新 Mcp/README.md。

using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace Features
{
    namespace
    {
        IJsonValue PathValue(fs::path const& path)
        {
            return path.empty() ? IJsonValue{ nullptr } : JsonValue::CreateStringValue(path.wstring());
        }

        std::optional<std::wstring> StringArg(JsonArray const& args, uint32_t index)
        {
            if (index >= args.Size() || args.GetAt(index).ValueType() != JsonValueType::String) return std::nullopt;
            return std::wstring(args.GetAt(index).GetString());
        }

        std::optional<bool> BoolArg(JsonArray const& args, uint32_t index)
        {
            if (index >= args.Size() || args.GetAt(index).ValueType() != JsonValueType::Boolean) return std::nullopt;
            return args.GetAt(index).GetBoolean();
        }
    }

    std::map<std::string, Platform::LuaHostFunction> Mcp::AppFunctions()
    {
        std::map<std::string, Platform::LuaHostFunction> functions;

        // app.folder() → 開啟的資料夾｜nil
        functions["folder"] = OnUiThread([](Mcp& self, JsonArray const&) -> Result { return PathValue(self.Root()); });

        // app.active_file() → 目前分頁的檔案｜nil
        functions["active_file"] = OnUiThread([](Mcp& self, JsonArray const&) -> Result { return PathValue(self.m_hooks.activeFile()); });

        // app.get_text() → 目前文件的文字（換行 \n）｜nil（沒有文字文件，例如圖片或新分頁）
        functions["get_text"] = OnUiThread([](Mcp& self, JsonArray const&) -> Result
        {
            auto text = self.m_hooks.activeText();
            return text ? IJsonValue(JsonValue::CreateStringValue(*text)) : IJsonValue{ nullptr };
        });

        // app.set_text(text)：取代目前文件的全部文字（標成未儲存，不寫入磁碟）
        functions["set_text"] = OnUiThread([](Mcp& self, JsonArray const& args) -> Result
        {
            auto text = StringArg(args, 0);
            if (!text) return std::unexpected(std::wstring(L"app.set_text 需要一個字串"));
            if (!self.m_hooks.replaceText(*text)) return std::unexpected(std::wstring(L"目前沒有可編輯的文字文件"));
            return JsonValue::CreateBooleanValue(true);
        });

        // app.save() → true｜false（沒有文件或存檔失敗）
        functions["save"] = OnUiThread([](Mcp& self, JsonArray const&) -> Result
        {
            return JsonValue::CreateBooleanValue(self.m_hooks.save());
        });

        // app.open_file(path [, new_tab = true]) → 絕對路徑；相對路徑以開啟的資料夾為準，只能開資料夾內的文字檔或圖片
        functions["open_file"] = OnUiThread([](Mcp& self, JsonArray const& args) -> Result
        {
            auto text = StringArg(args, 0);
            if (!text) return std::unexpected(std::wstring(L"app.open_file 需要檔案路徑"));
            auto root = self.Root();
            if (root.empty()) return std::unexpected(std::wstring(L"尚未開啟資料夾"));
            fs::path path(*text);
            if (path.is_relative()) path = root / path;
            std::error_code ec;
            auto full = fs::weakly_canonical(path, ec);
            if (ec) full = path.lexically_normal();
            auto base = fs::weakly_canonical(root, ec);
            if (ec) base = root;
            if (!Core::IsUnder(full, base)) return std::unexpected(L"路徑不在開啟的資料夾內：" + *text);
            if (!fs::is_regular_file(full, ec)) return std::unexpected(L"找不到檔案：" + full.wstring());
            if (!Core::IsOpenable(full)) return std::unexpected(L"不支援在分頁開啟這種檔案：" + full.filename().wstring());
            self.m_hooks.openFile(full, BoolArg(args, 1).value_or(true));
            return JsonValue::CreateStringValue(full.wstring());
        });

        // app.tabs() → 分頁中的檔案路徑陣列
        functions["tabs"] = OnUiThread([](Mcp& self, JsonArray const&) -> Result
        {
            JsonArray files;
            for (auto const& file : self.m_hooks.openFiles()) files.Append(JsonValue::CreateStringValue(file.wstring()));
            return files;
        });

        // app.status(text)：在狀態列顯示訊息
        functions["status"] = OnUiThread([](Mcp& self, JsonArray const& args) -> Result
        {
            auto text = StringArg(args, 0);
            if (!text) return std::unexpected(std::wstring(L"app.status 需要一個字串"));
            self.m_hooks.status(*text);
            return IJsonValue{ nullptr };
        });

        return functions;
    }
}
