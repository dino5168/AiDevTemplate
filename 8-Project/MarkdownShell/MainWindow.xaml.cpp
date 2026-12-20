#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

#include "SplitterBar.h"

#include <ShlObj.h>
#include <cwctype>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
using namespace winrt::Windows::Foundation;
namespace fs = std::filesystem;

namespace
{
    constexpr double MinTreeWidth = 140;
    constexpr double MinEditorWidth = 320;
    constexpr double MinShellHeight = 90;
    constexpr double MinEditorHeight = 120;

    std::wstring Lower(std::wstring s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        return s;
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
            L".ps1", L".psm1", L".bat", L".cmd", L".py", L".js", L".ts", L".html", L".css",
            L".c", L".cpp", L".h", L".hpp", L".cs", L".rs", L".toml", L".gitignore" };
        auto ext = Lower(p.extension().wstring());
        if (ext.empty()) ext = Lower(p.filename().wstring());
        return exts.contains(ext);
    }

    std::wstring DisplayName(fs::path const& p)
    {
        auto name = p.filename().wstring();
        return name.empty() ? p.wstring() : name;   // 磁碟根目錄（例如 C:\）沒有檔名
    }

    std::wstring Trim(std::wstring const& s)
    {
        auto b = s.find_first_not_of(L" \t");
        if (b == std::wstring::npos) return {};
        auto e = s.find_last_not_of(L" \t");
        return s.substr(b, e - b + 1);
    }

    // ----- 檔案管理 -----

    // 樹狀檢視不顯示的項目：. 開頭（.git、.vs、.vscode…）與建置／套件資料夾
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

    // 監看到的相對路徑中，只要有一段是隱藏名稱就忽略（例如 .git 內部的大量變更）
    bool IsHiddenRelative(std::wstring const& relative)
    {
        for (auto const& part : fs::path(relative))
        {
            if (IsHiddenName(part.wstring())) return true;
        }
        return false;
    }

    bool SamePath(fs::path const& a, fs::path const& b)
    {
        return Lower(a.lexically_normal().wstring()) == Lower(b.lexically_normal().wstring());
    }

    // 回傳錯誤訊息；空字串代表名稱可用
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

    // 換行統一為 \n，用來比較編輯器內容與磁碟內容
    std::wstring NormalizeNewlines(std::wstring_view text)
    {
        std::wstring out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == L'\r')
            {
                out += L'\n';
                if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            }
            else
            {
                out += text[i];
            }
        }
        return out;
    }

    std::optional<fs::file_time_type> WriteTime(fs::path const& p)
    {
        std::error_code ec;
        auto t = fs::last_write_time(p, ec);
        if (ec) return std::nullopt;
        return t;
    }

    // 在 folder 中找一個不重複的名稱：未命名.md、未命名 2.md…
    fs::path UniqueName(fs::path const& folder, std::wstring const& stem, std::wstring const& ext)
    {
        std::error_code ec;
        for (int i = 1;; ++i)
        {
            auto name = stem + (i == 1 ? L"" : L" " + std::to_wstring(i)) + ext;
            if (!fs::exists(folder / name, ec)) return folder / name;
        }
    }

    // 圖示一律用 Lucide 字型（與 XAML 的 IconFont 相同），字碼見 lucide-static 的 lucide.css
    FontIcon MakeIcon(wchar_t const* glyph)
    {
        static Media::FontFamily const iconFont{ L"ms-appx:///Assets/Fonts/lucide.ttf#lucide" };
        FontIcon icon;
        icon.FontFamily(iconFont);
        icon.Glyph(glyph);
        return icon;
    }

    // ----- 預覽 -----
    constexpr double MinPreviewPane = 160;
    constexpr double PreviewSplitterWidth = 9;
    constexpr wchar_t PreviewHostName[] = L"preview.example";
    constexpr wchar_t TerminalHostName[] = L"terminal.example";

    // 免安裝程式：WebView2 的使用者資料放在 %LOCALAPPDATA%，不要寫到 exe 旁邊。
    // 預覽與終端機兩個 WebView2 用同一個資料夾（共用同一個瀏覽器行程）。
    void UseLocalWebView2DataFolder()
    {
        wil::unique_cotaskmem_string localAppData;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &localAppData)))
        {
            auto dataFolder = std::filesystem::path(localAppData.get()) / L"MarkdownShell" / L"WebView2";
            SetEnvironmentVariableW(L"WEBVIEW2_USER_DATA_FOLDER", dataFolder.c_str());
        }
    }

    bool IsWebUrl(std::wstring const& url)
    {
        auto lower = Lower(url);
        return lower.starts_with(L"https://") || lower.starts_with(L"http://");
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

    // 本機檔案透過 https://files.example/C:/資料夾/檔名 提供給預覽頁（由 WebResourceRequested 讀檔回應）。
    // 用絕對路徑當網址，相對路徑（含 ../）可由瀏覽器自然解析，也不會有不同資料夾同名檔案的快取問題。
    constexpr wchar_t FilesPrefix[] = L"https://files.example/";

    std::wstring FileToUrl(fs::path const& file)
    {
        std::wstring url = FilesPrefix;
        bool first = true;
        for (auto const& part : file.lexically_normal())
        {
            auto s = part.wstring();
            if (s.empty() || s == L"\\" || s == L"/") continue;
            if (!first) url += L"/";
            url += first ? s : std::wstring(winrt::Windows::Foundation::Uri::EscapeComponent(s));   // 磁碟代號 C: 保持原樣
            first = false;
        }
        return url;
    }

    std::optional<fs::path> UrlToFile(std::wstring const& url)
    {
        std::wstring prefix = FilesPrefix;
        if (Lower(url.substr(0, prefix.size())) != prefix) return std::nullopt;
        auto rest = url.substr(prefix.size());
        rest = rest.substr(0, rest.find_first_of(L"?#"));

        fs::path file;
        size_t start = 0;
        bool first = true;
        while (start <= rest.size())
        {
            auto slash = rest.find(L'/', start);
            auto part = std::wstring(winrt::Windows::Foundation::Uri::UnescapeComponent(
                rest.substr(start, slash == std::wstring::npos ? std::wstring::npos : slash - start)));
            if (first)
            {
                if (part.size() != 2 || part[1] != L':') return std::nullopt;   // 只接受 C: 這種磁碟代號開頭
                file = part + L"\\";
                first = false;
            }
            else if (!part.empty())
            {
                file /= part;
            }
            if (slash == std::wstring::npos) break;
            start = slash + 1;
        }
        if (first) return std::nullopt;
        return file.lexically_normal();
    }

    bool IsUnder(fs::path const& file, fs::path const& base)
    {
        if (base.empty()) return false;
        auto rel = file.lexically_normal().lexically_relative(base.lexically_normal());
        return !rel.empty() && *rel.begin() != L"..";
    }

    std::wstring ContentTypeFor(fs::path const& file)
    {
        static const std::unordered_map<std::wstring, std::wstring> types = {
            { L".png", L"image/png" }, { L".jpg", L"image/jpeg" }, { L".jpeg", L"image/jpeg" }, { L".gif", L"image/gif" },
            { L".bmp", L"image/bmp" }, { L".webp", L"image/webp" }, { L".svg", L"image/svg+xml" }, { L".ico", L"image/x-icon" },
            { L".avif", L"image/avif" }, { L".mp4", L"video/mp4" }, { L".webm", L"video/webm" }, { L".mp3", L"audio/mpeg" } };
        auto it = types.find(Lower(file.extension().wstring()));
        return it == types.end() ? L"application/octet-stream" : it->second;
    }

    std::wstring ToNewlines(std::wstring text)
    {
        std::replace(text.begin(), text.end(), L'\r', L'\n');
        return text;
    }

    // 取出所有 ![[名稱|...]] 的名稱（與 preview.js 的解析方式一致）
    std::vector<std::wstring> FindEmbeds(std::wstring const& text)
    {
        std::vector<std::wstring> names;
        size_t pos = 0;
        while ((pos = text.find(L"![[", pos)) != std::wstring::npos)
        {
            auto end = text.find(L"]]", pos + 3);
            if (end == std::wstring::npos) break;
            auto inner = text.substr(pos + 3, end - pos - 3);
            pos = end + 2;
            if (inner.find_first_of(L"\r\n") != std::wstring::npos) continue;
            auto bar = inner.find(L'|');
            auto target = Trim(bar == std::wstring::npos ? inner : inner.substr(0, bar));
            auto hash = target.find(L'#');
            if (hash != std::wstring::npos) target = Trim(target.substr(0, hash));
            if (!target.empty()) names.push_back(target);
        }
        return names;
    }

    template <typename T>
    T FindDescendant(DependencyObject const& root)
    {
        int count = Media::VisualTreeHelper::GetChildrenCount(root);
        for (int i = 0; i < count; ++i)
        {
            auto child = Media::VisualTreeHelper::GetChild(root, i);
            if (auto match = child.try_as<T>()) return match;
            if (auto found = FindDescendant<T>(child)) return found;
        }
        return nullptr;
    }
}

namespace winrt::MarkdownShell::implementation
{
    // ======================================================================
    // 視窗初始化
    // ======================================================================

    void MainWindow::InitializeComponent()
    {
        MainWindowT::InitializeComponent();
        m_dispatcher = Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_settings = Settings::Load();

        SetupWindow();
        SetupSplitters();

        TreeColumn().Width(GridLengthHelper::FromPixels(std::max(MinTreeWidth, m_settings.treeWidth)));
        ShellRow().Height(GridLengthHelper::FromPixels(std::max(MinShellHeight, m_settings.shellHeight)));

        m_previewRatio = m_settings.previewRatio;
        m_previewTimer = m_dispatcher.CreateTimer();
        m_previewTimer.Interval(std::chrono::milliseconds(300));
        m_previewTimer.IsRepeating(false);
        m_previewTimer.Tick([weak = get_weak()](auto&&, auto&&)
        {
            if (auto self = weak.get()) self->UpdatePreview();
        });
        ApplyViewMode(m_settings.previewMode);
        InitializePreview();

        // 檔案變更：合併短時間內的多次通知，300ms 後才一次處理
        m_watchTimer = m_dispatcher.CreateTimer();
        m_watchTimer.Interval(std::chrono::milliseconds(300));
        m_watchTimer.IsRepeating(false);
        m_watchTimer.Tick([weak = get_weak()](auto&&, auto&&)
        {
            if (auto self = weak.get()) self->OnFolderChanged();
        });

        auto tree = FolderTree();
        tree.AddHandler(UIElement::DragOverEvent(), box_value(DragEventHandler{ this, &MainWindow::OnTreeDragOver }), true);
        tree.AddHandler(UIElement::DropEvent(), box_value(DragEventHandler{ this, &MainWindow::OnTreeDrop }), true);
        tree.AddHandler(UIElement::KeyDownEvent(), box_value(KeyEventHandler{ this, &MainWindow::OnTreeKeyDown }), true);

        std::error_code ec;
        if (!m_settings.lastFolder.empty() && fs::is_directory(m_settings.lastFolder, ec))
        {
            OpenFolder(m_settings.lastFolder);
        }

        InitializeTerminal();   // 頁面載入並量好行列數後才啟動 shell
        UpdateTitle();
    }

    HWND MainWindow::WindowHandle()
    {
        return Microsoft::UI::GetWindowFromWindowId(AppWindow().Id());
    }

    void MainWindow::SetupWindow()
    {
        auto appWindow = AppWindow();

        // 仿 Obsidian：隱藏原生標題列，內容延伸到最上方；AppTitleBar 當拖曳區，系統按鈕背景透明
        ExtendsContentIntoTitleBar(true);
        SetTitleBar(AppTitleBar());
        auto titleBar = appWindow.TitleBar();
        titleBar.ButtonBackgroundColor(Windows::UI::Color{ 0, 0, 0, 0 });
        titleBar.ButtonInactiveBackgroundColor(Windows::UI::Color{ 0, 0, 0, 0 });

        double scale = GetDpiForWindow(WindowHandle()) / 96.0;
        appWindow.Resize({ static_cast<int32_t>(1280 * scale), static_cast<int32_t>(820 * scale) });

        // 置中
        auto area = Microsoft::UI::Windowing::DisplayArea::GetFromWindowId(appWindow.Id(), Microsoft::UI::Windowing::DisplayAreaFallback::Nearest);
        if (area)
        {
            auto work = area.WorkArea();
            auto size = appWindow.Size();
            appWindow.Move({ work.X + std::max(0, (work.Width - size.Width) / 2), work.Y + std::max(0, (work.Height - size.Height) / 2) });
        }

        // 啟動時最大化（上面的大小／位置是還原視窗時使用）
        if (auto presenter = appWindow.Presenter().try_as<Microsoft::UI::Windowing::OverlappedPresenter>())
        {
            presenter.Maximize();
        }

        appWindow.Closing([weak = get_weak()](auto&&, Microsoft::UI::Windowing::AppWindowClosingEventArgs const& args)
        {
            if (auto self = weak.get())
            {
                if (self->m_dirty && !self->m_forceClose)
                {
                    args.Cancel(true);
                    self->HandleCloseRequest();
                }
            }
        });

        Closed([weak = get_weak()](auto&&, auto&&)
        {
            if (auto self = weak.get()) self->OnWindowClosed();
        });
    }

    void MainWindow::OnWindowClosed()
    {
        m_settings.treeWidth = TreeColumn().ActualWidth();
        m_settings.shellHeight = ShellRow().ActualHeight();
        m_settings.lastFolder = m_rootFolder.wstring();
        m_settings.previewMode = m_viewMode;
        m_settings.previewRatio = m_previewRatio;
        m_settings.Save();
        if (m_previewTimer) m_previewTimer.Stop();
        if (m_watchTimer) m_watchTimer.Stop();
        m_watcher.Stop();
        m_shell.Stop();
    }

    // ======================================================================
    // 工具列
    // ======================================================================

    fire_and_forget MainWindow::OnOpenFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        auto strong = get_strong();
        if (auto folder = PickFolder())
        {
            OpenFolder(*folder);
        }
        co_return;
    }

    void MainWindow::OnRefreshClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (m_rootFolder.empty()) return;
        SyncTree();
        m_embedCache.clear();
        UpdatePreview();
        ShowStatus(L"已重新整理");
    }

    void MainWindow::OnSaveClick(IInspectable const&, RoutedEventArgs const&)
    {
        SaveCurrentFile();
    }

    // 新增的目標資料夾：選取的資料夾、選取檔案所在的資料夾，否則為根資料夾
    fs::path MainWindow::SelectedFolder()
    {
        auto node = FolderTree().SelectedNode();
        auto info = node ? FindNode(node) : nullptr;
        if (!info) return m_rootFolder;
        return info->isDirectory ? info->path : info->path.parent_path();
    }

    void MainWindow::OnNewFileClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_rootFolder.empty()) NewItem(SelectedFolder(), false);
    }

    void MainWindow::OnNewFolderClick(IInspectable const&, RoutedEventArgs const&)
    {
        if (!m_rootFolder.empty()) NewItem(SelectedFolder(), true);
    }

    void MainWindow::OnCollapseAllClick(IInspectable const&, RoutedEventArgs const&)
    {
        std::function<void(Collections::IVector<TreeViewNode> const&)> collapse = [&](Collections::IVector<TreeViewNode> const& nodes)
        {
            for (auto const& node : nodes)
            {
                collapse(node.Children());
                node.IsExpanded(false);
            }
        };
        collapse(FolderTree().RootNodes());
    }

    std::optional<fs::path> MainWindow::PickFolder()
    {
        try
        {
            auto dialog = winrt::create_instance<IFileOpenDialog>(CLSID_FileOpenDialog);
            DWORD options = 0;
            check_hresult(dialog->GetOptions(&options));
            check_hresult(dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST));
            dialog->SetTitle(L"選擇要開啟的資料夾");
            if (!m_rootFolder.empty())
            {
                com_ptr<IShellItem> start;
                if (SUCCEEDED(SHCreateItemFromParsingName(m_rootFolder.c_str(), nullptr, IID_PPV_ARGS(start.put()))))
                {
                    dialog->SetFolder(start.get());
                }
            }
            if (FAILED(dialog->Show(WindowHandle()))) return std::nullopt;   // 使用者取消

            com_ptr<IShellItem> item;
            check_hresult(dialog->GetResult(item.put()));
            wil::unique_cotaskmem_string path;
            check_hresult(item->GetDisplayName(SIGDN_FILESYSPATH, &path));
            return fs::path(path.get());
        }
        catch (hresult_error const& e)
        {
            ShowStatus(L"無法開啟資料夾選擇視窗：" + std::wstring(e.message()));
            return std::nullopt;
        }
    }

    // ======================================================================
    // 資料夾樹
    // ======================================================================

    void MainWindow::OpenFolder(fs::path const& folder)
    {
        bool changed = folder != m_rootFolder;
        m_rootFolder = folder;
        m_nodes.clear();
        FolderTree().RootNodes().Clear();
        PopulateChildren(nullptr, folder);

        FolderTitle().Text(DisplayName(folder));
        ToolTipService::SetToolTip(FolderTitle(), box_value(folder.wstring()));
        EmptyFolderPanel().Visibility(Visibility::Collapsed);
        RefreshButton().IsEnabled(true);
        NewFileButton().IsEnabled(true);
        NewFolderButton().IsEnabled(true);
        CollapseAllButton().IsEnabled(true);
        m_settings.lastFolder = folder.wstring();

        m_embedCache.clear();
        MapDocumentFolder();
        StartWatcher();

        if (changed && m_shell.IsRunning())
        {
            ShellSetLocation(folder);
        }
    }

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
                if (IsHiddenEntry(p)) continue;
                std::error_code dirEc;
                bool isDir = it->is_directory(dirEc);
                entries.push_back({ p, Lower(p.filename().wstring()), isDir });
            }
            std::sort(entries.begin(), entries.end(), [](DirEntry const& a, DirEntry const& b)
            {
                if (a.isDirectory != b.isDirectory) return a.isDirectory;
                return a.sortKey < b.sortKey;
            });
            return entries;
        }
    }

    TreeViewNode MainWindow::CreateNode(fs::path const& path, bool isDirectory)
    {
        TreeViewNode node;
        node.Content(box_value(path.filename().wstring()));   // Obsidian 風格：不顯示檔案圖示
        node.HasUnrealizedChildren(isDirectory);
        m_nodes[winrt::get_abi(node)] = NodeInfo{ path, isDirectory, node };
        return node;
    }

    void MainWindow::ForgetNode(TreeViewNode const& node)
    {
        for (auto const& child : node.Children()) ForgetNode(child);
        m_nodes.erase(winrt::get_abi(node));
    }

    void MainWindow::PopulateChildren(TreeViewNode const& parent, fs::path const& folder)
    {
        auto children = parent ? parent.Children() : FolderTree().RootNodes();
        for (auto const& e : ListFolder(folder))
        {
            children.Append(CreateNode(e.path, e.isDirectory));
        }
    }

    // 依磁碟現況更新樹狀檢視：只增刪有變動的節點，保留展開狀態、選取與捲動位置
    void MainWindow::SyncTree()
    {
        if (m_rootFolder.empty()) return;
        SyncChildren(nullptr, m_rootFolder);
    }

    void MainWindow::SyncChildren(TreeViewNode const& parent, fs::path const& folder)
    {
        auto children = parent ? parent.Children() : FolderTree().RootNodes();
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

    MainWindow::NodeInfo const* MainWindow::FindNode(TreeViewNode const& node) const
    {
        auto it = m_nodes.find(winrt::get_abi(node));
        return it == m_nodes.end() ? nullptr : &it->second;
    }

    TreeViewNode MainWindow::FindNodeByPath(fs::path const& path) const
    {
        for (auto const& [key, info] : m_nodes)
        {
            if (SamePath(info.path, path)) return info.node;
        }
        return nullptr;
    }

    // 由點擊位置的元素往上找到所屬的 TreeViewItem，再換成節點
    TreeViewNode MainWindow::NodeFromElement(IInspectable const& element)
    {
        auto tree = FolderTree();
        auto current = element.try_as<DependencyObject>();
        while (current && current != tree)
        {
            if (auto item = current.try_as<TreeViewItem>()) return tree.NodeFromContainer(item);
            current = Media::VisualTreeHelper::GetParent(current);
        }
        return nullptr;
    }

    void MainWindow::ExpandFolder(fs::path const& folder)
    {
        if (SamePath(folder, m_rootFolder)) return;
        auto node = FindNodeByPath(folder);
        if (!node)
        {
            // 上層還沒展開過：先展開上層
            if (folder.has_parent_path() && folder.parent_path() != folder && IsUnder(folder, m_rootFolder))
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

    void MainWindow::RevealAndSelect(fs::path const& path)
    {
        ExpandFolder(path.parent_path());
        if (auto node = FindNodeByPath(path))
        {
            FolderTree().SelectedNode(node);
            m_dispatcher.TryEnqueue([weak = get_weak(), node]
            {
                auto self = weak.get();
                if (!self) return;
                if (auto item = self->FolderTree().ContainerFromNode(node).try_as<TreeViewItem>())
                {
                    item.StartBringIntoView();
                }
            });
        }
    }

    void MainWindow::OnTreeExpanding(TreeView const&, TreeViewExpandingEventArgs const& args)
    {
        auto node = args.Node();
        if (!node.HasUnrealizedChildren()) return;
        if (auto info = FindNode(node))
        {
            auto path = info->path;   // PopulateChildren 會改動 m_nodes，先複製
            PopulateChildren(node, path);
        }
        node.HasUnrealizedChildren(false);
    }

    void MainWindow::OnTreeItemInvoked(TreeView const&, TreeViewItemInvokedEventArgs const& args)
    {
        auto node = args.InvokedItem().try_as<TreeViewNode>();
        if (!node) return;
        auto info = FindNode(node);
        if (!info) return;

        if (info->isDirectory)
        {
            node.IsExpanded(!node.IsExpanded());
        }
        else if (IsEditableText(info->path))
        {
            OpenFile(info->path);
        }
        else
        {
            ShowStatus(L"目前只能開啟文字檔：" + info->path.filename().wstring());
        }
    }

    // ======================================================================
    // 檔案管理：右鍵選單、新增／重新命名／刪除、拖曳搬移、變更監看
    // ======================================================================

    void MainWindow::OnTreeContextRequested(UIElement const&, ContextRequestedEventArgs const& args)
    {
        args.Handled(true);
        if (m_rootFolder.empty()) return;

        auto node = NodeFromElement(args.OriginalSource());
        auto info = node ? FindNode(node) : nullptr;
        bool isRoot = info == nullptr;
        fs::path target = isRoot ? m_rootFolder : info->path;
        fs::path folder = (isRoot || info->isDirectory) ? target : target.parent_path();
        if (node) FolderTree().SelectedNode(node);

        MenuFlyout menu;
        auto add = [&](wchar_t const* text, wchar_t const* glyph, std::function<void()> action, wchar_t const* accel = nullptr)
        {
            MenuFlyoutItem item;
            item.Text(text);
            item.Icon(MakeIcon(glyph));
            if (accel) item.KeyboardAcceleratorTextOverride(accel);
            item.Click([action](auto&&, auto&&) { action(); });
            menu.Items().Append(item);
        };

        add(L"新增檔案", L"\uE0CD", [this, folder] { NewItem(folder, false); });
        add(L"新增資料夾", L"\uE0DE", [this, folder] { NewItem(folder, true); });
        if (!isRoot)
        {
            menu.Items().Append(MenuFlyoutSeparator());
            add(L"重新命名", L"\uE1F9", [this, target] { RenameItem(target); }, L"F2");
            add(L"刪除", L"\uE18E", [this, target] { DeleteItem(target); }, L"Delete");
        }
        menu.Items().Append(MenuFlyoutSeparator());
        add(L"在檔案總管中顯示", L"\uE247", [this, target, isRoot]
        {
            if (isRoot)
            {
                ShellExecuteW(WindowHandle(), L"open", target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            }
            else
            {
                std::wstring params = L"/select,\"" + target.wstring() + L"\"";
                ShellExecuteW(WindowHandle(), nullptr, L"explorer.exe", params.c_str(), nullptr, SW_SHOWNORMAL);
            }
        });
        add(L"複製路徑", L"\uE0A2", [this, target]
        {
            Windows::ApplicationModel::DataTransfer::DataPackage package;
            package.SetText(target.wstring());
            Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
            ShowStatus(L"已複製路徑：" + target.wstring());
        });
        add(L"在終端機開啟", L"\uE185", [this, folder]
        {
            if (m_shell.IsRunning())
            {
                ShellSetLocation(folder);
                FocusTerminal();
            }
            else
            {
                ShowStatus(L"PowerShell 未執行");
            }
        });

        Windows::Foundation::Point pos;
        if (args.TryGetPosition(FolderTree(), pos))
        {
            Primitives::FlyoutShowOptions options;
            options.Position(pos);
            menu.ShowAt(FolderTree(), options);
        }
        else
        {
            menu.ShowAt(AnchorFor(target));
        }
    }

    void MainWindow::OnTreeKeyDown(IInspectable const&, KeyRoutedEventArgs const& e)
    {
        auto node = FolderTree().SelectedNode();
        auto info = node ? FindNode(node) : nullptr;
        if (!info) return;
        auto path = info->path;
        if (e.Key() == Windows::System::VirtualKey::F2)
        {
            e.Handled(true);
            RenameItem(path);
        }
        else if (e.Key() == Windows::System::VirtualKey::Delete)
        {
            e.Handled(true);
            DeleteItem(path);
        }
    }

    FrameworkElement MainWindow::AnchorFor(fs::path const& path)
    {
        if (auto node = FindNodeByPath(path))
        {
            if (auto item = FolderTree().ContainerFromNode(node).try_as<FrameworkElement>()) return item;
        }
        return FolderTree();
    }

    // ----- 就地重新命名（Obsidian 風格）-----
    // 在資料夾樹上方的 TreeOverlay（Canvas）放一個 TextBox，蓋在項目文字上；
    // Enter 確認（名稱不合法時留在編輯狀態）、Esc 取消、失去焦點或捲動時確認（不合法就取消）。

    void MainWindow::NewItem(fs::path const& folder, bool isDirectory)
    {
        EndInlineRename(false);
        auto path = isDirectory ? UniqueName(folder, L"新資料夾", L"") : UniqueName(folder, L"未命名", L".md");
        if (isDirectory)
        {
            if (!CreateDirectoryW(path.c_str(), nullptr))
            {
                ShowStatus(L"無法建立資料夾：" + std::wstring(hresult_error(HRESULT_FROM_WIN32(GetLastError())).message()));
                return;
            }
        }
        else
        {
            HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (file == INVALID_HANDLE_VALUE)
            {
                ShowStatus(L"無法建立檔案：" + std::wstring(hresult_error(HRESULT_FROM_WIN32(GetLastError())).message()));
                return;
            }
            CloseHandle(file);
        }

        ExpandFolder(folder);
        SyncTree();
        ShowStatus(L"已建立 " + path.filename().wstring());
        BeginInlineRename(path, true);
    }

    void MainWindow::RenameItem(fs::path const& path)
    {
        BeginInlineRename(path, false);
    }

    void MainWindow::BeginInlineRename(fs::path const& path, bool isNew)
    {
        EndInlineRename(false);
        RevealAndSelect(path);
        // 等節點的容器產生、版面配置完成後再放輸入框
        m_dispatcher.TryEnqueue(Microsoft::UI::Dispatching::DispatcherQueuePriority::Low, [weak = get_weak(), path, isNew]
        {
            if (auto self = weak.get()) self->ShowInlineEditor(path, isNew);
        });
    }

    void MainWindow::ShowInlineEditor(fs::path const& path, bool isNew)
    {
        auto tree = FolderTree();
        auto overlay = TreeOverlay();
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
        auto name = path.filename().wstring();
        std::function<TextBlock(DependencyObject const&)> findLabel = [&](DependencyObject const& root) -> TextBlock
        {
            int count = Media::VisualTreeHelper::GetChildrenCount(root);
            for (int i = 0; i < count; ++i)
            {
                auto child = Media::VisualTreeHelper::GetChild(root, i);
                if (auto text = child.try_as<TextBlock>(); text && text.Text() == name) return text;
                if (auto found = findLabel(child)) return found;
            }
            return nullptr;
        };
        if (auto label = findLabel(item)) target = label;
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

        box.PreviewKeyDown([weak = get_weak()](auto&&, KeyRoutedEventArgs const& e)
        {
            auto self = weak.get();
            if (!self) return;
            if (e.Key() == Windows::System::VirtualKey::Enter)
            {
                e.Handled(true);
                self->CommitInlineRename(true);
            }
            else if (e.Key() == Windows::System::VirtualKey::Escape)
            {
                e.Handled(true);
                self->EndInlineRename(true);
                self->FolderTree().Focus(FocusState::Programmatic);
            }
        });
        box.LostFocus([weak = get_weak()](auto&&, auto&&)
        {
            if (auto self = weak.get()) self->CommitInlineRename(false);
        });
        box.Loaded([selectStem = !isDir](IInspectable const& sender, auto&&)
        {
            auto b = sender.as<TextBox>();
            b.Focus(FocusState::Programmatic);
            std::wstring text{ b.Text() };
            auto dot = text.rfind(L'.');
            int length = (selectStem && dot != std::wstring::npos && dot > 0) ? static_cast<int>(dot) : static_cast<int>(text.size());
            b.Select(0, length);
        });

        if (auto scroller = FindDescendant<ScrollViewer>(tree))
        {
            m_treeScrollRevoker = scroller.ViewChanged(auto_revoke, [weak = get_weak()](auto&&, auto&&)
            {
                if (auto self = weak.get()) self->CommitInlineRename(false);
            });
        }
    }

    // keepOnError：Enter 時名稱不合法就留在編輯狀態；失去焦點時則放棄修改
    void MainWindow::CommitInlineRename(bool keepOnError)
    {
        if (!m_renameBox || m_renameBusy) return;
        m_renameBusy = true;
        auto name = Trim(std::wstring(m_renameBox.Text()));
        fs::path result;
        auto error = RenameTo(m_renamePath, name, m_renameIsNew, result);
        m_renameBusy = false;

        if (!error.empty())
        {
            ShowStatus(error);
            if (keepOnError && m_renameBox)
            {
                m_renameBox.Focus(FocusState::Programmatic);
                m_renameBox.SelectAll();
                return;
            }
            EndInlineRename(true);
            return;
        }
        m_renamePath = result;
        EndInlineRename(true);
    }

    // 移除輸入框；finish 為 true 時，新建的檔案接著開啟（不論有沒有改名）
    void MainWindow::EndInlineRename(bool finish)
    {
        if (!m_renameBox) return;
        auto box = m_renameBox;
        m_renameBox = nullptr;       // 先清掉，移除時觸發的 LostFocus 才不會再進來
        m_treeScrollRevoker.revoke();
        uint32_t index;
        if (TreeOverlay().Children().IndexOf(box, index)) TreeOverlay().Children().RemoveAt(index);
        if (finish && m_renameIsNew) AfterNewItem(m_renamePath);
        m_renameIsNew = false;
    }

    void MainWindow::AfterNewItem(fs::path const& path)
    {
        std::error_code ec;
        if (fs::is_directory(path, ec)) ExpandFolder(path);
        else if (IsEditableText(path)) OpenFile(path);
    }

    // 回傳錯誤訊息，空字串代表成功（result 為新路徑）
    std::wstring MainWindow::RenameTo(fs::path const& path, std::wstring name, bool isNew, fs::path& result)
    {
        result = path;
        if (auto err = ValidateName(name); !err.empty()) return err;
        std::error_code ec;
        bool isDir = fs::is_directory(path, ec);
        if (isNew && !isDir && fs::path(name).extension().empty()) name += L".md";
        if (name == path.filename().wstring()) return {};
        auto target = path.parent_path() / name;
        if (!SamePath(target, path) && fs::exists(target, ec)) return L"已有同名的檔案或資料夾";

        auto oldNode = FindNodeByPath(path);
        bool wasExpanded = oldNode && oldNode.IsExpanded();
        if (!MoveFileExW(path.c_str(), target.c_str(), 0))
            return L"無法重新命名：" + std::wstring(hresult_error(HRESULT_FROM_WIN32(GetLastError())).message());

        OnPathMoved(path, target);
        SyncTree();
        if (wasExpanded) ExpandFolder(target);
        RevealAndSelect(target);
        ShowStatus(L"已重新命名為 " + name);
        result = target;
        return {};
    }

    fire_and_forget MainWindow::DeleteItem(fs::path path)
    {
        auto strong = get_strong();
        if (m_dialogOpen) co_return;

        std::error_code ec;
        bool isDir = fs::is_directory(path, ec);
        auto name = path.filename().wstring();
        bool affectsCurrent = !m_currentFile.empty() && (SamePath(m_currentFile, path) || IsUnder(m_currentFile, path));

        std::wstring text = L"要將「" + name + L"」" + (isDir ? L"（含資料夾內所有內容）" : L"") + L"移到資源回收筒嗎？";
        if (affectsCurrent && m_dirty)
        {
            text += L"\n\n「" + m_currentFile.filename().wstring() + L"」有未儲存的變更，刪除後將會遺失。";
        }

        ContentDialog dialog;
        dialog.XamlRoot(Content().XamlRoot());
        dialog.Title(box_value(isDir ? L"刪除資料夾" : L"刪除檔案"));
        dialog.Content(box_value(text));
        dialog.PrimaryButtonText(L"刪除");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Close);

        m_dialogOpen = true;
        auto result = co_await dialog.ShowAsync();
        m_dialogOpen = false;
        if (result != ContentDialogResult::Primary) co_return;

        // SHFileOperation 需要以兩個 \0 結尾的路徑清單
        std::wstring from = path.wstring();
        from.push_back(L'\0');
        SHFILEOPSTRUCTW op{};
        op.hwnd = WindowHandle();
        op.wFunc = FO_DELETE;
        op.pFrom = from.c_str();
        op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
        int rc = SHFileOperationW(&op);
        if (rc != 0 || op.fAnyOperationsAborted || fs::exists(path, ec))
        {
            ShowStatus(L"無法刪除「" + name + L"」（可能正在被其他程式使用）");
            co_return;
        }

        if (affectsCurrent) CloseCurrentFile();
        SyncTree();
        ShowStatus(L"已移到資源回收筒：" + name);
    }

    bool MainWindow::MoveItem(fs::path const& source, fs::path const& targetFolder)
    {
        auto target = targetFolder / source.filename();
        if (SamePath(target, source)) return false;
        std::error_code ec;
        if (fs::exists(target, ec))
        {
            ShowStatus(L"「" + DisplayName(targetFolder) + L"」已有同名項目：" + source.filename().wstring());
            return false;
        }
        if (!MoveFileExW(source.c_str(), target.c_str(), MOVEFILE_COPY_ALLOWED))
        {
            ShowStatus(L"無法移動：" + std::wstring(hresult_error(HRESULT_FROM_WIN32(GetLastError())).message()));
            return false;
        }
        OnPathMoved(source, target);
        SyncTree();
        RevealAndSelect(target);
        ShowStatus(L"已移動到 " + DisplayName(targetFolder) + L"：" + source.filename().wstring());
        return true;
    }

    // 檔案或資料夾被改名／搬移後，若目前開啟的檔案在其中，跟著更新路徑
    void MainWindow::OnPathMoved(fs::path const& from, fs::path const& to)
    {
        m_embedCache.clear();
        if (m_currentFile.empty()) return;
        if (SamePath(m_currentFile, from)) m_currentFile = to;
        else if (IsUnder(m_currentFile, from)) m_currentFile = to / m_currentFile.lexically_relative(from);
        else return;

        EditorTitle().Text(m_currentFile.filename().wstring());
        UpdateTitle();
        MapDocumentFolder();
        UpdatePreview();
    }

    void MainWindow::CloseCurrentFile()
    {
        m_currentFile.clear();   // 先清除，OnEditorTextChanged 才不會把清空當成編輯
        m_fileTime.reset();
        m_fileMissing = false;
        m_savedText.clear();
        Editor().Text(L"");
        Editor().IsReadOnly(true);
        SaveButton().IsEnabled(false);
        EditorTitle().Text(L"");
        SetDirty(false);
        UpdateTitle();
        MapDocumentFolder();
        UpdatePreview(true);
    }

    // ----- 拖曳搬移 -----
    // 使用 Copy 作為接受的操作：TreeViewItem 遇到 Move 會自行搬動節點，我們要先搬檔案再依磁碟更新樹。

    void MainWindow::OnTreeDragItemsStarting(TreeView const&, TreeViewDragItemsStartingEventArgs const& args)
    {
        m_dragSource.clear();
        auto items = args.Items();
        auto node = items.Size() == 1 ? items.GetAt(0).try_as<TreeViewNode>() : nullptr;
        auto info = node ? FindNode(node) : nullptr;
        if (!info)
        {
            args.Cancel(true);
            return;
        }
        m_dragSource = info->path;
        args.Data().SetText(info->path.wstring());
        args.Data().RequestedOperation(Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy);
    }

    void MainWindow::OnTreeDragItemsCompleted(TreeView const&, TreeViewDragItemsCompletedEventArgs const&)
    {
        m_dragSource.clear();
    }

    // 拖曳事件的 OriginalSource 不一定在 TreeViewItem 內，改以指標座標命中測試找出下方的項目
    std::optional<fs::path> MainWindow::DropTargetFolder(DragEventArgs const& e)
    {
        if (m_dragSource.empty() || m_rootFolder.empty()) return std::nullopt;
        TreeViewNode node{ nullptr };
        for (auto const& element : Media::VisualTreeHelper::FindElementsInHostCoordinates(e.GetPosition(nullptr), FolderTree()))
        {
            if (auto item = element.try_as<TreeViewItem>())
            {
                node = FolderTree().NodeFromContainer(item);
                break;
            }
        }
        auto info = node ? FindNode(node) : nullptr;
        fs::path folder = !info ? m_rootFolder : (info->isDirectory ? info->path : info->path.parent_path());
        if (SamePath(folder, m_dragSource.parent_path()) || SamePath(folder, m_dragSource) || IsUnder(folder, m_dragSource))
        {
            return std::nullopt;
        }
        return folder;
    }

    void MainWindow::OnTreeDragOver(IInspectable const&, DragEventArgs const& e)
    {
        if (m_dragSource.empty()) return;
        using Windows::ApplicationModel::DataTransfer::DataPackageOperation;
        if (auto folder = DropTargetFolder(e))
        {
            e.AcceptedOperation(DataPackageOperation::Copy);
            auto ui = e.DragUIOverride();
            ui.Caption(L"移動到 " + DisplayName(*folder));
            ui.IsCaptionVisible(true);
            ui.IsGlyphVisible(false);
        }
        else
        {
            e.AcceptedOperation(DataPackageOperation::None);
        }
        e.Handled(true);
    }

    void MainWindow::OnTreeDrop(IInspectable const&, DragEventArgs const& e)
    {
        if (m_dragSource.empty()) return;
        e.Handled(true);
        auto folder = DropTargetFolder(e);
        auto source = m_dragSource;
        m_dragSource.clear();
        if (!folder) return;
        // 拖放進行中不要改動樹狀檢視，等拖放結束再搬移
        m_dispatcher.TryEnqueue([weak = get_weak(), source, target = *folder]
        {
            if (auto self = weak.get()) self->MoveItem(source, target);
        });
    }

    // ----- 變更監看 -----

    void MainWindow::StartWatcher()
    {
        m_watcher.Stop();
        auto weak = get_weak();
        auto dispatcher = m_dispatcher;
        m_watcher.Start(m_rootFolder, [weak, dispatcher](std::vector<std::wstring> const& changed)
        {
            bool relevant = changed.empty() ||
                std::any_of(changed.begin(), changed.end(), [](std::wstring const& p) { return !IsHiddenRelative(p); });
            if (!relevant) return;
            dispatcher.TryEnqueue([weak]
            {
                if (auto self = weak.get())
                {
                    self->m_watchTimer.Stop();
                    self->m_watchTimer.Start();
                }
            });
        });
    }

    void MainWindow::OnFolderChanged()
    {
        SyncTree();
        m_embedCache.clear();
        CheckCurrentFileChanged();
    }

    fire_and_forget MainWindow::CheckCurrentFileChanged()
    {
        auto strong = get_strong();
        if (m_currentFile.empty()) co_return;
        if (m_dialogOpen)
        {
            m_watchTimer.Start();   // 對話框關閉後再檢查
            co_return;
        }

        auto path = m_currentFile;
        auto name = path.filename().wstring();
        std::error_code ec;
        if (!fs::exists(path, ec))
        {
            if (!m_fileMissing)
            {
                m_fileMissing = true;
                m_fileTime.reset();
                m_savedText.clear();
                SetDirty(Editor().Text() != m_savedText);
                ShowStatus(L"「" + name + L"」已被外部刪除或移走，儲存即可重新建立");
            }
            co_return;
        }

        auto time = WriteTime(path);
        if (!m_fileMissing && time == m_fileTime) co_return;

        auto result = TextFile::Load(path);
        if (!result.ok) co_return;   // 可能正在寫入，下一次通知再檢查
        if (NormalizeNewlines(result.text) == NormalizeNewlines(m_savedText))
        {
            m_fileTime = time;
            m_fileMissing = false;
            co_return;
        }

        bool reload = !m_dirty;
        if (!reload)
        {
            ContentDialog dialog;
            dialog.XamlRoot(Content().XamlRoot());
            dialog.Title(box_value(L"檔案已在外部修改"));
            dialog.Content(box_value(L"「" + name + L"」已被其他程式修改，但你有未儲存的變更。\n要重新載入磁碟上的版本，還是保留你目前的版本？"));
            dialog.PrimaryButtonText(L"重新載入");
            dialog.CloseButtonText(L"保留我的版本");
            dialog.DefaultButton(ContentDialogButton::Close);

            m_dialogOpen = true;
            auto choice = co_await dialog.ShowAsync();
            m_dialogOpen = false;
            if (path != m_currentFile) co_return;   // 對話框期間已切換檔案
            reload = choice == ContentDialogResult::Primary;

            auto latest = TextFile::Load(path);   // 對話框期間可能又被修改
            if (latest.ok) result = std::move(latest);
        }

        if (reload)
        {
            int caret = Editor().SelectionStart();
            double offset = m_editorScroller ? m_editorScroller.VerticalOffset() : 0;
            Editor().Text(result.text);
            m_savedText = Editor().Text();
            m_format = result.format;
            m_fileTime = WriteTime(path);
            m_fileMissing = false;
            SetDirty(false);
            Editor().SelectionStart(std::min(caret, static_cast<int>(m_savedText.size())));
            if (m_editorScroller)
            {
                m_dispatcher.TryEnqueue([weak = get_weak(), offset]
                {
                    if (auto self = weak.get(); self && self->m_editorScroller)
                        self->m_editorScroller.ChangeView(nullptr, IReference<double>(offset), nullptr, true);
                });
            }
            UpdatePreview();
            ShowStatus(L"已重新載入（外部修改）：" + name);
        }
        else
        {
            // 以磁碟內容為比較基準，讓「未儲存」標記反映與磁碟的差異；下次存檔會覆蓋外部修改
            m_savedText = result.text;
            m_fileTime = WriteTime(path);
            m_fileMissing = false;
            SetDirty(std::wstring_view(Editor().Text()) != m_savedText);
            ShowStatus(L"已保留目前版本，存檔時會覆蓋外部修改");
        }
    }

    // ======================================================================
    // 編輯器
    // ======================================================================

    fire_and_forget MainWindow::OpenFile(fs::path path)
    {
        auto strong = get_strong();
        if (path == m_currentFile) co_return;
        if (!co_await ConfirmDiscardChangesAsync()) co_return;

        auto result = TextFile::Load(path);
        if (!result.ok)
        {
            ShowStatus(L"無法開啟 " + path.filename().wstring() + L"：" + result.error);
            co_return;
        }

        m_currentFile = path;   // 先設定，OnEditorTextChanged 才會比對內容
        Editor().Text(result.text);
        m_savedText = Editor().Text();
        m_format = result.format;
        m_fileTime = WriteTime(path);
        m_fileMissing = false;
        Editor().IsReadOnly(false);
        SaveButton().IsEnabled(true);
        EditorTitle().Text(path.filename().wstring());
        SetDirty(false);
        UpdateTitle();   // SetDirty 狀態沒變時不會更新標題
        ShowStatus(path.wstring());
        m_embedCache.clear();
        MapDocumentFolder();
        UpdatePreview(true);
        if (m_viewMode != 2) Editor().Focus(FocusState::Programmatic);
    }

    IAsyncOperation<bool> MainWindow::ConfirmDiscardChangesAsync()
    {
        auto strong = get_strong();
        if (!m_dirty) co_return true;
        if (m_dialogOpen) co_return false;

        ContentDialog dialog;
        dialog.XamlRoot(Content().XamlRoot());
        dialog.Title(box_value(L"尚未儲存"));
        dialog.Content(box_value(L"「" + m_currentFile.filename().wstring() + L"」有未儲存的變更，要先儲存嗎？"));
        dialog.PrimaryButtonText(L"儲存");
        dialog.SecondaryButtonText(L"不儲存");
        dialog.CloseButtonText(L"取消");
        dialog.DefaultButton(ContentDialogButton::Primary);

        m_dialogOpen = true;
        auto result = co_await dialog.ShowAsync();
        m_dialogOpen = false;

        if (result == ContentDialogResult::Primary) co_return SaveCurrentFile();
        co_return result == ContentDialogResult::Secondary;
    }

    fire_and_forget MainWindow::HandleCloseRequest()
    {
        auto strong = get_strong();
        if (co_await ConfirmDiscardChangesAsync())
        {
            m_forceClose = true;
            Close();
        }
    }

    bool MainWindow::SaveCurrentFile()
    {
        if (m_currentFile.empty()) return false;
        auto text = Editor().Text();
        std::wstring error;
        if (!TextFile::Save(m_currentFile, text, m_format, error))
        {
            ShowStatus(L"儲存失敗：" + error);
            return false;
        }
        m_savedText = text;
        m_fileTime = WriteTime(m_currentFile);
        m_fileMissing = false;
        SetDirty(false);

        SYSTEMTIME st;
        GetLocalTime(&st);
        wchar_t time[16];
        swprintf_s(time, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
        ShowStatus(L"已儲存 " + m_currentFile.filename().wstring() + L"（" + time + L"）");
        return true;
    }

    void MainWindow::OnEditorTextChanged(IInspectable const&, TextChangedEventArgs const&)
    {
        if (m_currentFile.empty()) return;
        // TextChanged 是非同步觸發的，直接比對內容判斷是否有變更最可靠
        SetDirty(Editor().Text() != m_savedText);
        SchedulePreviewUpdate();
    }

    void MainWindow::OnEditorLoaded(IInspectable const&, RoutedEventArgs const&)
    {
        if (m_editorScroller) return;
        m_editorScroller = FindDescendant<ScrollViewer>(Editor());
        if (m_editorScroller)
        {
            m_editorScroller.ViewChanged([weak = get_weak()](auto&&, auto&&)
            {
                if (auto self = weak.get()) self->SyncPreviewScroll();
            });
        }
    }

    // ======================================================================
    // 預覽
    // ======================================================================

    fire_and_forget MainWindow::InitializePreview()
    {
        auto strong = get_strong();
        auto showError = [this](std::wstring const& text)
        {
            m_previewFailed = true;
            PreviewMessage().Text(text);
            PreviewMessage().Visibility(Visibility::Visible);
            Preview().Visibility(Visibility::Collapsed);
        };

        auto previewFolder = ExecutableFolder() / L"Preview";
        std::error_code ec;
        if (!fs::exists(previewFolder / L"index.html", ec))
        {
            showError(L"找不到預覽頁面：" + (previewFolder / L"index.html").wstring());
            co_return;
        }

        UseLocalWebView2DataFolder();

        try
        {
            co_await Preview().EnsureCoreWebView2Async();
        }
        catch (hresult_error const& e)
        {
            showError(L"無法啟動預覽，請確認已安裝 Microsoft Edge WebView2 Runtime。\n" + std::wstring(e.message()));
            co_return;
        }

        using namespace winrt::Microsoft::Web::WebView2::Core;
        auto core = Preview().CoreWebView2();
        auto settings = core.Settings();
        settings.IsStatusBarEnabled(false);
        settings.AreBrowserAcceleratorKeysEnabled(false);   // 不要 F5 重新整理、Ctrl+P 列印等瀏覽器快捷鍵
        settings.IsGeneralAutofillEnabled(false);
        settings.IsPasswordAutosaveEnabled(false);
#ifndef _DEBUG
        settings.AreDevToolsEnabled(false);
#endif

        core.SetVirtualHostNameToFolderMapping(PreviewHostName, previewFolder.wstring(), CoreWebView2HostResourceAccessKind::Allow);

        auto weak = get_weak();
        core.WebMessageReceived([weak](auto&&, CoreWebView2WebMessageReceivedEventArgs const& args)
        {
            if (auto self = weak.get()) self->OnPreviewMessage(args.WebMessageAsJson());
        });
        // 預覽頁本身之外的導覽一律攔下來，改由主程式處理（開檔或交給系統瀏覽器）
        core.NavigationStarting([weak](auto&&, CoreWebView2NavigationStartingEventArgs const& args)
        {
            std::wstring uri{ args.Uri() };
            if (uri.starts_with(std::wstring(L"https://") + PreviewHostName + L"/")) return;
            args.Cancel(true);
            if (auto self = weak.get()) self->OnPreviewLink(uri);
        });
        core.NewWindowRequested([weak](auto&&, CoreWebView2NewWindowRequestedEventArgs const& args)
        {
            args.Handled(true);
            if (auto self = weak.get()) self->OnPreviewLink(std::wstring(args.Uri()));
        });

        // 圖片等本機檔案：只提供開啟的資料夾或目前檔案所在資料夾底下的檔案
        core.AddWebResourceRequestedFilter(std::wstring(FilesPrefix) + L"*", CoreWebView2WebResourceContext::All);
        core.WebResourceRequested([weak](auto&&, CoreWebView2WebResourceRequestedEventArgs const& args)
        {
            auto self = weak.get();
            if (!self) return;
            auto env = self->Preview().CoreWebView2().Environment();
            auto notFound = [&] { args.Response(env.CreateWebResourceResponse(nullptr, 404, L"Not Found", L"")); };

            auto file = UrlToFile(std::wstring(args.Request().Uri()));
            std::error_code ec;
            if (!file || !(IsUnder(*file, self->m_rootFolder) || IsUnder(*file, self->m_mappedDocFolder)) || !fs::is_regular_file(*file, ec))
            {
                notFound();
                return;
            }
            com_ptr<IStream> stream;
            if (FAILED(SHCreateStreamOnFileEx(file->c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr, stream.put())))
            {
                notFound();
                return;
            }
            Windows::Storage::Streams::IRandomAccessStream content{ nullptr };
            if (FAILED(CreateRandomAccessStreamOverStream(stream.get(), BSOS_DEFAULT,
                guid_of<Windows::Storage::Streams::IRandomAccessStream>(), put_abi(content))))
            {
                notFound();
                return;
            }
            args.Response(env.CreateWebResourceResponse(content, 200, L"OK",
                L"Content-Type: " + ContentTypeFor(*file) + L"\r\nCache-Control: no-cache"));
        });

        MapDocumentFolder();
        core.Navigate(std::wstring(L"https://") + PreviewHostName + L"/index.html");
    }

    void MainWindow::MapDocumentFolder()
    {
        m_mappedDocFolder = m_currentFile.empty() ? fs::path() : m_currentFile.parent_path();
    }

    std::wstring MainWindow::ToVirtualUrl(fs::path const& file)
    {
        return FileToUrl(file);
    }

    std::optional<fs::path> MainWindow::FindFileUnder(fs::path const& folder, std::wstring const& name)
    {
        if (folder.empty()) return std::nullopt;
        static const std::set<std::wstring> skipped = { L".git", L".vs", L"node_modules", L"packages", L"x64", L"arm64", L"bin", L"obj" };
        constexpr int MaxEntries = 20000;

        auto wanted = Lower(name);
        std::error_code ec;
        fs::recursive_directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
        int visited = 0;
        for (fs::recursive_directory_iterator end; !ec && it != end && visited < MaxEntries; it.increment(ec), ++visited)
        {
            std::error_code dirEc;
            if (it->is_directory(dirEc))
            {
                if (skipped.contains(Lower(it->path().filename().wstring()))) it.disable_recursion_pending();
                continue;
            }
            if (Lower(it->path().filename().wstring()) == wanted) return it->path();
        }
        return std::nullopt;
    }

    // Obsidian 的 ![[檔名]]：依序找 目前資料夾 → 開啟的資料夾 → 目前資料夾底下 → 開啟的資料夾底下
    std::wstring MainWindow::ResolveEmbed(std::wstring const& name)
    {
        if (auto it = m_embedCache.find(name); it != m_embedCache.end()) return it->second;

        std::wstring url;
        fs::path relative(name);
        std::error_code ec;
        std::optional<fs::path> found;
        for (auto const& base : { m_mappedDocFolder, m_rootFolder })
        {
            if (!base.empty() && fs::is_regular_file(base / relative, ec))
            {
                found = base / relative;
                break;
            }
        }
        if (!found) found = FindFileUnder(m_mappedDocFolder, relative.filename().wstring());
        if (!found && m_rootFolder != m_mappedDocFolder) found = FindFileUnder(m_rootFolder, relative.filename().wstring());
        if (found) url = ToVirtualUrl(*found);

        m_embedCache[name] = url;
        return url;
    }

    void MainWindow::SchedulePreviewUpdate()
    {
        if (!m_previewTimer || m_viewMode == 0) return;
        m_previewTimer.Stop();
        m_previewTimer.Start();
    }

    void MainWindow::UpdatePreview(bool resetScroll)
    {
        if (!m_previewReady || m_viewMode == 0) return;
        if (m_previewTimer) m_previewTimer.Stop();

        using namespace winrt::Windows::Data::Json;
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"render"));
        msg.SetNamedValue(L"resetScroll", JsonValue::CreateBooleanValue(resetScroll));

        if (m_currentFile.empty())
        {
            msg.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"empty"));
            msg.SetNamedValue(L"text", JsonValue::CreateStringValue(L"從左側資料夾樹點選一個 Markdown 檔案，這裡會顯示預覽。"));
        }
        else
        {
            auto text = ToNewlines(std::wstring(Editor().Text()));
            if (!m_mappedDocFolder.empty())
            {
                msg.SetNamedValue(L"docBase", JsonValue::CreateStringValue(FileToUrl(m_mappedDocFolder) + L"/"));
            }
            if (IsMarkdown(m_currentFile))
            {
                msg.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"markdown"));
                JsonObject embeds;
                for (auto const& name : FindEmbeds(text))
                {
                    auto url = ResolveEmbed(name);
                    if (!url.empty()) embeds.SetNamedValue(name, JsonValue::CreateStringValue(url));
                }
                msg.SetNamedValue(L"embeds", embeds);
            }
            else
            {
                // 其他文字檔：以副檔名當語言做語法上色
                auto ext = Lower(m_currentFile.extension().wstring());
                if (!ext.empty()) ext.erase(0, 1);
                msg.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"code"));
                msg.SetNamedValue(L"lang", JsonValue::CreateStringValue(ext));
            }
            msg.SetNamedValue(L"text", JsonValue::CreateStringValue(text));
        }

        Preview().CoreWebView2().PostWebMessageAsJson(msg.Stringify());
        if (!resetScroll) SyncPreviewScroll();
    }

    void MainWindow::SyncPreviewScroll()
    {
        if (!m_previewReady || m_viewMode != 1 || !m_editorScroller) return;
        double scrollable = m_editorScroller.ScrollableHeight();
        double ratio = scrollable > 0 ? m_editorScroller.VerticalOffset() / scrollable : 0;
        wchar_t json[64];
        swprintf_s(json, L"{\"type\":\"scroll\",\"ratio\":%.4f}", ratio);
        Preview().CoreWebView2().PostWebMessageAsJson(json);
    }

    void MainWindow::OnPreviewMessage(hstring const& json)
    {
        using namespace winrt::Windows::Data::Json;
        JsonObject msg{ nullptr };
        if (!JsonObject::TryParse(json, msg)) return;
        auto type = msg.GetNamedString(L"type", L"");
        if (type == L"ready")
        {
            m_previewReady = true;
            UpdatePreview(true);
        }
        else if (type == L"link")
        {
            OnPreviewLink(std::wstring(msg.GetNamedString(L"href", L"")));
        }
        else if (type == L"key")
        {
            auto key = msg.GetNamedString(L"key", L"");
            if (key == L"s") SaveCurrentFile();
            else if (key == L"1" || key == L"2" || key == L"3") ApplyViewMode(key[0] - L'1');
        }
    }

    void MainWindow::OnPreviewLink(std::wstring const& url)
    {
        if (url.empty()) return;

        // 指向本機檔案的連結：.md 等文字檔在編輯器開啟，其他檔案交給系統預設程式
        if (auto file = UrlToFile(url))
        {
            std::error_code ec;
            if (!fs::exists(*file, ec))
            {
                ShowStatus(L"找不到連結的檔案：" + file->wstring());
            }
            else if (fs::is_directory(*file, ec))
            {
                ShowStatus(L"連結指向資料夾：" + file->wstring());
            }
            else if (IsEditableText(*file))
            {
                OpenFile(*file);
            }
            else
            {
                ShellExecuteW(WindowHandle(), L"open", file->c_str(), nullptr, file->parent_path().c_str(), SW_SHOWNORMAL);
            }
            return;
        }

        auto lower = Lower(url);
        if (lower.starts_with(L"http://") || lower.starts_with(L"https://") || lower.starts_with(L"mailto:"))
        {
            try
            {
                Windows::System::Launcher::LaunchUriAsync(Uri(url));
                ShowStatus(L"已在瀏覽器開啟：" + url);
            }
            catch (hresult_error const&)
            {
                ShowStatus(L"無法開啟連結：" + url);
            }
        }
        else
        {
            ShowStatus(L"不支援的連結：" + url);
        }
    }

    void MainWindow::OnViewModeClick(IInspectable const& sender, RoutedEventArgs const&)
    {
        auto tag = sender.as<FrameworkElement>().Tag();
        ApplyViewMode(std::stoi(std::wstring(unbox_value<hstring>(tag))));
    }

    void MainWindow::ApplyViewMode(int mode)
    {
        mode = std::clamp(mode, 0, 2);
        bool wasHidden = m_viewMode == 0;
        m_viewMode = mode;

        ModeEditButton().IsChecked(mode == 0);
        ModeSplitButton().IsChecked(mode == 1);
        ModePreviewButton().IsChecked(mode == 2);

        Editor().Visibility(mode == 2 ? Visibility::Collapsed : Visibility::Visible);
        PreviewSplitter().Visibility(mode == 1 ? Visibility::Visible : Visibility::Collapsed);
        PreviewHost().Visibility(mode == 0 ? Visibility::Collapsed : Visibility::Visible);
        PreviewSplitterColumn().Width(GridLengthHelper::FromPixels(mode == 1 ? PreviewSplitterWidth : 0));

        if (mode == 0)
        {
            EditorColumn().Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
            PreviewColumn().Width(GridLengthHelper::FromPixels(0));
        }
        else if (mode == 2)
        {
            EditorColumn().Width(GridLengthHelper::FromPixels(0));
            PreviewColumn().Width(GridLengthHelper::FromValueAndType(1, GridUnitType::Star));
        }
        else
        {
            ApplyPreviewRatio();
        }

        if (mode != 0 && wasHidden) UpdatePreview();
        else if (mode == 1) SyncPreviewScroll();
    }

    void MainWindow::ApplyPreviewRatio()
    {
        if (m_viewMode != 1) return;
        m_previewRatio = std::clamp(m_previewRatio, 0.1, 0.9);
        EditorColumn().Width(GridLengthHelper::FromValueAndType(m_previewRatio, GridUnitType::Star));
        PreviewColumn().Width(GridLengthHelper::FromValueAndType(1 - m_previewRatio, GridUnitType::Star));
    }

    void MainWindow::SetDirty(bool dirty)
    {
        if (m_dirty == dirty) return;
        m_dirty = dirty;
        DirtyMark().Visibility(dirty ? Visibility::Visible : Visibility::Collapsed);
        UpdateTitle();
    }

    void MainWindow::UpdateTitle()
    {
        std::wstring title = L"Markdown Shell";
        if (!m_currentFile.empty())
        {
            title = (m_dirty ? L"● " : L"") + m_currentFile.filename().wstring() + L" — " + title;
        }
        Title(title);
        AppTitleText().Text(title);
    }

    void MainWindow::ShowStatus(std::wstring const& text)
    {
        StatusText().Text(text);
    }

    // ======================================================================
    // 分隔條拖曳
    // ======================================================================

    // 拖曳時由 MainGrid 擷取指標：分隔條只有 5px 寬，指標很快就會移到編輯器或樹狀檢視上，
    // 因此 PointerMoved / PointerReleased 註冊在 MainGrid（含已處理的事件）。
    void MainWindow::SetupSplitters()
    {
        auto grid = MainGrid();
        grid.AddHandler(UIElement::PointerMovedEvent(),
            box_value(PointerEventHandler{ this, &MainWindow::OnSplitterPointerMoved }), true);
        grid.AddHandler(UIElement::PointerReleasedEvent(),
            box_value(PointerEventHandler{ this, &MainWindow::OnSplitterPointerReleased }), true);
        grid.AddHandler(UIElement::PointerCaptureLostEvent(),
            box_value(PointerEventHandler{ this, &MainWindow::OnSplitterCaptureLost }), true);
    }

    void MainWindow::OnSplitterPointerPressed(IInspectable const& sender, PointerRoutedEventArgs const& e)
    {
        auto bar = sender.as<MarkdownShell::SplitterBar>();
        m_dragVertical = bar.IsVertical();
        m_dragTarget = bar == PreviewSplitter() ? DragTarget::Preview : (m_dragVertical ? DragTarget::Tree : DragTarget::Shell);
        auto pt = e.GetCurrentPoint(MainGrid()).Position();
        m_dragStart = m_dragVertical ? pt.X : pt.Y;
        switch (m_dragTarget)
        {
        case DragTarget::Tree: m_dragOrigin = TreeColumn().ActualWidth(); break;
        case DragTarget::Shell: m_dragOrigin = ShellRow().ActualHeight(); break;
        case DragTarget::Preview: m_dragOrigin = Editor().ActualWidth(); break;
        }
        m_dragging = true;
        MainGrid().CapturePointer(e.Pointer());
        e.Handled(true);
    }

    void MainWindow::OnSplitterPointerMoved(IInspectable const&, PointerRoutedEventArgs const& e)
    {
        if (!m_dragging) return;
        auto pt = e.GetCurrentPoint(MainGrid()).Position();
        if (m_dragTarget == DragTarget::Preview)
        {
            double total = EditorArea().ActualWidth() - PreviewSplitterWidth;
            if (total > 2 * MinPreviewPane)
            {
                double width = std::clamp(m_dragOrigin + (pt.X - m_dragStart), MinPreviewPane, total - MinPreviewPane);
                m_previewRatio = width / total;
                ApplyPreviewRatio();
            }
        }
        else if (m_dragVertical)
        {
            double maxWidth = std::max(MinTreeWidth, MainGrid().ActualWidth() - MinEditorWidth);
            double width = std::clamp(m_dragOrigin + (pt.X - m_dragStart), MinTreeWidth, maxWidth);
            TreeColumn().Width(GridLengthHelper::FromPixels(width));
        }
        else
        {
            double maxHeight = std::max(MinShellHeight, RightGrid().ActualHeight() - MinEditorHeight);
            double height = std::clamp(m_dragOrigin - (pt.Y - m_dragStart), MinShellHeight, maxHeight);
            ShellRow().Height(GridLengthHelper::FromPixels(height));
        }
        e.Handled(true);
    }

    void MainWindow::OnSplitterPointerReleased(IInspectable const&, PointerRoutedEventArgs const& e)
    {
        if (!m_dragging) return;
        m_dragging = false;
        MainGrid().ReleasePointerCapture(e.Pointer());
        e.Handled(true);
    }

    void MainWindow::OnSplitterCaptureLost(IInspectable const&, PointerRoutedEventArgs const&)
    {
        m_dragging = false;
    }

    // ======================================================================
    // 終端機（ConPTY + xterm.js）
    // ======================================================================

    fire_and_forget MainWindow::InitializeTerminal()
    {
        auto strong = get_strong();
        auto showError = [this](std::wstring const& text)
        {
            TerminalMessage().Text(text);
            TerminalMessage().Visibility(Visibility::Visible);
            TerminalView().Visibility(Visibility::Collapsed);
        };

        auto folder = ExecutableFolder() / L"Terminal";
        std::error_code ec;
        if (!fs::exists(folder / L"index.html", ec))
        {
            showError(L"找不到終端機頁面：" + (folder / L"index.html").wstring());
            co_return;
        }

        UseLocalWebView2DataFolder();
        try
        {
            co_await TerminalView().EnsureCoreWebView2Async();
        }
        catch (hresult_error const& e)
        {
            showError(L"無法啟動終端機，請確認已安裝 Microsoft Edge WebView2 Runtime。\n" + std::wstring(e.message()));
            co_return;
        }

        using namespace winrt::Microsoft::Web::WebView2::Core;
        auto core = TerminalView().CoreWebView2();
        auto settings = core.Settings();
        settings.IsStatusBarEnabled(false);
        settings.AreBrowserAcceleratorKeysEnabled(false);   // F5、Ctrl+F、Ctrl+P 等都交給終端機
        settings.AreDefaultContextMenusEnabled(false);      // 右鍵由頁面處理（複製／貼上）
        settings.IsZoomControlEnabled(false);
        settings.IsGeneralAutofillEnabled(false);
        settings.IsPasswordAutosaveEnabled(false);
#ifndef _DEBUG
        settings.AreDevToolsEnabled(false);
#endif
        core.SetVirtualHostNameToFolderMapping(TerminalHostName, folder.wstring(), CoreWebView2HostResourceAccessKind::Allow);

        auto weak = get_weak();
        core.WebMessageReceived([weak](auto&&, CoreWebView2WebMessageReceivedEventArgs const& args)
        {
            if (auto self = weak.get()) self->OnTerminalMessage(args.WebMessageAsJson());
        });
        auto openExternal = [weak](std::wstring const& uri)
        {
            auto self = weak.get();
            if (self && IsWebUrl(uri)) ShellExecuteW(self->WindowHandle(), L"open", uri.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        };
        core.NavigationStarting([openExternal](auto&&, CoreWebView2NavigationStartingEventArgs const& args)
        {
            std::wstring uri{ args.Uri() };
            if (uri.starts_with(std::wstring(L"https://") + TerminalHostName + L"/")) return;
            args.Cancel(true);
            openExternal(uri);
        });
        core.NewWindowRequested([openExternal](auto&&, CoreWebView2NewWindowRequestedEventArgs const& args)
        {
            args.Handled(true);
            openExternal(std::wstring(args.Uri()));
        });
        // 頁面行程當掉時重新載入；shell 還在執行，載入後只會重新同步大小
        core.ProcessFailed([weak](auto&&, CoreWebView2ProcessFailedEventArgs const&)
        {
            if (auto self = weak.get())
            {
                self->m_terminalReady = false;
                if (auto c = self->TerminalView().CoreWebView2()) c.Reload();
            }
        });

        core.Navigate(std::wstring(L"https://") + TerminalHostName + L"/index.html");
    }

    void MainWindow::PostTerminal(hstring const& json)
    {
        if (auto core = TerminalView().CoreWebView2()) core.PostWebMessageAsJson(json);
    }

    void MainWindow::PostTerminalText(std::wstring const& type, std::wstring const& text)
    {
        using namespace winrt::Windows::Data::Json;
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(type));
        msg.SetNamedValue(L"data", JsonValue::CreateStringValue(text));
        PostTerminal(msg.Stringify());
    }

    void MainWindow::SendTerminalConfig()
    {
        using namespace winrt::Windows::Data::Json;
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"config"));
        msg.SetNamedValue(L"fontFamily", JsonValue::CreateStringValue(m_settings.terminalFontFamily));
        msg.SetNamedValue(L"fontSize", JsonValue::CreateNumberValue(m_settings.terminalFontSize));
        msg.SetNamedValue(L"theme", JsonValue::CreateStringValue(m_settings.terminalTheme));
        msg.SetNamedValue(L"colors", JsonValue::CreateStringValue(m_settings.terminalColors));
        PostTerminal(msg.Stringify());
    }

    void MainWindow::OnTerminalMessage(hstring const& json)
    {
        using namespace winrt::Windows::Data::Json;
        JsonObject msg{ nullptr };
        if (!JsonObject::TryParse(json, msg)) return;
        auto type = msg.GetNamedString(L"type", L"");
        auto size = [&](wchar_t const* name, short fallback)
        {
            return static_cast<short>(std::clamp(msg.GetNamedNumber(name, fallback), 1.0, 2000.0));
        };

        if (type == L"input")
        {
            std::wstring data{ msg.GetNamedString(L"data", L"") };
            if (m_shellExited)
            {
                if (data.find(L'\r') != std::wstring::npos) RestartShell();
                return;
            }
            m_shell.Write(data);
        }
        else if (type == L"resize")
        {
            m_termCols = size(L"cols", m_termCols);
            m_termRows = size(L"rows", m_termRows);
            m_shell.Resize(m_termCols, m_termRows);
        }
        else if (type == L"init")
        {
            SendTerminalConfig();
        }
        else if (type == L"ready")
        {
            m_termCols = size(L"cols", m_termCols);
            m_termRows = size(L"rows", m_termRows);
            m_terminalReady = true;
            if (m_shell.IsRunning()) m_shell.Resize(m_termCols, m_termRows);
            else if (!m_shellExited) StartShell();
        }
        else if (type == L"copy")
        {
            Windows::ApplicationModel::DataTransfer::DataPackage package;
            package.SetText(msg.GetNamedString(L"text", L""));
            Windows::ApplicationModel::DataTransfer::Clipboard::SetContent(package);
        }
        else if (type == L"paste")
        {
            PasteToTerminal();
        }
        else if (type == L"link")
        {
            std::wstring url{ msg.GetNamedString(L"url", L"") };
            if (IsWebUrl(url)) ShellExecuteW(WindowHandle(), L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        }
        else if (type == L"key")
        {
            auto key = msg.GetNamedString(L"key", L"");
            if (key == L"1" || key == L"2" || key == L"3") ApplyViewMode(key[0] - L'1');
        }
    }

    fire_and_forget MainWindow::PasteToTerminal()
    {
        auto strong = get_strong();
        using namespace winrt::Windows::ApplicationModel::DataTransfer;
        hstring text;
        try
        {
            auto content = Clipboard::GetContent();
            if (!content.Contains(StandardDataFormats::Text())) co_return;
            text = co_await content.GetTextAsync();
        }
        catch (hresult_error const&)
        {
            co_return;   // 剪貼簿被其他程式佔用
        }
        // 交給 xterm.js 處理：會轉換換行，並在 shell 支援時加上 bracketed paste 標記
        if (!text.empty()) PostTerminalText(L"paste", std::wstring(text));
    }

    void MainWindow::StartShell()
    {
        auto weak = get_weak();
        PseudoTerminal::Callbacks callbacks;
        callbacks.output = [weak](std::wstring text)
        {
            if (auto self = weak.get()) self->QueueShellOutput(std::move(text));
        };
        callbacks.exited = [weak](DWORD code)
        {
            if (auto self = weak.get())
            {
                self->m_dispatcher.TryEnqueue([weak, code]
                {
                    if (auto s = weak.get()) s->OnShellExited(code);
                });
            }
        };

        std::wstring startDir = m_rootFolder.wstring();
        if (startDir.empty())
        {
            wil::unique_cotaskmem_string profile;
            if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Profile, 0, nullptr, &profile))) startDir = profile.get();
        }

        m_shellExited = false;
        std::wstring error;
        if (m_shell.Start(startDir, m_termCols, m_termRows, std::move(callbacks), error))
        {
            ShellTitle().Text(m_shell.ShellName());
        }
        else
        {
            m_shellExited = true;
            PostTerminalText(L"output", L"\x1b[31m" + error + L"\x1b[0m\r\n\x1b[90m[按 Enter 重試]\x1b[0m\r\n");
        }
    }

    void MainWindow::RestartShell()
    {
        m_shell.Stop();
        {
            std::lock_guard lock(m_pendingLock);
            m_pendingOutput.clear();   // 舊 shell 殘留的輸出不要出現在新畫面上
        }
        PostTerminal(L"{\"type\":\"reset\"}");
        StartShell();
        FocusTerminal();
    }

    void MainWindow::OnShellExited(DWORD code)
    {
        if (m_shellExited) return;
        m_shell.Stop();
        FlushShellOutput();
        m_shellExited = true;
        PostTerminalText(L"output", L"\r\n\x1b[90m[" + m_shell.ShellName() + L" 已結束（代碼 " + std::to_wstring(code) +
            L"），按 Enter 重新啟動]\x1b[0m\r\n");
    }

    // 在讀取執行緒上呼叫：累積輸出，一次只排一個 UI 更新，避免大量輸出時塞爆訊息佇列
    void MainWindow::QueueShellOutput(std::wstring text)
    {
        bool schedule = false;
        {
            std::lock_guard lock(m_pendingLock);
            m_pendingOutput += text;
            if (!m_flushScheduled)
            {
                m_flushScheduled = true;
                schedule = true;
            }
        }
        if (schedule)
        {
            m_dispatcher.TryEnqueue([weak = get_weak()]
            {
                if (auto self = weak.get()) self->FlushShellOutput();
            });
        }
    }

    void MainWindow::FlushShellOutput()
    {
        std::wstring text;
        {
            std::lock_guard lock(m_pendingLock);
            text.swap(m_pendingOutput);
            m_flushScheduled = false;
        }
        if (!text.empty()) PostTerminalText(L"output", text);
    }

    void MainWindow::ShellSetLocation(fs::path const& folder)
    {
        // 直接當成使用者輸入送出（不檢查前景是否有程式在執行）
        std::wstring escaped;
        for (wchar_t c : folder.wstring())
        {
            escaped.push_back(c);
            if (c == L'\'' || c == L'\u2018' || c == L'\u2019') escaped.push_back(c);
        }
        m_shell.Write(L"Set-Location -LiteralPath '" + escaped + L"'\r");
    }

    void MainWindow::FocusTerminal()
    {
        TerminalView().Focus(FocusState::Programmatic);
        PostTerminal(L"{\"type\":\"focus\"}");
    }

    void MainWindow::OnShellClearClick(IInspectable const&, RoutedEventArgs const&)
    {
        PostTerminal(L"{\"type\":\"clear\"}");
        TerminalView().Focus(FocusState::Programmatic);
    }

    void MainWindow::OnShellRestartClick(IInspectable const&, RoutedEventArgs const&)
    {
        RestartShell();
    }
}
