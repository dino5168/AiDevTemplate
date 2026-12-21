#pragma once
// 職責：目前開啟的檔案：開啟、儲存、關閉、未儲存標記、視窗標題、外部修改偵測（EditorExternal.cpp）。
// 依賴：Core/TextFile、Core/PathUtil、Core/Text、Platform/Shell、Ui/Dialog、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include "Core/TextFile.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>

namespace Features
{
    class Editor : public std::enable_shared_from_this<Editor>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::TextBox editor{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock title{ nullptr };       // 編輯器上方的檔名
            winrt::Microsoft::UI::Xaml::UIElement dirtyMark{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Control saveButton{ nullptr };
        };

        struct Hooks
        {
            std::function<void(std::wstring const&)> status;
            std::function<void(std::wstring const&)> titleChanged;    // 視窗標題
            std::function<void(bool resetScroll)> documentChanged;    // 開檔、關檔、重新載入、路徑改變
            std::function<void()> textEdited;                         // 使用者編輯
            std::function<void()> scrolled;
        };

        static std::shared_ptr<Editor> Create(Views views, Hooks hooks);

        winrt::fire_and_forget OpenFile(std::filesystem::path path);   // 有未儲存變更時會先詢問
        bool Save();
        void Close();
        winrt::Windows::Foundation::IAsyncOperation<bool> ConfirmDiscardAsync();   // true＝可以繼續（已儲存或放棄）

        winrt::fire_and_forget CheckExternalChange();   // 磁碟上的檔案被修改或刪除時處理
        void OnPathMoved(std::filesystem::path const& from, std::filesystem::path const& to);
        void OnPathDeleted(std::filesystem::path const& path);
        std::wstring UnsavedFileUnder(std::filesystem::path const& path) const;   // 目前檔案在 path（含）底下且未儲存時回傳檔名

        std::filesystem::path const& CurrentFile() const { return m_currentFile; }
        bool IsDirty() const { return m_dirty; }
        std::wstring Text() const;
        std::optional<double> ScrollRatio() const;   // 0～1；還沒有捲軸時回傳 nullopt

    private:
        Editor(Views views, Hooks hooks);
        void Attach();
        void SetDirty(bool dirty);
        void UpdateTitle();
        void Reload(Core::TextFile::LoadResult const& result);

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Xaml::Controls::ScrollViewer m_scroller{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_recheckTimer{ nullptr };   // 對話框開著時延後檢查外部修改

        std::filesystem::path m_currentFile;
        std::optional<std::filesystem::file_time_type> m_fileTime;   // 載入／存檔時的修改時間
        bool m_fileMissing{ false };
        Core::TextFile::Format m_format;
        std::wstring m_savedText;
        bool m_dirty{ false };
    };
}
