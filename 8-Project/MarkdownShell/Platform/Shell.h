#pragma once
// 職責：Windows Shell／檔案系統操作的薄包裝：特殊資料夾、建立／搬移／回收、開啟檔案或網址、剪貼簿、選資料夾、選存檔位置。
// 依賴：無
// 執行緒：UI 執行緒（PickFolder、PickSaveFile 會顯示對話框）

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

namespace Platform
{
    std::filesystem::path ExecutableFolder();
    std::filesystem::path LocalAppDataFolder();   // 失敗回傳空路徑
    std::filesystem::path ProfileFolder();        // 失敗回傳空路徑

    // 免安裝程式：WebView2 的使用者資料放 %LOCALAPPDATA%\MarkdownShell\WebView2（所有 WebView2 共用）
    void UseLocalWebView2DataFolder();

    std::wstring ErrorMessage(DWORD code);   // Win32 錯誤碼 → 系統訊息

    std::expected<void, std::wstring> CreateEmptyFile(std::filesystem::path const& path);
    std::expected<void, std::wstring> CreateFolder(std::filesystem::path const& path);
    std::expected<void, std::wstring> MovePath(std::filesystem::path const& from, std::filesystem::path const& to, bool allowCopy);
    bool Recycle(std::filesystem::path const& path, HWND owner);   // 移到資源回收筒；失敗（例如被佔用）回傳 false

    void OpenWithDefaultApp(std::filesystem::path const& file);
    void OpenUrl(std::wstring const& url);           // ShellExecute
    bool LaunchUri(std::wstring const& url);         // Windows.System.Launcher；失敗回傳 false
    void ShowInExplorer(std::filesystem::path const& target, bool select);

    void CopyText(std::wstring const& text);
    winrt::Windows::Foundation::IAsyncOperation<winrt::hstring> ReadClipboardTextAsync();   // 沒有文字或被佔用時回傳空字串

    // 取消回傳 nullopt；無法顯示對話框回傳錯誤訊息
    std::expected<std::optional<std::filesystem::path>, std::wstring> PickFolder(HWND owner, std::filesystem::path const& start);

    // 另存新檔；suggested 是預設的資料夾與檔名，副檔名固定用它的。回傳值同 PickFolder，已存在的檔案由對話框詢問是否取代
    std::expected<std::optional<std::filesystem::path>, std::wstring> PickSaveFile(
        HWND owner, std::filesystem::path const& suggested, std::wstring const& title, std::wstring const& typeName);

    std::wstring LocalTimeText();   // HH:MM:SS
}
