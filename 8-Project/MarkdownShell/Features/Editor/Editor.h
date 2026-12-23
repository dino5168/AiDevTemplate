#pragma once
// 職責：編輯中的文件（每個分頁一份，共用一個 TextBox；圖片、PDF 也是一份文件，但沒有文字、不能編輯，畫面由 App 交給圖片／PDF 檢視）。Editor.cpp：開啟、儲存、未儲存標記、視窗標題、外觀；
//       EditorDocuments.cpp：切換／關閉文件、← → 歷史、路徑搬移與刪除；EditorExternal.cpp：外部修改偵測、由其他檢視存檔；EditorPaste.cpp：貼上剪貼簿的圖片或圖檔；EditorDrop.cpp：拖入圖檔；EditorLinks.cpp：改名／搬移後更新 Markdown 內的連結。
// 依賴：Core/TextFile、Core/ImageLink、Core/LinkUpdate、Core/PastedImage、Core/PathUtil、Core/Text、Platform/ClipboardImage、Platform/Shell、Ui/Dialog、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include "Core/LinkUpdate.h"
#include "Core/TextFile.h"

#include <deque>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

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
            std::function<void(bool resetScroll)> documentChanged;    // 開檔、關檔、切換、重新載入、路徑改變
            std::function<void()> textEdited;                         // 使用者編輯
            std::function<void()> scrolled;
            std::function<void(int id, std::filesystem::path const& file, bool dirty)> infoChanged;   // 分頁標題用
            std::function<void(bool canBack, bool canForward)> historyChanged;                      // 目前文件的 ← →
            std::function<std::filesystem::path()> rootFolder;        // 開啟的資料夾（其下的圖檔直接連結，不複製）
            std::function<void(int id)> showDocument;                 // 要開的檔案已在其他分頁：切到那個分頁
        };

        static std::shared_ptr<Editor> Create(Views views, Hooks hooks);

        // ----- 目前文件 -----
        void OpenFile(std::filesystem::path path);   // 在目前文件開啟（記入歷史）；有未儲存變更時會先詢問
        bool Save();
        winrt::Windows::Foundation::IAsyncOperation<bool> ConfirmDiscardAsync();   // true＝可以繼續（已儲存或放棄）
        winrt::fire_and_forget CheckExternalChange();   // 磁碟上的檔案被修改或刪除時處理
        void SetAppearance(std::wstring const& fontFamily, double fontSize, bool wrap);
        bool ReplaceText(std::wstring const& text);   // 取代目前文件的全部文字（會標成未儲存）；沒有可編輯的文字文件回傳 false

        bool SaveContent(std::filesystem::path const& file, std::wstring const& text);   // 畫布等檢視自動存檔：更新 file 的內容並寫入（不論是否為目前文件）

        void SaveEdited(std::filesystem::path const& file, std::wstring const& text);   // 預覽直接編輯的自動存檔：磁碟上的檔案已被別人改過時不覆蓋，改走外部修改的詢問

        std::filesystem::path const& CurrentFile() const { return m_currentFile; }
        bool IsDirty() const { return m_dirty; }
        bool IsViewOnly() const;                     // 目前文件是圖片或 PDF（唯讀、沒有文字）
        std::wstring Text() const;
        std::optional<double> ScrollRatio() const;   // 0～1；還沒有捲軸時回傳 nullopt

        void BeginFileDrag(std::filesystem::path const& path);   // 資料夾樹開始拖曳 path（EditorDrop.cpp）
        void EndFileDrag();

        // ----- 多文件（EditorDocuments.cpp） -----
        void SwitchTo(int id);                        // 切到文件 id（沒有就建立空白文件）
        int ActiveId() const { return m_activeId; }
        int DocumentWith(std::filesystem::path const& file) const;   // 已開啟該檔案的文件 id；0＝沒有
        std::filesystem::path FileOf(int id) const;
        winrt::Windows::Foundation::IAsyncOperation<bool> ConfirmCloseAsync(int id);   // true＝可以關閉
        void Drop(int id);                            // 丟棄文件（分頁已關閉）
        winrt::Windows::Foundation::IAsyncOperation<bool> ConfirmDiscardAllAsync();    // 關閉視窗前
        bool AnyDirty() const;
        void GoBack();
        void GoForward();

        void OnPathMoved(std::filesystem::path const& from, std::filesystem::path const& to);
        winrt::fire_and_forget UpdateLinks(std::filesystem::path root, std::filesystem::path from, std::filesystem::path to);   // 接在 OnPathMoved 之後：改寫開啟中與 root 底下的 Markdown 指向 from 的連結
        void OnPathDeleted(std::filesystem::path const& path);
        std::wstring UnsavedFileUnder(std::filesystem::path const& path) const;   // 有未儲存的文件在 path（含）底下時回傳檔名

    private:
        // 非作用中的文件
        struct Stash
        {
            std::filesystem::path file;
            std::optional<std::filesystem::file_time_type> fileTime;
            bool fileMissing{ false };
            Core::TextFile::Format format;
            std::wstring savedText;
            std::wstring text;
            bool dirty{ false };
            double scroll{ 0 };
            int caret{ 0 };
            std::vector<std::filesystem::path> history;
            size_t historyIndex{ 0 };
        };
        struct LinkJob
        {
            Core::LinkMove move;
            std::vector<std::filesystem::path> handled;   // 開啟中、已直接改好的檔案
            Core::LinkUpdateResult result;
        };
        enum class HistoryMove { Push, Back, Forward };

        Editor(Views views, Hooks hooks);
        void Attach();
        void SetDirty(bool dirty);
        void UpdateTitle();
        void Reload(Core::TextFile::LoadResult const& result);
        winrt::fire_and_forget Navigate(std::filesystem::path path, HistoryMove move);
        void Load(std::filesystem::path const& path, Core::TextFile::LoadResult const& result);
        void ShowEmpty();
        void OnPreviewKeyDown(winrt::Microsoft::UI::Xaml::Input::KeyRoutedEventArgs const& args);
        winrt::fire_and_forget PasteImage();
        void OnDragOver(winrt::Microsoft::UI::Xaml::DragEventArgs const& args);
        winrt::fire_and_forget OnDrop(winrt::Microsoft::UI::Xaml::DragEventArgs args);
        void InsertImages(std::vector<std::filesystem::path> const& files);   // 在選取處插入圖檔的連結
        int IndexAt(winrt::Windows::Foundation::Point point) const;           // 編輯框座標 → 字元位置
        Stash TakeActive();
        void RestoreActive(Stash stash);
        bool SaveLinks(std::filesystem::path const& file, std::wstring& saved, std::optional<std::filesystem::file_time_type>& time,
            Core::TextFile::Format const& format, Core::LinkMove const& move, Core::LinkUpdateResult& result);
        bool UpdateActiveLinks(Core::LinkMove const& move, Core::LinkUpdateResult& result);
        bool UpdateStashLinks(int id, Stash& stash, Core::LinkMove const& move, Core::LinkUpdateResult& result);
        void NotifyInfo();
        void NotifyHistory();
        winrt::Windows::Foundation::IAsyncOperation<bool> ConfirmStashAsync(int id);

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Xaml::Controls::ScrollViewer m_scroller{ nullptr };
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_recheckTimer{ nullptr };   // 對話框開著時延後檢查外部修改

        std::filesystem::path m_dragPath;   // 正從資料夾樹拖曳的項目；空＝沒有

        // 作用中的文件
        int m_activeId{ 0 };
        std::filesystem::path m_currentFile;
        std::optional<std::filesystem::file_time_type> m_fileTime;   // 載入／存檔時的修改時間
        bool m_fileMissing{ false };
        Core::TextFile::Format m_format;
        std::wstring m_savedText;
        bool m_dirty{ false };
        std::vector<std::filesystem::path> m_history;
        size_t m_historyIndex{ 0 };

        std::map<int, Stash> m_stashed;
        std::deque<LinkJob> m_linkJobs;   // 等待在背景改寫連結的改名；第一個正在處理
    };
}
