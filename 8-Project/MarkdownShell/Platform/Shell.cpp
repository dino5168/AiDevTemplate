#include "pch.h"
#include "Platform/Shell.h"

#include <ShlObj.h>

namespace fs = std::filesystem;
using namespace winrt;
using namespace winrt::Windows::ApplicationModel::DataTransfer;

namespace Platform
{
    namespace
    {
        fs::path KnownFolder(KNOWNFOLDERID const& id)
        {
            wil::unique_cotaskmem_string path;
            if (FAILED(SHGetKnownFolderPath(id, 0, nullptr, &path))) return {};
            return fs::path(path.get());
        }

        std::unexpected<std::wstring> LastError(std::wstring const& prefix)
        {
            return std::unexpected(prefix + ErrorMessage(GetLastError()));
        }

        void SetDialogFolder(IFileDialog& dialog, fs::path const& folder)
        {
            com_ptr<IShellItem> item;
            if (!folder.empty() && SUCCEEDED(SHCreateItemFromParsingName(folder.c_str(), nullptr, IID_PPV_ARGS(item.put()))))
            {
                dialog.SetFolder(item.get());
            }
        }

        // 顯示對話框並取得選到的路徑；使用者取消回傳 nullopt
        std::optional<fs::path> ShowFileDialog(IFileDialog& dialog, HWND owner)
        {
            if (FAILED(dialog.Show(owner))) return std::nullopt;
            com_ptr<IShellItem> item;
            check_hresult(dialog.GetResult(item.put()));
            wil::unique_cotaskmem_string path;
            check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
            return fs::path(path.get());
        }
    }

    fs::path ExecutableFolder()
    {
        std::wstring buffer(MAX_PATH, L'\0');
        for (;;)
        {
            DWORD len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
            if (len < buffer.size())
            {
                buffer.resize(len);
                break;
            }
            buffer.resize(buffer.size() * 2);
        }
        return fs::path(buffer).parent_path();
    }

    fs::path LocalAppDataFolder() { return KnownFolder(FOLDERID_LocalAppData); }
    fs::path ProfileFolder() { return KnownFolder(FOLDERID_Profile); }

    void UseLocalWebView2DataFolder()
    {
        auto local = LocalAppDataFolder();
        if (local.empty()) return;
        auto dataFolder = local / L"MarkdownShell" / L"WebView2";
        SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", dataFolder.c_str());
    }

    std::wstring ErrorMessage(DWORD code)
    {
        return std::wstring(hresult_error(HRESULT_FROM_WIN32(code)).message());
    }

    std::expected<void, std::wstring> CreateEmptyFile(fs::path const& path)
    {
        HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return LastError(L"無法建立檔案：");
        CloseHandle(file);
        return {};
    }

    std::expected<void, std::wstring> CreateFolder(fs::path const& path)
    {
        if (!CreateDirectoryW(path.c_str(), nullptr)) return LastError(L"無法建立資料夾：");
        return {};
    }

    std::expected<void, std::wstring> MovePath(fs::path const& from, fs::path const& to, bool allowCopy)
    {
        if (!MoveFileExW(from.c_str(), to.c_str(), allowCopy ? MOVEFILE_COPY_ALLOWED : 0)) return LastError(L"");
        return {};
    }

    bool Recycle(fs::path const& path, HWND owner)
    {
        // SHFileOperation 需要以兩個 \0 結尾的路徑清單
        std::wstring from = path.wstring();
        from.push_back(L'\0');
        SHFILEOPSTRUCTW op{};
        op.hwnd = owner;
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
        int rc = SHFileOperationW(&op);
        std::error_code ec;
        return rc == 0 && !op.fAnyOperationsAborted && !fs::exists(path, ec);
    }

    void OpenWithDefaultApp(fs::path const& file)
    {
        ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, file.parent_path().c_str(), SW_SHOWNORMAL);
    }

    void OpenUrl(std::wstring const& url)
    {
        ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }

    bool LaunchUri(std::wstring const& url)
    {
        try
        {
            winrt::Windows::System::Launcher::LaunchUriAsync(winrt::Windows::Foundation::Uri(url));
            return true;
        }
        catch (hresult_error const&)
        {
            return false;
        }
    }

    void ShowInExplorer(fs::path const& target, bool select)
    {
        if (!select)
        {
            ShellExecuteW(nullptr, L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
        std::wstring params = L"/select,\"" + target.wstring() + L"\"";
        ShellExecuteW(nullptr, nullptr, L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
    }

    void CopyText(std::wstring const& text)
    {
        DataPackage package;
        package.SetText(text);
        Clipboard::SetContent(package);
    }

    winrt::Windows::Foundation::IAsyncOperation<hstring> ReadClipboardTextAsync()
    {
        try
        {
            auto content = Clipboard::GetContent();
            if (!content.Contains(StandardDataFormats::Text())) co_return hstring();
            co_return co_await content.GetTextAsync();
        }
        catch (hresult_error const&)
        {
            co_return hstring();   // 剪貼簿被其他程式佔用
        }
    }

    std::expected<std::optional<fs::path>, std::wstring> PickFolder(HWND owner, fs::path const& start)
    {
        try
        {
            auto dialog = create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
            DWORD options = 0;
            check_hresult(dialog->GetOptions(&options));
            check_hresult(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST));
            dialog->SetTitle(L"選擇要開啟的資料夾");
            SetDialogFolder(*dialog, start);
            return ShowFileDialog(*dialog, owner);
        }
        catch (hresult_error const& e)
        {
            return std::unexpected(L"無法開啟資料夾選擇視窗：" + std::wstring(e.message()));
        }
    }

    std::expected<std::optional<fs::path>, std::wstring> PickSaveFile(
        HWND owner, fs::path const& suggested, std::wstring const& title, std::wstring const& typeName)
    {
        try
        {
            auto dialog = create_instance<IFileSaveDialog>(CLSID_FileSaveDialog);
            DWORD options = 0;
            check_hresult(dialog->GetOptions(&options));
            check_hresult(dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_OVERWRITEPROMPT));
            dialog->SetTitle(title.c_str());
            auto extension = suggested.extension().wstring();
            auto pattern = L"*" + extension;
            COMDLG_FILTERSPEC filter{ typeName.c_str(), pattern.c_str() };
            check_hresult(dialog->SetFileTypes(1, &filter));
            check_hresult(dialog->SetDefaultExtension(extension.c_str() + 1));   // 不含開頭的點
            check_hresult(dialog->SetFileName(suggested.filename().c_str()));
            SetDialogFolder(*dialog, suggested.parent_path());
            return ShowFileDialog(*dialog, owner);
        }
        catch (hresult_error const& e)
        {
            return std::unexpected(L"無法開啟存檔視窗：" + std::wstring(e.message()));
        }
    }

    std::wstring LocalTimeText()
    {
        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t time[16];
        swprintf_s(time, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
        return time;
    }
}
