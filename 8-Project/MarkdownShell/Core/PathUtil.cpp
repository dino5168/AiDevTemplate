#include "pch.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"

#include <set>

namespace fs = std::filesystem;

namespace Core
{
    bool SamePath(fs::path const& a, fs::path const& b)
    {
        return Lower(a.lexically_normal().wstring()) == Lower(b.lexically_normal().wstring());
    }

    bool IsUnder(fs::path const& file, fs::path const& base)
    {
        if (base.empty()) return false;
        auto rel = file.lexically_normal().lexically_relative(base.lexically_normal());
        return !rel.empty() && *rel.begin() != L"..";
    }

    fs::path MovedPath(fs::path const& file, fs::path const& from, fs::path const& to)
    {
        if (file.empty()) return file;
        if (SamePath(file, from)) return to;
        if (IsUnder(file, from)) return to / file.lexically_relative(from);
        return file;
    }

    std::wstring DisplayName(fs::path const& p)
    {
        auto name = p.filename().wstring();
        return name.empty() ? p.wstring() : name;
    }

    bool IsMarkdown(fs::path const& p)
    {
        auto ext = Lower(p.extension().wstring());
        return ext == L".md" || ext == L".markdown";
    }

    bool IsEditableText(fs::path const& p)
    {
        static const std::set<std::wstring> exts = {
            L".md", L".markdown", L".txt", L".json", L".yaml", L".yml", L".xml", L".ini", L".csv", L".log",
            L".ps1", L".psm1", L".bat", L".cmd", L".py", L".js", L".mjs", L".ts", L".html", L".htm", L".css",
            L".c", L".cpp", L".h", L".hpp", L".cs", L".rs", L".toml", L".gitignore", L".canvas" };
        auto ext = Lower(p.extension().wstring());
        if (ext.empty()) ext = Lower(p.filename().wstring());
        return exts.contains(ext);
    }

    bool IsImage(fs::path const& p)
    {
        // WIC 內建可解碼的格式（BitmapImage 使用）；SVG 是文字，不在此列
        static const std::set<std::wstring> exts = {
            L".png", L".jpg", L".jpeg", L".jfif", L".gif", L".bmp", L".webp", L".ico", L".tif", L".tiff" };
        return exts.contains(Lower(p.extension().wstring()));
    }

    bool IsPdf(fs::path const& p)
    {
        return Lower(p.extension().wstring()) == L".pdf";
    }

    bool IsWebPage(fs::path const& p)
    {
        auto ext = Lower(p.extension().wstring());
        return ext == L".html" || ext == L".htm";
    }

    bool IsCanvas(fs::path const& p)
    {
        return Lower(p.extension().wstring()) == L".canvas";
    }

    bool IsViewOnly(fs::path const& p)
    {
        return IsImage(p) || IsPdf(p);
    }

    bool IsOpenable(fs::path const& p)
    {
        return IsEditableText(p) || IsViewOnly(p);
    }

    bool IsHiddenName(std::wstring const& name)
    {
        static const std::set<std::wstring> names = { L"node_modules", L"bin", L"obj" };
        return name.empty() || name[0] == L'.' || names.contains(Lower(name));
    }

    bool IsHiddenEntry(fs::path const& p)
    {
        if (IsHiddenName(p.filename().wstring())) return true;
        DWORD attrs = GetFileAttributesW(p.c_str());
        return attrs != INVALID_FILE_ATTRIBUTES && (attrs & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM));
    }

    bool IsHiddenRelative(std::wstring const& relative)
    {
        for (auto const& part : fs::path(relative))
        {
            if (IsHiddenName(part.wstring())) return true;
        }
        return false;
    }

    std::wstring ValidateName(std::wstring const& name)
    {
        if (name.empty()) return L"名稱不可空白";
        if (name == L"." || name == L"..") return L"名稱無效";
        for (wchar_t c : name)
        {
            if (c < 32 || std::wstring_view(L"<>:\"/\\|?*").find(c) != std::wstring_view::npos)
                return L"名稱不可包含 \\ / : * ? \" < > |";
        }
        if (name.back() == L'.' || name.back() == L' ') return L"名稱結尾不可為句點或空白";
        static const std::set<std::wstring> reserved = {
            L"con", L"prn", L"aux", L"nul",
            L"com1", L"com2", L"com3", L"com4", L"com5", L"com6", L"com7", L"com8", L"com9",
            L"lpt1", L"lpt2", L"lpt3", L"lpt4", L"lpt5", L"lpt6", L"lpt7", L"lpt8", L"lpt9" };
        if (reserved.contains(Lower(Trim(name.substr(0, name.find(L'.')))))) return L"這是 Windows 保留的名稱";
        return {};
    }

    fs::path UniqueName(fs::path const& folder, std::wstring const& stem, std::wstring const& ext)
    {
        std::error_code ec;
        for (int i = 1;; ++i)
        {
            auto name = stem + (i == 1 ? L"" : L" " + std::to_wstring(i)) + ext;
            if (!fs::exists(folder / name, ec)) return folder / name;
        }
    }

    std::optional<fs::file_time_type> WriteTime(fs::path const& p)
    {
        std::error_code ec;
        auto t = fs::last_write_time(p, ec);
        if (ec) return std::nullopt;
        return t;
    }
}
