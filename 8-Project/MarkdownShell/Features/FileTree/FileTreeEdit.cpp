#include "pch.h"
#include "Features/FileTree/FileTree.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Platform/Shell.h"
#include "Ui/Dialog.h"
#include "Ui/XamlHelpers.h"

// FileTree 的檔案操作：新增、就地重新命名（Obsidian 風格）、刪除到資源回收筒、搬移。

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
namespace fs = std::filesystem;

namespace Features
{
    void FileTree::NewItem(fs::path const& folder, ItemKind kind)
    {
        EndRename(false);
        bool isDirectory = kind == ItemKind::Folder;
        auto path = isDirectory ? Core::UniqueName(folder, L"新資料夾", L"")
            : Core::UniqueName(folder, L"未命名", kind == ItemKind::Canvas ? L".canvas" : L".md");
        auto created = isDirectory ? Platform::CreateFolder(path) : Platform::CreateEmptyFile(path);
        if (!created)
        {
            m_hooks.status(created.error());
            return;
        }
        ExpandFolder(folder);
        Sync();
        m_hooks.status(L"已建立 " + path.filename().wstring());
        BeginRename(path, true);
    }

    // ----- 就地重新命名 -----
    // 在樹上方的 overlay（Canvas）放一個 TextBox，蓋在項目文字上；
    // Enter 確認（名稱不合法時留在編輯狀態）、Esc 取消、失去焦點或捲動時確認（不合法就取消）。

    void FileTree::BeginRename(fs::path const& path, bool isNew)
    {
        EndRename(false);
        m_hooks.showTree();   // 樹被摺疊時沒有項目容器，輸入框無處可放
        RevealAndSelect(path);
        // 等節點的容器產生、版面配置完成後再放輸入框
        m_dispatcher.TryEnqueue(winrt::Microsoft::UI::Dispatching::DispatcherQueuePriority::Low,
            Ui::Weak(this, [path, isNew](FileTree& self) { self.ShowRenameBox(path, isNew); }));
    }

    void FileTree::ShowRenameBox(fs::path const& path, bool isNew)
    {
        auto tree = m_views.tree;
        auto overlay = m_views.overlay;
        auto node = FindNodeByPath(path);
        if (!node) return;
        tree.UpdateLayout();
        auto item = tree.ContainerFromNode(node).try_as<TreeViewItem>();
        if (!item)
        {
            if (isNew) AfterNewItem(path);
            return;
        }

        // 找顯示檔名的 TextBlock（第一個 TextBlock 可能是展開箭頭）
        FrameworkElement target = item;
        if (auto label = Ui::FindTextBlock(item, path.filename().wstring())) target = label;
        auto textPos = target.TransformToVisual(overlay).TransformPoint({ 0, 0 });
        auto itemPos = item.TransformToVisual(overlay).TransformPoint({ 0, 0 });

        std::error_code ec;
        bool isDir = fs::is_directory(path, ec);

        TextBox box;
        box.Text(path.filename().wstring());
        box.IsSpellCheckEnabled(false);
        box.IsTextPredictionEnabled(false);
        box.MinHeight(0);
        box.MinWidth(0);
        box.Padding(ThicknessHelper::FromLengths(3, 1, 3, 1));
        box.VerticalContentAlignment(VerticalAlignment::Center);
        if (auto text = target.try_as<TextBlock>()) box.FontSize(text.FontSize());
        double left = std::max(0.0, static_cast<double>(textPos.X) - 4);   // 扣掉 TextBox 的 Padding + 邊框，讓文字對齊原本位置
        double height = std::max(24.0, item.ActualHeight() - 6);
        Canvas::SetLeft(box, left);
        Canvas::SetTop(box, static_cast<double>(itemPos.Y) + (item.ActualHeight() - height) / 2);
        box.Width(std::max(80.0, overlay.ActualWidth() - left - 8));
        box.Height(height);

        m_renameBox = box;
        m_renamePath = path;
        m_renameIsNew = isNew;
        overlay.Children().Append(box);

        box.PreviewKeyDown(Ui::Weak(this, [](FileTree& self, auto&&, KeyRoutedEventArgs const& e)
        {
            if (e.Key() == winrt::Windows::System::VirtualKey::Enter)
            {
                e.Handled(true);
                self.CommitRename(true);
            }
            else if (e.Key() == winrt::Windows::System::VirtualKey::Escape)
            {
                e.Handled(true);
                self.EndRename(true);
                self.m_views.tree.Focus(FocusState::Programmatic);
            }
        }));
        box.LostFocus(Ui::Weak(this, [](FileTree& self, auto&&, auto&&) { self.CommitRename(false); }));
        box.Loaded([selectStem = !isDir](winrt::Windows::Foundation::IInspectable const& sender, auto&&)
        {
            auto b = sender.as<TextBox>();
            b.Focus(FocusState::Programmatic);
            std::wstring text{ b.Text() };
            auto dot = text.rfind(L'.');
            int length = (selectStem && dot != std::wstring::npos && dot > 0) ? static_cast<int>(dot) : static_cast<int>(text.size());
            b.Select(0, length);
        });

        if (auto scroller = Ui::FindDescendant<ScrollViewer>(tree))
        {
            m_treeScrollRevoker = scroller.ViewChanged(auto_revoke, Ui::Weak(this, [](FileTree& self, auto&&, auto&&) { self.CommitRename(false); }));
        }
    }

    // keepOnError：Enter 時名稱不合法就留在編輯狀態；失去焦點時則放棄修改
    void FileTree::CommitRename(bool keepOnError)
    {
        if (!m_renameBox || m_renameBusy) return;
        m_renameBusy = true;
        auto name = Core::Trim(std::wstring(m_renameBox.Text()));
        fs::path result;
        auto error = RenameTo(m_renamePath, name, m_renameIsNew, result);
        m_renameBusy = false;

        if (!error.empty())
        {
            m_hooks.status(error);
            if (keepOnError && m_renameBox)
            {
                m_renameBox.Focus(FocusState::Programmatic);
                m_renameBox.SelectAll();
                return;
            }
            EndRename(true);
            return;
        }
        m_renamePath = result;
        EndRename(true);
    }

    // 移除輸入框；finish 為 true 時，新建的項目接著開啟（不論有沒有改名）
    void FileTree::EndRename(bool finish)
    {
        if (!m_renameBox) return;
        auto box = m_renameBox;
        m_renameBox = nullptr;   // 先清掉，移除時觸發的 LostFocus 才不會再進來
        m_treeScrollRevoker.revoke();
        uint32_t index;
        if (m_views.overlay.Children().IndexOf(box, index)) m_views.overlay.Children().RemoveAt(index);
        if (finish && m_renameIsNew) AfterNewItem(m_renamePath);
        m_renameIsNew = false;
    }

    void FileTree::AfterNewItem(fs::path const& path)
    {
        std::error_code ec;
        if (fs::is_directory(path, ec)) ExpandFolder(path);
        else if (Core::IsOpenable(path)) m_hooks.openFile(path, false);
    }

    // 回傳錯誤訊息，空字串代表成功（result 為新路徑）
    std::wstring FileTree::RenameTo(fs::path const& path, std::wstring name, bool isNew, fs::path& result)
    {
        result = path;
        if (auto err = Core::ValidateName(name); !err.empty()) return err;
        std::error_code ec;
        bool isDir = fs::is_directory(path, ec);
        if (isNew && !isDir && fs::path(name).extension().empty()) name += path.extension().wstring();   // 沒打副檔名：.md 或 .canvas
        if (name == path.filename().wstring()) return {};
        auto target = path.parent_path() / name;
        if (!Core::SamePath(target, path) && fs::exists(target, ec)) return L"已有同名的檔案或資料夾";

        auto oldNode = FindNodeByPath(path);
        bool wasExpanded = oldNode && oldNode.IsExpanded();
        if (auto moved = Platform::MovePath(path, target, false); !moved) return L"無法重新命名：" + moved.error();

        m_hooks.pathMoved(path, target);
        Sync();
        if (wasExpanded) ExpandFolder(target);
        RevealAndSelect(target);
        m_hooks.status(L"已重新命名為 " + name);
        result = target;
        return {};
    }

    fire_and_forget FileTree::DeleteItem(fs::path path)
    {
        auto self = shared_from_this();
        if (Ui::IsDialogOpen()) co_return;

        std::error_code ec;
        bool isDir = fs::is_directory(path, ec);
        auto name = path.filename().wstring();
        std::wstring text = L"要將「" + name + L"」" + (isDir ? L"（含資料夾內所有內容）" : L"") + L"移到資源回收筒嗎？";
        if (auto unsaved = m_hooks.unsavedFileUnder(path); !unsaved.empty())
        {
            text += L"\n\n「" + unsaved + L"」有未儲存的變更，刪除後將會遺失。";
        }

        auto result = co_await Ui::ShowDialogAsync(m_views.tree.XamlRoot(), {
            .title = isDir ? L"刪除資料夾" : L"刪除檔案",
            .content = text,
            .primary = L"刪除",
            .close = L"取消" });
        if (result != ContentDialogResult::Primary) co_return;

        if (!Platform::Recycle(path, m_views.owner))
        {
            m_hooks.status(L"無法刪除「" + name + L"」（可能正在被其他程式使用）");
            co_return;
        }
        m_hooks.pathDeleted(path);
        Sync();
        m_hooks.status(L"已移到資源回收筒：" + name);
    }

    bool FileTree::MoveItem(fs::path const& source, fs::path const& targetFolder)
    {
        auto target = targetFolder / source.filename();
        if (Core::SamePath(target, source)) return false;
        std::error_code ec;
        if (fs::exists(target, ec))
        {
            m_hooks.status(L"「" + Core::DisplayName(targetFolder) + L"」已有同名項目：" + source.filename().wstring());
            return false;
        }
        if (auto moved = Platform::MovePath(source, target, true); !moved)
        {
            m_hooks.status(L"無法移動：" + moved.error());
            return false;
        }
        m_hooks.pathMoved(source, target);
        Sync();
        RevealAndSelect(target);
        m_hooks.status(L"已移動到 " + Core::DisplayName(targetFolder) + L"：" + source.filename().wstring());
        return true;
    }
}
