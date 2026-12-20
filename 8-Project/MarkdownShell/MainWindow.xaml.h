#pragma once

#include "MainWindow.g.h"
#include "FolderWatcher.h"
#include "Settings.h"
#include "PseudoTerminal.h"
#include "TextFile.h"

#include <set>

namespace winrt::MarkdownShell::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;
        void InitializeComponent();

        // ----- 工具列 -----
        winrt::fire_and_forget OnOpenFolderClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnRefreshClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnSaveClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnNewFileClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnNewFolderClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnCollapseAllClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        std::filesystem::path SelectedFolder();

        // ----- 資料夾樹 -----
        void OnTreeExpanding(Microsoft::UI::Xaml::Controls::TreeView const&, Microsoft::UI::Xaml::Controls::TreeViewExpandingEventArgs const&);
        void OnTreeItemInvoked(Microsoft::UI::Xaml::Controls::TreeView const&, Microsoft::UI::Xaml::Controls::TreeViewItemInvokedEventArgs const&);
        void OnTreeContextRequested(Microsoft::UI::Xaml::UIElement const&, Microsoft::UI::Xaml::Input::ContextRequestedEventArgs const&);
        void OnTreeDragItemsStarting(Microsoft::UI::Xaml::Controls::TreeView const&, Microsoft::UI::Xaml::Controls::TreeViewDragItemsStartingEventArgs const&);
        void OnTreeDragItemsCompleted(Microsoft::UI::Xaml::Controls::TreeView const&, Microsoft::UI::Xaml::Controls::TreeViewDragItemsCompletedEventArgs const&);

        // ----- 編輯器 -----
        void OnEditorTextChanged(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Controls::TextChangedEventArgs const&);
        void OnEditorLoaded(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // ----- 預覽 -----
        void OnViewModeClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

        // ----- 分隔條 -----
        void OnSplitterPointerPressed(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnSplitterPointerMoved(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnSplitterPointerReleased(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);
        void OnSplitterCaptureLost(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::PointerRoutedEventArgs const&);

        // ----- PowerShell -----
        void OnShellClearClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);
        void OnShellRestartClick(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::RoutedEventArgs const&);

    private:
        struct NodeInfo
        {
            std::filesystem::path path;
            bool isDirectory{ false };
            Microsoft::UI::Xaml::Controls::TreeViewNode node{ nullptr };
        };

        HWND WindowHandle();
        void SetupWindow();
        void SetupSplitters();
        void OnWindowClosed();

        // 資料夾樹
        void OpenFolder(std::filesystem::path const& folder);
        void PopulateChildren(Microsoft::UI::Xaml::Controls::TreeViewNode const& parent, std::filesystem::path const& folder);
        Microsoft::UI::Xaml::Controls::TreeViewNode CreateNode(std::filesystem::path const& path, bool isDirectory);
        void ForgetNode(Microsoft::UI::Xaml::Controls::TreeViewNode const& node);
        void SyncTree();
        void SyncChildren(Microsoft::UI::Xaml::Controls::TreeViewNode const& parent, std::filesystem::path const& folder);
        NodeInfo const* FindNode(Microsoft::UI::Xaml::Controls::TreeViewNode const& node) const;
        Microsoft::UI::Xaml::Controls::TreeViewNode FindNodeByPath(std::filesystem::path const& path) const;
        Microsoft::UI::Xaml::Controls::TreeViewNode NodeFromElement(winrt::Windows::Foundation::IInspectable const& element);
        void ExpandFolder(std::filesystem::path const& folder);
        void RevealAndSelect(std::filesystem::path const& path);
        std::optional<std::filesystem::path> PickFolder();

        // 檔案管理
        void StartWatcher();
        void OnFolderChanged();
        winrt::fire_and_forget CheckCurrentFileChanged();
        void BeginInlineRename(std::filesystem::path const& path, bool isNew);
        void ShowInlineEditor(std::filesystem::path const& path, bool isNew);
        void CommitInlineRename(bool keepOnError);
        void EndInlineRename(bool finish);
        void AfterNewItem(std::filesystem::path const& path);
        std::wstring RenameTo(std::filesystem::path const& path, std::wstring name, bool isNew, std::filesystem::path& result);
        Microsoft::UI::Xaml::FrameworkElement AnchorFor(std::filesystem::path const& path);
        void NewItem(std::filesystem::path const& folder, bool isDirectory);
        void RenameItem(std::filesystem::path const& path);
        winrt::fire_and_forget DeleteItem(std::filesystem::path path);
        bool MoveItem(std::filesystem::path const& source, std::filesystem::path const& targetFolder);
        void OnPathMoved(std::filesystem::path const& from, std::filesystem::path const& to);
        void CloseCurrentFile();
        std::optional<std::filesystem::path> DropTargetFolder(Microsoft::UI::Xaml::DragEventArgs const& e);
        void OnTreeDragOver(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const&);
        void OnTreeDrop(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::DragEventArgs const&);
        void OnTreeKeyDown(winrt::Windows::Foundation::IInspectable const&, Microsoft::UI::Xaml::Input::KeyRoutedEventArgs const&);

        // 編輯器
        winrt::fire_and_forget OpenFile(std::filesystem::path path);
        winrt::Windows::Foundation::IAsyncOperation<bool> ConfirmDiscardChangesAsync();
        winrt::fire_and_forget HandleCloseRequest();
        bool SaveCurrentFile();
        void SetDirty(bool dirty);
        void UpdateTitle();
        void ShowStatus(std::wstring const& text);

        // 預覽
        winrt::fire_and_forget InitializePreview();
        void OnPreviewMessage(winrt::hstring const& json);
        void OnPreviewLink(std::wstring const& url);
        void ApplyViewMode(int mode);
        void ApplyPreviewRatio();
        void SchedulePreviewUpdate();
        void UpdatePreview(bool resetScroll = false);
        void MapDocumentFolder();
        void SyncPreviewScroll();
        std::wstring ResolveEmbed(std::wstring const& name);
        std::optional<std::filesystem::path> FindFileUnder(std::filesystem::path const& folder, std::wstring const& name);
        std::wstring ToVirtualUrl(std::filesystem::path const& file);

        // 終端機（ConPTY + xterm.js）
        winrt::fire_and_forget InitializeTerminal();
        void OnTerminalMessage(winrt::hstring const& json);
        void PostTerminal(winrt::hstring const& json);
        void PostTerminalText(std::wstring const& type, std::wstring const& text);
        void SendTerminalConfig();
        winrt::fire_and_forget PasteToTerminal();
        void StartShell();
        void RestartShell();
        void OnShellExited(DWORD code);
        void QueueShellOutput(std::wstring text);
        void FlushShellOutput();
        void ShellSetLocation(std::filesystem::path const& folder);
        void FocusTerminal();

        Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        Settings m_settings;
        bool m_forceClose{ false };
        bool m_dialogOpen{ false };

        std::filesystem::path m_rootFolder;
        std::unordered_map<void*, NodeInfo> m_nodes;
        // 就地重新命名
        Microsoft::UI::Xaml::Controls::TextBox m_renameBox{ nullptr };
        std::filesystem::path m_renamePath;
        bool m_renameIsNew{ false };
        bool m_renameBusy{ false };
        Microsoft::UI::Xaml::Controls::ScrollViewer::ViewChanged_revoker m_treeScrollRevoker;

        FolderWatcher m_watcher;
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_watchTimer{ nullptr };
        std::filesystem::path m_dragSource;      // 從樹狀檢視拖曳中的項目

        std::filesystem::path m_currentFile;
        std::optional<std::filesystem::file_time_type> m_fileTime;   // 載入／存檔時的修改時間，用來偵測外部修改
        bool m_fileMissing{ false };
        TextFile::Format m_format;
        std::wstring m_savedText;
        bool m_dirty{ false };

        // 預覽
        int m_viewMode{ 1 };
        double m_previewRatio{ 0.5 };
        bool m_previewReady{ false };      // 預覽頁已載入並送出 ready
        bool m_previewFailed{ false };
        std::filesystem::path m_mappedDocFolder;   // 目前檔案所在資料夾（相對路徑的基準）
        Microsoft::UI::Dispatching::DispatcherQueueTimer m_previewTimer{ nullptr };
        Microsoft::UI::Xaml::Controls::ScrollViewer m_editorScroller{ nullptr };
        std::unordered_map<std::wstring, std::wstring> m_embedCache;   // 嵌入檔名 -> 網址（重新整理時清除）

        enum class DragTarget { Tree, Shell, Preview };
        DragTarget m_dragTarget{ DragTarget::Tree };
        bool m_dragging{ false };
        bool m_dragVertical{ true };
        double m_dragStart{ 0 };
        double m_dragOrigin{ 0 };

        PseudoTerminal m_shell;
        bool m_terminalReady{ false };     // 終端機頁已載入並回報行列數
        bool m_shellExited{ false };       // shell 已結束，等使用者按 Enter 重新啟動
        short m_termCols{ 120 };
        short m_termRows{ 30 };
        std::mutex m_pendingLock;
        std::wstring m_pendingOutput;
        bool m_flushScheduled{ false };
    };
}

namespace winrt::MarkdownShell::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
