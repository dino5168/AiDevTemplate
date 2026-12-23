#include "pch.h"
#include "Features/FileTree/FileTree.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Platform/Shell.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
namespace fs = std::filesystem;

namespace
{
    struct DirEntry
    {
        fs::path path;
        std::wstring sortKey;
        bool isDirectory;
    };

    // 列出資料夾內容（排除隱藏項目），資料夾在前、依名稱排序
    std::vector<DirEntry> ListFolder(fs::path const& folder)
    {
        std::vector<DirEntry> entries;
        std::error_code ec;
        for (fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
        {
            auto const& p = it->path();
            if (Core::IsHiddenEntry(p)) continue;
            std::error_code dirEc;
            bool isDir = it->is_directory(dirEc);
            entries.push_back({ p, Core::Lower(p.filename().wstring()), isDir });
        }
        std::sort(entries.begin(), entries.end(), [](DirEntry const& a, DirEntry const& b)
        {
            if (a.isDirectory != b.isDirectory) return a.isDirectory;
            return a.sortKey < b.sortKey;
        });
        return entries;
    }
}

namespace Features
{
    std::shared_ptr<FileTree> FileTree::Create(Views views, Hooks hooks)
    {
        auto tree = std::shared_ptr<FileTree>(new FileTree(std::move(views), std::move(hooks)));
        tree->Attach();
        return tree;
    }

    FileTree::FileTree(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void FileTree::Attach()
    {
        m_dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_watchTimer = m_dispatcher.CreateTimer();
        m_watchTimer.Interval(std::chrono::milliseconds(300));
        m_watchTimer.IsRepeating(false);
        m_watchTimer.Tick(Ui::Weak(this, [](FileTree& self, auto&&, auto&&)
        {
            self.Sync();
            self.m_hooks.filesChanged(false);
        }));

        auto tree = m_views.tree;
        tree.Expanding(Ui::Weak(this, [](FileTree& self, auto&&, TreeViewExpandingEventArgs const& args)
        {
            auto node = args.Node();
            if (!node.HasUnrealizedChildren()) return;
            if (auto info = self.FindNode(node))
            {
                auto path = info->path;   // PopulateChildren 會改動 m_nodes，先複製
                self.PopulateChildren(node, path);
            }
            node.HasUnrealizedChildren(false);
        }));
        tree.ItemInvoked(Ui::Weak(this, [](FileTree& self, auto&&, TreeViewItemInvokedEventArgs const& args) { self.OnItemInvoked(args); }));

        m_views.newFileButton.Click(Ui::Weak(this, [](FileTree& self, auto&&, auto&&) { self.NewFile(); }));
        m_views.newCanvasButton.Click(Ui::Weak(this, [](FileTree& self, auto&&, auto&&) { self.NewCanvas(); }));
        m_views.newFolderButton.Click(Ui::Weak(this, [](FileTree& self, auto&&, auto&&) { self.NewSelected(ItemKind::Folder); }));
        m_views.refreshButton.Click(Ui::Weak(this, [](FileTree& self, auto&&, auto&&)
        {
            if (self.m_root.empty()) return;
            self.Sync();
            self.m_hooks.filesChanged(true);
            self.m_hooks.status(L"已重新整理");
        }));
        m_views.collapseAllButton.Click(Ui::Weak(this, [](FileTree& self, auto&&, auto&&) { self.CollapseAll(); }));

        AttachMenuAndDrag();
    }

    fire_and_forget FileTree::PickFolder()
    {
        auto self = shared_from_this();
        auto picked = Platform::PickFolder(m_views.owner, m_root);
        if (!picked) m_hooks.status(picked.error());
        else if (*picked) m_hooks.folderPicked(**picked);
        co_return;
    }

    void FileTree::OpenFolder(fs::path const& folder)
    {
        bool changed = folder != m_root;
        m_root = folder;
        m_nodes.clear();
        m_views.tree.RootNodes().Clear();
        PopulateChildren(nullptr, folder);

        m_views.folderTitle.Text(Core::DisplayName(folder));
        ToolTipService::SetToolTip(m_views.folderTitle, box_value(folder.wstring()));
        m_views.emptyPanel.Visibility(Visibility::Collapsed);
        for (auto const& button : { m_views.refreshButton, m_views.newFileButton, m_views.newCanvasButton, m_views.newFolderButton, m_views.collapseAllButton })
        {
            button.IsEnabled(true);
        }
        StartWatcher();
        m_hooks.folderOpened(folder, changed);
    }

    void FileTree::NewFile()
    {
        NewSelected(ItemKind::File);
    }

    void FileTree::NewCanvas()
    {
        NewSelected(ItemKind::Canvas);
    }

    void FileTree::NewSelected(ItemKind kind)
    {
        if (m_root.empty())
        {
            m_hooks.status(L"請先開啟資料夾");
            return;
        }
        NewItem(SelectedFolder(), kind);
    }

    void FileTree::Stop()
    {
        if (m_watchTimer) m_watchTimer.Stop();
        m_watcher.Stop();
    }

    TreeViewNode FileTree::CreateNode(fs::path const& path, bool isDirectory)
    {
        TreeViewNode node;
        node.Content(box_value(path.filename().wstring()));   // Obsidian 風格：不顯示檔案圖示
        node.HasUnrealizedChildren(isDirectory);
        m_nodes[get_abi(node)] = NodeInfo{ path, isDirectory, node };
        return node;
    }

    void FileTree::ForgetNode(TreeViewNode const& node)
    {
        for (auto const& child : node.Children()) ForgetNode(child);
        m_nodes.erase(get_abi(node));
    }

    void FileTree::PopulateChildren(TreeViewNode const& parent, fs::path const& folder)
    {
        auto children = parent ? parent.Children() : m_views.tree.RootNodes();
        for (auto const& e : ListFolder(folder))
        {
            children.Append(CreateNode(e.path, e.isDirectory));
        }
    }

    // 依磁碟現況更新樹狀檢視：只增刪有變動的節點，保留展開狀態、選取與捲動位置
    void FileTree::Sync()
    {
        if (m_root.empty()) return;
        SyncChildren(nullptr, m_root);
    }

    void FileTree::SyncChildren(TreeViewNode const& parent, fs::path const& folder)
    {
        auto children = parent ? parent.Children() : m_views.tree.RootNodes();
        auto entries = ListFolder(folder);

        // 1. 移除已不存在（或類型改變）的節點
        for (int i = static_cast<int>(children.Size()) - 1; i >= 0; --i)
        {
            auto node = children.GetAt(i);
            auto info = FindNode(node);
            bool keep = info && std::any_of(entries.begin(), entries.end(), [&](DirEntry const& e)
            {
                return e.isDirectory == info->isDirectory && e.path.filename() == info->path.filename();
            });
            if (!keep)
            {
                ForgetNode(node);
                children.RemoveAt(i);
            }
        }

        // 2. 依排序插入新項目（剩下的舊節點本來就依同樣順序排列）
        for (uint32_t i = 0; i < entries.size(); ++i)
        {
            auto const& e = entries[i];
            if (i < children.Size())
            {
                auto info = FindNode(children.GetAt(i));
                if (info && info->path.filename() == e.path.filename() && info->isDirectory == e.isDirectory) continue;
            }
            children.InsertAt(i, CreateNode(e.path, e.isDirectory));
        }

        // 3. 已展開過的子資料夾也要同步
        for (auto const& node : children)
        {
            auto info = FindNode(node);
            if (info && info->isDirectory && !node.HasUnrealizedChildren())
            {
                auto path = info->path;
                SyncChildren(node, path);
            }
        }
    }

    FileTree::NodeInfo const* FileTree::FindNode(TreeViewNode const& node) const
    {
        auto it = m_nodes.find(get_abi(node));
        return it == m_nodes.end() ? nullptr : &it->second;
    }

    TreeViewNode FileTree::FindNodeByPath(fs::path const& path) const
    {
        for (auto const& [key, info] : m_nodes)
        {
            if (Core::SamePath(info.path, path)) return info.node;
        }
        return nullptr;
    }

    void FileTree::ExpandFolder(fs::path const& folder)
    {
        if (Core::SamePath(folder, m_root)) return;
        auto node = FindNodeByPath(folder);
        if (!node)
        {
            // 上層還沒展開過：先展開上層
            if (folder.has_parent_path() && folder.parent_path() != folder && Core::IsUnder(folder, m_root))
            {
                ExpandFolder(folder.parent_path());
                node = FindNodeByPath(folder);
            }
            if (!node) return;
        }
        if (node.HasUnrealizedChildren())
        {
            PopulateChildren(node, folder);
            node.HasUnrealizedChildren(false);
        }
        node.IsExpanded(true);
    }

    void FileTree::RevealAndSelect(fs::path const& path)
    {
        ExpandFolder(path.parent_path());
        auto node = FindNodeByPath(path);
        if (!node) return;
        m_views.tree.SelectedNode(node);
        m_dispatcher.TryEnqueue(Ui::Weak(this, [node](FileTree& self)
        {
            if (auto item = self.m_views.tree.ContainerFromNode(node).try_as<TreeViewItem>()) item.StartBringIntoView();
        }));
    }

    void FileTree::StartWatcher()
    {
        m_watcher.Stop();
        auto weak = weak_from_this();
        auto dispatcher = m_dispatcher;
        m_watcher.Start(m_root, [weak, dispatcher](std::vector<std::wstring> const& changed)
        {
            bool relevant = changed.empty() ||
                std::any_of(changed.begin(), changed.end(), [](std::wstring const& p) { return !Core::IsHiddenRelative(p); });
            if (!relevant) return;
            dispatcher.TryEnqueue([weak]
            {
                if (auto self = weak.lock())
                {
                    self->m_watchTimer.Stop();
                    self->m_watchTimer.Start();
                }
            });
        });
    }
}
