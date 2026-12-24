#include "pch.h"
#include "MainWindow.xaml.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
namespace fs = std::filesystem;

namespace winrt::MarkdownShell::implementation
{
    void MainWindow::InitializeComponent()
    {
        MainWindowT::InitializeComponent();
        m_settings = Platform::Settings::Load();
        SetupWindow();
        CreateFeatures();

        ApplySettings(m_settings, false);

        std::error_code ec;
        if (m_settings.restoreLastFolder && !m_settings.lastFolder.empty() && fs::is_directory(m_settings.lastFolder, ec))
        {
            m_fileTree->OpenFolder(m_settings.lastFolder);
        }
        RestoreTabs();
        m_preview->Initialize();
        m_terminal->Initialize();
    }

    // 建立順序有關係：Tabs 要比 Editor 早（Editor 建立時就會回報 ← → 狀態）；
    // Layout 建立時會通知 Preview 目前模式，Preview 會向 Editor 取文件。分頁在全部建立後才開（RestoreTabs）。
    void MainWindow::CreateFeatures()
    {
        auto status = [this](std::wstring const& text) { ShowStatus(text); };

        m_tabs = Features::Tabs::Create({
            .tabView = ContentTabs(), .backButton = BackButton(), .forwardButton = ForwardButton(),
            .documentPanel = EditorArea(), .imagePanel = ImageArea(), .pdfPanel = PdfArea(),
            .webPanel = SiteArea(), .canvasPanel = CanvasArea(), .webButtons = SiteButtons(), .sourceButton = SourceButton(),
            .newTabPanel = NewTabPanel(), .settingsPanel = SettingsHost(),
            .documentHeader = DocumentHeader(), .modeButtons = ModeButtons(), .pageTitle = PageTitle(),
            .closeTabButton = NewTabCloseButton(), .acceleratorHost = RootGrid() }, {
            .activated = [this](int id, bool isSettings) { if (!isSettings) m_editor->SwitchTo(id); },
            .closeRequested = [this](int id, bool isSettings) { CloseTab(id, isSettings); },
            .back = [this] { m_editor->GoBack(); },
            .forward = [this] { m_editor->GoForward(); } });

        m_imageViewer = Features::ImageViewer::Create({ ImageScroller(), ImageView(), ImageInfo(), ImageMessage() }, { .status = status });
        m_pdfViewer = Features::PdfViewer::Create({ PdfView(), PdfMessage() }, { .status = status });
        m_webViewer = Features::WebViewer::Create({ SiteView(), SiteMessage(), SiteReloadButton(), SiteDevToolsButton() }, {
            .status = status,
            .openFile = [this](fs::path const& path, bool newTab) { OpenFile(path, newTab); } });

        CreateCanvasView();
        CreatePreview();

        m_editor = Features::Editor::Create({ Editor(), EditorTitle(), DirtyMark(), SaveButton() }, {
            .status = status,
            .titleChanged = [this](std::wstring const& title)
            {
                Title(title);
                AppTitleText().Text(title);
            },
            .documentChanged = [this](bool resetScroll) { ShowDocument(resetScroll); },
            .textEdited = [this]
            {
                m_preview->Schedule();
                m_canvas->SyncText(m_editor->CurrentFile(), Core::CrToLf(m_editor->Text()));
            },
            .scrolled = [this] { m_preview->SyncScroll(); },
            .infoChanged = [this](int id, fs::path const& file, bool dirty) { m_tabs->SetDocumentInfo(id, file, dirty); },
            .historyChanged = [this](bool canBack, bool canForward) { m_tabs->SetHistory(canBack, canForward); },
            .rootFolder = [this] { return m_fileTree->Root(); },
            .showDocument = [this](int id) { m_tabs->Select(id); } });

        m_layout = Features::Layout::Create({
            .mainGrid = MainGrid(), .rightGrid = RightGrid(), .editorArea = EditorArea(),
            .treeColumn = TreeColumn(), .statusTreeColumn = StatusTreeColumn(), .editorColumn = EditorColumn(),
            .previewSplitterColumn = PreviewSplitterColumn(), .previewColumn = PreviewColumn(), .shellRow = ShellRow(),
            .treePanel = TreePanel(), .treeToggle = TreeToggleButton(),
            .treeSplitter = VerticalSplitter(), .shellSplitter = HorizontalSplitter(), .previewSplitter = PreviewSplitter(),
            .editor = Editor(), .previewHost = PreviewHost(),
            .modeEdit = ModeEditButton(), .modeSplit = ModeSplitButton(), .modePreview = ModePreviewButton() },
            { .viewModeChanged = [this](int mode) { m_preview->SetViewMode(mode); } },
            { m_settings.treeWidth, m_settings.shellHeight,
              m_settings.startupViewMode >= 0 ? m_settings.startupViewMode : m_settings.previewMode, m_settings.previewRatio,
              m_settings.treeCollapsed });

        m_terminal = Features::Terminal::Create({ TerminalView(), TerminalMessage(), ShellTitle(), ShellClearButton(), ShellRestartButton(),
            TerminalDropZone(), TerminalDropText() }, {
            .startFolder = [this] { return m_fileTree->Root(); },
            .setViewMode = [this](int mode) { m_layout->SetViewMode(mode); },
            .shellOptions = [this] { return m_agent->ShellOptions(); },
            .shellStopped = [this] { m_agent->ShellStopped(); } },
            m_settings);

        auto hwnd = [this] { return Microsoft::UI::GetWindowFromWindowId(AppWindow().Id()); };
        m_agent = Features::Agent::Create({ AgentPanel(), AgentDot(), AgentText(), AgentUsage(), AgentButton() }, {
            .runInShell = [this](std::wstring const& command) { return m_terminal->RunCommand(command); },
            .focusShell = [this] { m_terminal->Focus(); },
            .isWindowActive = [hwnd] { return GetForegroundWindow() == hwnd(); },
            .activateWindow = [this, hwnd]
            {
                using namespace winrt::Microsoft::UI::Windowing;
                auto presenter = AppWindow().Presenter().try_as<OverlappedPresenter>();
                if (presenter && presenter.State() == OverlappedPresenterState::Minimized) presenter.Restore();
                Activate();
                SetForegroundWindow(hwnd());
            },
            .window = hwnd,
            .status = status,
            .mcpConfig = [this] { return m_mcp->ConfigFile(); } });

        m_mcp = Features::Mcp::Create({
            .activeFile = [this] { return m_editor->CurrentFile(); },
            .activeText = [this]() -> std::optional<std::wstring>
            {
                if (m_editor->CurrentFile().empty() || m_editor->IsViewOnly()) return std::nullopt;
                m_preview->Flush();   // 先取回預覽中還沒存的編輯
                return Core::CrToLf(m_editor->Text());
            },
            .replaceText = [this](std::wstring const& text)
            {
                m_preview->Flush();
                return m_editor->ReplaceText(text);
            },
            .save = [this]
            {
                m_preview->Flush();
                return m_editor->Save();
            },
            .openFile = [this](fs::path const& path, bool newTab) { OpenFile(path, newTab); },
            .openFiles = [this]
            {
                std::vector<fs::path> files;
                for (int id : m_tabs->DocumentIds())
                {
                    if (auto file = m_editor->FileOf(id); !file.empty()) files.push_back(file);
                }
                return files;
            },
            .status = status });

        m_fileTree = Features::FileTree::Create({
            .tree = FolderTree(), .overlay = TreeOverlay(), .folderTitle = FolderTitle(), .emptyPanel = EmptyFolderPanel(),
            .newFileButton = NewFileButton(), .newCanvasButton = NewCanvasButton(), .newFolderButton = NewFolderButton(),
            .refreshButton = RefreshButton(), .collapseAllButton = CollapseAllButton(),
            .owner = Microsoft::UI::GetWindowFromWindowId(AppWindow().Id()) }, {
            .openFile = [this](fs::path const& path, bool newTab) { OpenFile(path, newTab); },
            .openSource = [this](fs::path const& path)
            {
                OpenFile(path, false);
                m_tabs->ShowSource(m_tabs->ActiveId(), true);
            },
            .status = status,
            .showTree = [this] { m_layout->SetTreeCollapsed(false); },
            .folderPicked = [this](fs::path const& folder) { SwitchFolder(folder); },
            .folderOpened = [this](fs::path const& root, bool changed)
            {
                m_preview->SetRoot(root);
                m_canvas->SetRoot(root);
                m_mcp->SetRoot(root);
                if (changed && m_terminal->IsRunning()) m_terminal->SetLocation(root);
            },
            .filesChanged = [this](bool manual)
            {
                m_preview->Flush();   // 還沒存的編輯先交給編輯器，外部修改時才會詢問而不是直接蓋掉
                m_preview->ClearCache();
                m_canvas->RefreshFiles();
                if (manual) m_preview->Update();
                else m_editor->CheckExternalChange();
            },
            .pathMoved = [this](fs::path const& from, fs::path const& to)
            {
                m_preview->Flush();   // 還沒存的編輯先交給編輯器，才不會蓋掉更新後的連結
                m_preview->ClearCache();
                m_editor->OnPathMoved(from, to);
                m_editor->UpdateLinks(m_fileTree->Root(), from, to);
            },
            .pathDeleted = [this](fs::path const& path) { m_editor->OnPathDeleted(path); },
            .unsavedFileUnder = [this](fs::path const& path) { return m_editor->UnsavedFileUnder(path); },
            .openInTerminal = [this](fs::path const& folder)
            {
                if (!m_terminal->IsRunning())
                {
                    ShowStatus(L"PowerShell 未執行");
                    return;
                }
                m_terminal->SetLocation(folder);
                m_terminal->Focus();
            },
            .dragStarted = [this](fs::path const& path)
            {
                m_terminal->BeginFileDrag(path);
                m_canvas->BeginFileDrag(path);
                m_editor->BeginFileDrag(path);
                m_preview->BeginFileDrag(path);
            },
            .dragEnded = [this]
            {
                m_terminal->EndFileDrag();
                m_canvas->EndFileDrag();
                m_editor->EndFileDrag();
                m_preview->EndFileDrag();
            } });

        m_settingsPage = Features::SettingsPage::Create({ SettingsHost() }, {
            .changed = [this](Platform::Settings const& preferences) { ApplySettings(preferences, true); },
            .openToolsFolder = [this] { m_mcp->OpenToolsFolder(); } },
            m_settings);

        auto pickFolder = [this](auto&&, auto&&) { m_fileTree->PickFolder(); };
        OpenFolderButton().Click(pickFolder);
        EmptyOpenFolderButton().Click(pickFolder);
        NewTabOpenFolderButton().Click(pickFolder);
        NewTabNewFileButton().Click([this](auto&&, auto&&) { m_fileTree->NewFile(); });
        NewTabNewCanvasButton().Click([this](auto&&, auto&&) { m_fileTree->NewCanvas(); });
        SaveButton().Click([this](auto&&, auto&&)
        {
            m_canvas->Flush();   // 先取回畫布上還沒存的變更
            if (!m_preview->Flush()) m_editor->Save();   // 預覽的編輯由 Flush 存檔（含外部修改的詢問）
        });
        SettingsButton().Click([this](auto&&, auto&&) { m_tabs->ShowSettings(); });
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

        // 視窗圖示（工作列、Alt+Tab）：取 AppIcon.rc 的資源 1；exe 本身的圖示由資源自動帶出
        if (auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE | LR_SHARED)))
        {
            appWindow.SetIcon(Microsoft::UI::GetIconIdFromIcon(icon));
        }

        double scale = GetDpiForWindow(Microsoft::UI::GetWindowFromWindowId(appWindow.Id())) / 96.0;
        appWindow.Resize({ static_cast<int32_t>(1280 * scale), static_cast<int32_t>(820 * scale) });

        // 置中（還原視窗時使用的大小／位置），啟動時最大化
        using namespace winrt::Microsoft::UI::Windowing;
        if (auto area = DisplayArea::GetFromWindowId(appWindow.Id(), DisplayAreaFallback::Nearest))
        {
            auto work = area.WorkArea();
            auto size = appWindow.Size();
            appWindow.Move({ work.X + std::max(0, (work.Width - size.Width) / 2), work.Y + std::max(0, (work.Height - size.Height) / 2) });
        }
        if (auto presenter = appWindow.Presenter().try_as<OverlappedPresenter>()) presenter.Maximize();

        appWindow.Closing([weak = get_weak()](auto&&, AppWindowClosingEventArgs const& args)
        {
            auto self = weak.get();
            if (self)
            {
                self->m_canvas->Flush();
                self->m_preview->Flush();
            }
            if (self && self->m_editor->AnyDirty() && !self->m_forceClose)
            {
                args.Cancel(true);
                self->HandleCloseRequest();
            }
        });
        Closed([weak = get_weak()](auto&&, auto&&)
        {
            if (auto self = weak.get()) self->OnClosed();
        });
    }

    void MainWindow::OnClosed()
    {
        auto layout = m_layout->Current();
        m_settings.treeWidth = layout.treeWidth;
        m_settings.treeCollapsed = layout.treeCollapsed;
        m_settings.shellHeight = layout.shellHeight;
        m_settings.previewMode = layout.viewMode;
        m_settings.previewRatio = layout.previewRatio;
        m_settings.lastFolder = m_fileTree->Root().wstring();
        SaveTabs();
        m_settings.Save();
        m_fileTree->Stop();
        m_webViewer->Stop();
        m_terminal->Stop();
        m_agent->Stop();
        m_mcp->Stop();
    }

    void MainWindow::ShowStatus(std::wstring const& text)
    {
        StatusText().Text(text);
    }
}
