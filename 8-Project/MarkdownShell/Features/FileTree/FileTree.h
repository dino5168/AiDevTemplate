#pragma once
// 職責：左側資料夾樹。FileTree.cpp：開啟資料夾、延遲展開、依磁碟同步、監看變更；
//       FileTreeEdit.cpp：新增、就地重新命名、刪除、搬移；FileTreeMenu.cpp：點選、收合、右鍵選單、按鍵、拖曳。
// 依賴：Core/PathUtil、Core/Text、Platform/FolderWatcher、Platform/Shell、Ui/Dialog、Ui/XamlHelpers
// 執行緒：UI 執行緒（監看回呼在背景執行緒，會切回 UI 執行緒）

#include "Platform/FolderWatcher.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>

namespace Features
{
    class FileTree : public std::enable_shared_from_this<FileTree>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::TreeView tree{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Canvas overlay{ nullptr };      // 疊在樹上，放就地重新命名的輸入框
            winrt::Microsoft::UI::Xaml::Controls::TextBlock folderTitle{ nullptr };
            winrt::Microsoft::UI::Xaml::UIElement emptyPanel{ nullptr };          // 尚未開啟資料夾時的提示
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase newFileButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase newCanvasButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase newFolderButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase refreshButton{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Primitives::ButtonBase collapseAllButton{ nullptr };
            HWND owner{ nullptr };   // 選資料夾對話框的擁有者視窗
        };

        struct Hooks
        {
            std::function<void(std::filesystem::path const&, bool newTab)> openFile;   // newTab：Ctrl+點選或右鍵「在新分頁開啟」
            std::function<void(std::filesystem::path const&)> openSource;              // 右鍵「以原始碼開啟」（.html、.canvas）
            std::function<void(std::wstring const&)> status;
            std::function<void()> showTree;   // 要在樹上就地命名，面板若已摺疊請展開
            std::function<void(std::filesystem::path const&)> folderPicked;   // 使用者選了資料夾；確認後呼叫 OpenFolder()
            std::function<void(std::filesystem::path const& root, bool changed)> folderOpened;
            std::function<void(bool manual)> filesChanged;   // 樹已依磁碟同步；manual＝使用者按重新整理
            std::function<void(std::filesystem::path const& from, std::filesystem::path const& to)> pathMoved;
            std::function<void(std::filesystem::path const&)> pathDeleted;
            std::function<std::wstring(std::filesystem::path const&)> unsavedFileUnder;   // 刪除前警告用；空＝沒有
            std::function<void(std::filesystem::path const& folder)> openInTerminal;
            std::function<void(std::filesystem::path const&)> dragStarted;   // 開始拖曳項目（可拖到別的面板）
            std::function<void()> dragEnded;
        };

        static std::shared_ptr<FileTree> Create(Views views, Hooks hooks);

        std::filesystem::path const& Root() const { return m_root; }
        void OpenFolder(std::filesystem::path const& folder);
        winrt::fire_and_forget PickFolder();   // 顯示選資料夾對話框，結果交給 folderPicked
        void NewFile();   // 在選取的資料夾（沒有就根目錄）新增檔案並就地命名
        void NewCanvas();   // 同上，新增畫布（.canvas）
        void Stop();   // 停止監看（視窗關閉時）

    private:
        struct NodeInfo
        {
            std::filesystem::path path;
            bool isDirectory{ false };
            winrt::Microsoft::UI::Xaml::Controls::TreeViewNode node{ nullptr };
        };
        using TreeViewNode = winrt::Microsoft::UI::Xaml::Controls::TreeViewNode;

        FileTree(Views views, Hooks hooks);
        void Attach();

        // FileTree.cpp
        void PopulateChildren(TreeViewNode const& parent, std::filesystem::path const& folder);
        TreeViewNode CreateNode(std::filesystem::path const& path, bool isDirectory);
        void ForgetNode(TreeViewNode const& node);
        void Sync();
        void SyncChildren(TreeViewNode const& parent, std::filesystem::path const& folder);
        NodeInfo const* FindNode(TreeViewNode const& node) const;
        TreeViewNode FindNodeByPath(std::filesystem::path const& path) const;
        void ExpandFolder(std::filesystem::path const& folder);
        void RevealAndSelect(std::filesystem::path const& path);
        void StartWatcher();

        // FileTreeEdit.cpp
        enum class ItemKind { File, Canvas, Folder };
        void NewSelected(ItemKind kind);
        void NewItem(std::filesystem::path const& folder, ItemKind kind);
        void BeginRename(std::filesystem::path const& path, bool isNew);
        void ShowRenameBox(std::filesystem::path const& path, bool isNew);
        void CommitRename(bool keepOnError);
        void EndRename(bool finish);
        void AfterNewItem(std::filesystem::path const& path);
        std::wstring RenameTo(std::filesystem::path const& path, std::wstring name, bool isNew, std::filesystem::path& result);
        winrt::fire_and_forget DeleteItem(std::filesystem::path path);
        bool MoveItem(std::filesystem::path const& source, std::filesystem::path const& targetFolder);

        // FileTreeMenu.cpp
        void AttachMenuAndDrag();
        TreeViewNode NodeFromElement(winrt::Windows::Foundation::IInspectable const& element) const;
        std::filesystem::path SelectedFolder() const;
        void CollapseAll();
        void OnItemInvoked(winrt::Microsoft::UI::Xaml::Controls::TreeViewItemInvokedEventArgs const& args);
        void ShowContextMenu(winrt::Microsoft::UI::Xaml::Input::ContextRequestedEventArgs const& args);
        winrt::Microsoft::UI::Xaml::FrameworkElement AnchorFor(std::filesystem::path const& path);
        std::optional<std::filesystem::path> DropTargetFolder(winrt::Microsoft::UI::Xaml::DragEventArgs const& e);

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue m_dispatcher{ nullptr };
        std::filesystem::path m_root;
        std::unordered_map<void*, NodeInfo> m_nodes;   // key：TreeViewNode 的 ABI 指標

        Platform::FolderWatcher m_watcher;
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_watchTimer{ nullptr };   // 合併短時間內的多次通知

        // 就地重新命名
        winrt::Microsoft::UI::Xaml::Controls::TextBox m_renameBox{ nullptr };
        std::filesystem::path m_renamePath;
        bool m_renameIsNew{ false };
        bool m_renameBusy{ false };
        winrt::Microsoft::UI::Xaml::Controls::ScrollViewer::ViewChanged_revoker m_treeScrollRevoker;

        std::filesystem::path m_dragSource;   // 拖曳中的項目
    };
}
