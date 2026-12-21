#include "pch.h"
#include "Platform/LuaRuntime.h"
#include "Core/BinaryFile.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"

#include "lua.h"
#include "lauxlib.h"
#include "lualib.h"

#include <cstdio>
#include <cstring>
#include <share.h>
#include <fstream>

// 檔案存取：一律限制在開啟的資料夾（LuaEnvironment::root）內，路徑是 UTF-8（相對路徑以 root 為準）。
// 標準 io 函式庫用 fopen（ANSI 字碼頁，中文路徑會壞掉），所以 io.open 換成 _wfsopen 版本，再交給 io 的 file 物件。

namespace fs = std::filesystem;

namespace Platform::LuaRuntime
{
    namespace
    {
        constexpr size_t MaxListEntries = 20000;

        std::string Utf8(fs::path const& path)
        {
            return Core::ToUtf8(path.wstring());
        }

        std::string Relative(fs::path const& path, fs::path const& base)
        {
            auto text = Utf8(path.lexically_relative(base));
            std::ranges::replace(text, '\\', '/');
            return text;
        }

        fs::path Root(lua_State* L)
        {
            std::error_code ec;
            auto const& root = CallOf(L).environment->root;
            auto canonical = fs::weakly_canonical(root, ec);
            return ec ? root : canonical;
        }

        // ---------- fs.* ----------

        int FsRead(lua_State* L)
        {
            auto path = CheckPath(L, 1);
            auto bytes = Core::ReadBinaryFile(path);
            if (!bytes) return luaL_error(L, "無法讀取 %s：%s", Utf8(path).c_str(), Core::ToUtf8(bytes.error()).c_str());
            lua_pushlstring(L, reinterpret_cast<char const*>(bytes->data()), bytes->size());
            return 1;
        }

        int WriteText(lua_State* L, std::ios::openmode mode)
        {
            auto path = CheckPath(L, 1);
            size_t len = 0;
            char const* data = luaL_checklstring(L, 2, &len);
            std::error_code ec;
            if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
            std::ofstream file(path, std::ios::binary | mode);
            if (file) file.write(data, static_cast<std::streamsize>(len));
            if (!file) return luaL_error(L, "無法寫入 %s", Utf8(path).c_str());
            lua_pushboolean(L, 1);
            return 1;
        }

        int FsWrite(lua_State* L) { return WriteText(L, std::ios::trunc); }
        int FsAppend(lua_State* L) { return WriteText(L, std::ios::app); }

        int FsExists(lua_State* L)
        {
            std::error_code ec;
            lua_pushboolean(L, fs::exists(CheckPath(L, 1), ec));
            return 1;
        }

        int FsIsDir(lua_State* L)
        {
            std::error_code ec;
            lua_pushboolean(L, fs::is_directory(CheckPath(L, 1), ec));
            return 1;
        }

        void PushEntry(lua_State* L, fs::directory_entry const& entry, fs::path const& root, lua_Integer index)
        {
            std::error_code ec;
            bool directory = entry.is_directory(ec);
            lua_createtable(L, 0, 4);
            lua_pushstring(L, Utf8(entry.path().filename()).c_str());
            lua_setfield(L, -2, "name");
            lua_pushstring(L, Relative(entry.path(), root).c_str());
            lua_setfield(L, -2, "path");
            lua_pushboolean(L, directory);
            lua_setfield(L, -2, "dir");
            lua_pushinteger(L, directory ? 0 : static_cast<lua_Integer>(entry.file_size(ec)));
            lua_setfield(L, -2, "size");
            lua_rawseti(L, -2, index);
        }

        // fs.list([path [, recursive]])：遞迴時略過隱藏項目（. 開頭、node_modules、bin、obj）
        int FsList(lua_State* L)
        {
            lua_settop(L, 2);
            if (lua_isnil(L, 1))
            {
                lua_pushstring(L, ".");
                lua_replace(L, 1);
            }
            auto folder = CheckPath(L, 1);
            bool recursive = lua_toboolean(L, 2);
            auto root = Root(L);
            std::error_code ec;
            if (!fs::is_directory(folder, ec)) return luaL_error(L, "不是資料夾：%s", Utf8(folder).c_str());

            lua_newtable(L);
            lua_Integer index = 1;
            auto options = fs::directory_options::skip_permission_denied;
            if (!recursive)
            {
                for (auto it = fs::directory_iterator(folder, options, ec); !ec && it != fs::directory_iterator(); it.increment(ec))
                {
                    if (index > static_cast<lua_Integer>(MaxListEntries)) break;
                    PushEntry(L, *it, root, index++);
                }
                return 1;
            }
            for (auto it = fs::recursive_directory_iterator(folder, options, ec); !ec && it != fs::recursive_directory_iterator(); it.increment(ec))
            {
                if (Core::IsHiddenName(it->path().filename().wstring()))
                {
                    if (it->is_directory(ec)) it.disable_recursion_pending();
                    continue;
                }
                if (index > static_cast<lua_Integer>(MaxListEntries)) break;
                PushEntry(L, *it, root, index++);
            }
            return 1;
        }

        int FsMkdir(lua_State* L)
        {
            auto path = CheckPath(L, 1);
            std::error_code ec;
            fs::create_directories(path, ec);
            if (ec) return luaL_error(L, "無法建立資料夾 %s", Utf8(path).c_str());
            lua_pushboolean(L, 1);
            return 1;
        }

        int FsRemove(lua_State* L)
        {
            auto path = CheckPath(L, 1);
            if (Core::SamePath(path, Root(L))) return luaL_error(L, "不能刪除開啟的資料夾本身");
            std::error_code ec;
            if (!fs::remove(path, ec) || ec) return luaL_error(L, "無法刪除 %s（不存在，或是非空的資料夾）", Utf8(path).c_str());
            lua_pushboolean(L, 1);
            return 1;
        }

        int FsRename(lua_State* L)
        {
            auto from = CheckPath(L, 1);
            auto to = CheckPath(L, 2);
            std::error_code ec;
            fs::rename(from, to, ec);
            if (ec) return luaL_error(L, "無法將 %s 改名為 %s", Utf8(from).c_str(), Utf8(to).c_str());
            lua_pushboolean(L, 1);
            return 1;
        }

        int FsRoot(lua_State* L)
        {
            auto const& root = CallOf(L).environment->root;
            if (root.empty()) lua_pushnil(L);
            else lua_pushstring(L, Utf8(Root(L)).c_str());
            return 1;
        }

        int FsAbs(lua_State* L)
        {
            lua_pushstring(L, Utf8(CheckPath(L, 1)).c_str());
            return 1;
        }

        // ---------- io.open、os.remove、os.rename ----------

        int CloseStream(lua_State* L)
        {
            auto stream = static_cast<luaL_Stream*>(luaL_checkudata(L, 1, LUA_FILEHANDLE));
            return luaL_fileresult(L, fclose(stream->f) == 0, nullptr);
        }

        bool ValidMode(char const* mode)
        {
            if (*mode == '\0' || !std::strchr("rwa", *mode++)) return false;
            if (*mode == '+') ++mode;
            return std::strspn(mode, "b") == std::strlen(mode);
        }

        int IoOpen(lua_State* L)
        {
            auto path = CheckPath(L, 1);
            char const* mode = luaL_optstring(L, 2, "r");
            luaL_argcheck(L, ValidMode(mode), 2, "invalid mode");
            auto stream = static_cast<luaL_Stream*>(lua_newuserdatauv(L, sizeof(luaL_Stream), 0));
            stream->closef = nullptr;   // 還沒開成功前，__gc 不會關檔
            luaL_setmetatable(L, LUA_FILEHANDLE);
            stream->f = _wfsopen(path.c_str(), Core::FromUtf8(mode).c_str(), _SH_DENYNO);
            if (!stream->f) return luaL_fileresult(L, 0, Utf8(path).c_str());
            stream->closef = CloseStream;
            return 1;
        }

        int OsRemove(lua_State* L)
        {
            auto path = CheckPath(L, 1);
            std::error_code ec;
            bool removed = !Core::SamePath(path, Root(L)) && fs::remove(path, ec) && !ec;
            return luaL_fileresult(L, removed, Utf8(path).c_str());
        }

        int OsRename(lua_State* L)
        {
            auto from = CheckPath(L, 1);
            auto to = CheckPath(L, 2);
            std::error_code ec;
            fs::rename(from, to, ec);
            return luaL_fileresult(L, !ec, Utf8(from).c_str());
        }

        void SetField(lua_State* L, char const* table, char const* name, lua_CFunction function)
        {
            lua_getglobal(L, table);
            if (function) lua_pushcfunction(L, function);
            else lua_pushnil(L);
            lua_setfield(L, -2, name);
            lua_pop(L, 1);
        }
    }

    fs::path CheckPath(lua_State* L, int index)
    {
        size_t len = 0;
        char const* text = luaL_checklstring(L, index, &len);
        auto const& root = CallOf(L).environment->root;
        if (root.empty()) luaL_error(L, "尚未開啟資料夾，無法存取檔案");

        fs::path path(Core::FromUtf8({ text, len }));
        if (path.is_relative()) path = root / path;
        std::error_code ec;
        auto full = fs::weakly_canonical(path, ec);
        if (ec) full = path.lexically_normal();
        auto base = Root(L);
        if (!Core::SamePath(full, base) && !Core::IsUnder(full, base)) luaL_error(L, "路徑不在開啟的資料夾內：%s", text);
        return full;
    }

    void OpenFiles(lua_State* L)
    {
        static constexpr luaL_Reg Functions[] = {
            { "read", FsRead }, { "write", FsWrite }, { "append", FsAppend }, { "exists", FsExists }, { "isdir", FsIsDir },
            { "list", FsList }, { "mkdir", FsMkdir }, { "remove", FsRemove }, { "rename", FsRename }, { "root", FsRoot },
            { "abs", FsAbs }, { nullptr, nullptr } };
        luaL_newlib(L, Functions);
        lua_setglobal(L, "fs");

        SetField(L, LUA_IOLIBNAME, "open", IoOpen);
        SetField(L, LUA_OSLIBNAME, "remove", OsRemove);
        SetField(L, LUA_OSLIBNAME, "rename", OsRename);
        // io.lines(檔名)：用沙箱版的 io.open（讀完不會自動關檔，交給 GC）
        luaL_dostring(L, "local open = io.open; io.lines = function(path, ...) "
            "if path == nil then error('io.lines 必須指定檔名', 2) end; "
            "local f = assert(open(path, 'r')); return f:lines(...) end");
    }
}
