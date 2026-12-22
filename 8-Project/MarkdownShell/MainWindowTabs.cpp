#include "pch.h"
#include "MainWindow.xaml.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Ui/WebViewHost.h"

// MainWindow 的分頁接線與設定套用（建立 Feature 與視窗事件在 MainWindow.xaml.cpp）。

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
namespace fs = std::filesystem;

namespace winrt::MarkdownShell::implementation
{
    void MainWindow::CreateCanvasView()
    {
        m_canvas = Features::CanvasView::Create({ CanvasWebView(), CanvasMessage(), CanvasDropZone(), CanvasDropText(),
            Microsoft::UI::GetWindowFromWindowId(AppWindow().Id()) }, {
            .status = [this](std::wstring const& text) { ShowStatus(text); },
            .save = [this](fs::path const& file, std::wstring const& text) { return m_editor->SaveContent(file, text); },
            .openFile = [this](fs::path const& path) { OpenFile(path, true); },   // 開新分頁，畫布留在原本的分頁
            .showSource = [this] { m_tabs->ShowSource(m_tabs->ActiveId(), true); } });
    }

    void MainWindow::CreatePreview()
    {
        m_preview = Features::Preview::Create({ Preview(), PreviewMessage() }, {
            .document = [this] { return Features::Preview::Document{ m_editor->CurrentFile(), m_editor->Text() }; },
            .scrollRatio = [this] { return m_editor->ScrollRatio(); },
            .openFile = [this](fs::path const& path) { OpenFile(path, false); },
            .save = [this] { m_editor->Save(); },
            .saveText = [this](fs::path const& file, std::wstring const& text) { m_editor->SaveEdited(file, text); },
            .setViewMode = [this](int mode) { m_layout->SetViewMode(mode); },
            .status = [this](std::wstring const& text) { ShowStatus(text); } });
    }

    // 目前文件改變：圖片、PDF、網頁、畫布各交給自己的檢視，其他檢視清除。
    // resetScroll＝false 是重新載入或路徑改變，同一路徑也要重讀
    void MainWindow::ShowDocument(bool resetScroll)
    {
        auto const& file = m_editor->CurrentFile();
        if (Core::IsImage(file)) m_imageViewer->Show(file, !resetScroll);
        else m_imageViewer->Clear();
        if (Core::IsPdf(file)) m_pdfViewer->Show(file, !resetScroll);
        else m_pdfViewer->Clear();
        if (Core::IsWebPage(file)) m_webViewer->Show(file, !resetScroll);
        else m_webViewer->Clear();
        if (Core::IsCanvas(file)) m_canvas->Show(file, Core::CrToLf(m_editor->Text()), !resetScroll);
        else m_canvas->Clear();
        m_preview->Update(resetScroll);
    }

    // 樹、預覽連結、新增檔案都從這裡開檔。已開在其他分頁就切過去；設定分頁不能放文件，改開新分頁。
    void MainWindow::OpenFile(fs::path const& path, bool newTab)
    {
        if (int existing = m_editor->DocumentWith(path))
        {
            m_tabs->Select(existing);
            return;
        }
        bool settingsActive = m_tabs->IsSettings(m_tabs->ActiveId());
        if (settingsActive || (newTab && !m_editor->CurrentFile().empty())) m_tabs->NewTab();
        m_editor->OpenFile(path);
    }

    fire_and_forget MainWindow::CloseTab(int id, bool isSettings)
    {
        auto strong = get_strong();
        if (!isSettings)
        {
            m_canvas->Flush();
            m_preview->Flush();
            if (!co_await m_editor->ConfirmCloseAsync(id)) co_return;
            m_editor->Drop(id);   // 要在 Remove 之前：Remove 會切到相鄰分頁
        }
        m_tabs->Remove(id);
    }

    void MainWindow::RestoreTabs()
    {
        int activeId = 0;
        if (m_settings.restoreTabs && !m_fileTree->Root().empty())
        {
            int index = 0;
            for (auto const& file : m_settings.openTabs)
            {
                std::error_code ec;
                if (fs::is_regular_file(file, ec) && !m_editor->DocumentWith(file))
                {
                    int id = m_tabs->NewTab();
                    m_editor->OpenFile(file);   // 沒有未儲存的變更，會同步載入
                    if (index == m_settings.activeTab) activeId = id;
                }
                ++index;
            }
        }
        if (m_tabs->DocumentIds().empty()) m_tabs->NewTab();
        else if (activeId != 0) m_tabs->Select(activeId);
    }

    void MainWindow::SaveTabs()
    {
        m_settings.openTabs.clear();
        m_settings.activeTab = 0;
        for (int id : m_tabs->DocumentIds())
        {
            auto file = m_editor->FileOf(id);
            if (file.empty()) continue;
            if (id == m_tabs->ActiveId()) m_settings.activeTab = static_cast<int>(m_settings.openTabs.size());
            m_settings.openTabs.push_back(file.wstring());
        }
    }

    void MainWindow::ApplySettings(Platform::Settings const& preferences, bool save)
    {
        m_settings.AssignPreferences(preferences);
        ApplyTheme();
        m_editor->SetAppearance(m_settings.editorFontFamily, m_settings.editorFontSize, m_settings.editorWrap);
        m_terminal->SetAppearance(m_settings);
        m_agent->SetOptions({ .notify = m_settings.agentNotify, .flash = m_settings.agentFlash, .showUsage = m_settings.agentShowUsage });
        m_mcp->SetEnabled(m_settings.mcpEnabled);
        if (save) m_settings.Save();
    }

    void MainWindow::ApplyTheme()
    {
        auto const& theme = m_settings.appTheme;
        bool light = theme == L"light";
        bool dark = theme == L"dark";
        RootGrid().RequestedTheme(light ? ElementTheme::Light : dark ? ElementTheme::Dark : ElementTheme::Default);
        Ui::SetColorScheme(theme, { Preview(), TerminalView(), PdfView(), SiteView(), CanvasWebView() });

        // 標題列的系統按鈕（最小化／最大化／關閉）不在 XAML 樹內，要另外設定；null＝跟隨系統
        using ColorRef = winrt::Windows::Foundation::IReference<winrt::Windows::UI::Color>;
        auto titleBar = AppWindow().TitleBar();
        ColorRef foreground{ nullptr };
        if (light) foreground = ColorRef(winrt::Windows::UI::Color{ 255, 0, 0, 0 });
        if (dark) foreground = ColorRef(winrt::Windows::UI::Color{ 255, 255, 255, 255 });
        titleBar.ButtonForegroundColor(foreground);
        titleBar.ButtonHoverForegroundColor(foreground);
        titleBar.ButtonPressedForegroundColor(foreground);
        ColorRef hover{ nullptr };
        if (light) hover = ColorRef(winrt::Windows::UI::Color{ 24, 0, 0, 0 });
        if (dark) hover = ColorRef(winrt::Windows::UI::Color{ 24, 255, 255, 255 });
        titleBar.ButtonHoverBackgroundColor(hover);
    }
}
