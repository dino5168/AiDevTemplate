#include "pch.h"
#include "Features/FileTree/FileTree.h"
#include "Core/PathUtil.h"
#include "Platform/Shell.h"
#include "Ui/XamlHelpers.h"

// FileTree 的互動：點選、全部收合、右鍵選單、F2／Delete、拖曳搬移。

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
using winrt::Windows::ApplicationModel::DataTransfer::DataPackageOperation;
namespace fs = std::filesystem;

namespace Features
{
    void FileTree::AttachMenuAndDrag()
    {
        auto tree = m_views.tree;
        tree.ContextRequested(Ui::Weak(this, [](FileTree& self, auto&&, ContextRequestedEventArgs const& args) { self.ShowContextMenu(args); }));

        tree.AddHandler(UIElement::KeyDownEvent(), box_value(KeyEventHandler(Ui::Weak(this, [](FileTree& self, auto&&, KeyRoutedEventArgs const& e)
        {
            auto node = self.m_views.tree.SelectedNode();
            auto info = node ? self.FindNode(node) : nullptr;
            if (!info) return;
            auto path = info->path;
            if (e.Key() == winrt::Windows::System::VirtualKey::F2)
            {
                e.Handled(true);
                self.BeginRename(path, false);
            }
            else if (e.Key() == winrt::Windows::System::VirtualKey::Delete)
            {
                e.Handled(true);
                self.DeleteItem(path);
            }
        }))), true);

        // ----- 拖曳搬移 -----
        // 使用 Copy 作為接受的操作：TreeViewItem 遇到 Move 會自行搬動節點，我們要先搬檔案再依磁碟更新樹。
        tree.DragItemsStarting(Ui::Weak(this, [](FileTree& self, auto&&, TreeViewDragItemsStartingEventArgs const& args)
        {
            self.m_dragSource.clear();
            auto items = args.Items();
            auto node = items.Size() == 1 ? items.GetAt(0).try_as<TreeViewNode>() : nullptr;
            auto info = node ? self.FindNode(node) : nullptr;
            if (!info)
            {
                args.Cancel(true);
                return;
            }
            self.m_dragSource = info->path;
            args.Data().SetText(info->path.wstring());
            args.Data().RequestedOperation(DataPackageOperation::Copy);
            self.m_hooks.dragStarted(info->path);
        }));
        tree.DragItemsCompleted(Ui::Weak(this, [](FileTree& self, auto&&, auto&&)
        {
            self.m_dragSource.clear();
            self.m_hooks.dragEnded();
        }));

        tree.AddHandler(UIElement::DragOverEvent(), box_value(DragEventHandler(Ui::Weak(this, [](FileTree& self, auto&&, DragEventArgs const& e)
        {
            if (self.m_dragSource.empty()) return;
            if (auto folder = self.DropTargetFolder(e))
            {
                e.AcceptedOperation(DataPackageOperation::Copy);
                auto ui = e.DragUIOverride();
                ui.Caption(L"移動到 " + Core::DisplayName(*folder));
                ui.IsCaptionVisible(true);
                ui.IsGlyphVisible(false);
            }
            else
            {
                e.AcceptedOperation(DataPackageOperation::None);
            }
            e.Handled(true);
        }))), true);

        tree.AddHandler(UIElement::DropEvent(), box_value(DragEventHandler(Ui::Weak(this, [](FileTree& self, auto&&, DragEventArgs const& e)
        {
            if (self.m_dragSource.empty()) return;
            e.Handled(true);
            auto folder = self.DropTargetFolder(e);
            auto source = self.m_dragSource;
            self.m_dragSource.clear();
            if (!folder) return;
            // 拖放進行中不要改動樹狀檢視，等拖放結束再搬移
            self.m_dispatcher.TryEnqueue(Ui::Weak(&self, [source, target = *folder](FileTree& s) { s.MoveItem(source, target); }));
        }))), true);
    }

    void FileTree::ShowContextMenu(ContextRequestedEventArgs const& args)
    {
        args.Handled(true);
        if (m_root.empty()) return;

        auto node = NodeFromElement(args.OriginalSource());
        auto info = node ? FindNode(node) : nullptr;
        bool isRoot = info == nullptr;
        fs::path target = isRoot ? m_root : info->path;
        fs::path folder = (isRoot || info->isDirectory) ? target : target.parent_path();
        if (node) m_views.tree.SelectedNode(node);

        MenuFlyout menu;
        auto add = [&](wchar_t const* text, wchar_t const* glyph, auto action, wchar_t const* accel = nullptr)
        {
            MenuFlyoutItem item;
            item.Text(text);
            item.Icon(Ui::MakeIcon(glyph));
            if (accel) item.KeyboardAcceleratorTextOverride(accel);
            item.Click(Ui::Weak(this, [action](FileTree& self, auto&&, auto&&) { action(self); }));
            menu.Items().Append(item);
        };

        if (!isRoot && !info->isDirectory && Core::IsOpenable(target))
        {
            add(L"在新分頁開啟", L"\uE141", [target](FileTree& self) { self.m_hooks.openFile(target, true); }, L"Ctrl+點選");
            if (Core::IsWebPage(target) || Core::IsCanvas(target))
            {
                add(L"以原始碼開啟", L"\uE206", [target](FileTree& self) { self.m_hooks.openSource(target); }, L"Ctrl+U");
            }
            menu.Items().Append(MenuFlyoutSeparator());
        }
        add(L"新增檔案", L"\uE0CD", [folder](FileTree& self) { self.NewItem(folder, ItemKind::File); });
        add(L"新增畫布", L"\uE1C1", [folder](FileTree& self) { self.NewItem(folder, ItemKind::Canvas); });
        add(L"新增資料夾", L"\uE0DE", [folder](FileTree& self) { self.NewItem(folder, ItemKind::Folder); });
        if (!isRoot)
        {
            menu.Items().Append(MenuFlyoutSeparator());
            add(L"重新命名", L"\uE1F9", [target](FileTree& self) { self.BeginRename(target, false); }, L"F2");
            add(L"刪除", L"\uE18E", [target](FileTree& self) { self.DeleteItem(target); }, L"Delete");
        }
        menu.Items().Append(MenuFlyoutSeparator());
        add(L"在檔案總管中顯示", L"\uE247", [target, isRoot](FileTree&) { Platform::ShowInExplorer(target, !isRoot); });
        add(L"複製路徑", L"\uE0A2", [target](FileTree& self)
        {
            Platform::CopyText(target.wstring());
            self.m_hooks.status(L"已複製路徑：" + target.wstring());
        });
        add(L"在終端機開啟", L"\uE185", [folder](FileTree& self) { self.m_hooks.openInTerminal(folder); });

        winrt::Windows::Foundation::Point pos;
        if (args.TryGetPosition(m_views.tree, pos))
        {
            Primitives::FlyoutShowOptions options;
            options.Position(pos);
            menu.ShowAt(m_views.tree, options);
        }
        else
        {
            menu.ShowAt(AnchorFor(target));
        }
    }

    // 由點擊位置的元素往上找到所屬的 TreeViewItem，再換成節點
    TreeViewNode FileTree::NodeFromElement(winrt::Windows::Foundation::IInspectable const& element) const
    {
        auto tree = m_views.tree;
        auto current = element.try_as<DependencyObject>();
        while (current && current != tree)
        {
            if (auto item = current.try_as<TreeViewItem>()) return tree.NodeFromContainer(item);
            current = Media::VisualTreeHelper::GetParent(current);
        }
        return nullptr;
    }

    // 新增的目標資料夾：選取的資料夾、選取檔案所在的資料夾，否則為根資料夾
    fs::path FileTree::SelectedFolder() const
    {
        auto node = m_views.tree.SelectedNode();
        auto info = node ? FindNode(node) : nullptr;
        if (!info) return m_root;
        return info->isDirectory ? info->path : info->path.parent_path();
    }

    void FileTree::CollapseAll()
    {
        std::function<void(winrt::Windows::Foundation::Collections::IVector<TreeViewNode> const&)> collapse = [&](auto const& nodes)
        {
            for (auto const& node : nodes)
            {
                collapse(node.Children());
                node.IsExpanded(false);
            }
        };
        collapse(m_views.tree.RootNodes());
    }

    void FileTree::OnItemInvoked(TreeViewItemInvokedEventArgs const& args)
    {
        auto node = args.InvokedItem().try_as<TreeViewNode>();
        auto info = node ? FindNode(node) : nullptr;
        if (!info) return;

        if (info->isDirectory) node.IsExpanded(!node.IsExpanded());
        else if (Core::IsOpenable(info->path))
        {
            auto ctrl = winrt::Microsoft::UI::Input::InputKeyboardSource::GetKeyStateForCurrentThread(winrt::Windows::System::VirtualKey::Control);
            bool ctrlDown = (static_cast<uint32_t>(ctrl) & static_cast<uint32_t>(winrt::Windows::UI::Core::CoreVirtualKeyStates::Down)) != 0;
            m_hooks.openFile(info->path, ctrlDown);
        }
        else m_hooks.status(L"目前只能開啟文字檔：" + info->path.filename().wstring());
    }

    FrameworkElement FileTree::AnchorFor(fs::path const& path)
    {
        if (auto node = FindNodeByPath(path))
        {
            if (auto item = m_views.tree.ContainerFromNode(node).try_as<FrameworkElement>()) return item;
        }
        return m_views.tree;
    }

    // 拖曳事件的 OriginalSource 不一定在 TreeViewItem 內，改以指標座標命中測試找出下方的項目
    std::optional<fs::path> FileTree::DropTargetFolder(DragEventArgs const& e)
    {
        if (m_dragSource.empty() || m_root.empty()) return std::nullopt;
        TreeViewNode node{ nullptr };
        for (auto const& element : Media::VisualTreeHelper::FindElementsInHostCoordinates(e.GetPosition(nullptr), m_views.tree))
        {
            if (auto item = element.try_as<TreeViewItem>())
            {
                node = m_views.tree.NodeFromContainer(item);
                break;
            }
        }
        auto info = node ? FindNode(node) : nullptr;
        fs::path folder = !info ? m_root : (info->isDirectory ? info->path : info->path.parent_path());
        if (Core::SamePath(folder, m_dragSource.parent_path()) || Core::SamePath(folder, m_dragSource) || Core::IsUnder(folder, m_dragSource))
        {
            return std::nullopt;
        }
        return folder;
    }
}
