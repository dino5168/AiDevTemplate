#pragma once
// 職責：主視窗。MainWindow.xaml.cpp：建立各 Feature、把 XAML 元素交給它們、接 Hooks；標題列、關閉確認。
//       MainWindowTabs.cpp：分頁與文件的接線（依類型顯示文件、畫布、開檔、關分頁、切換資料夾、各資料夾的分頁）、套用設定、設定檔讀寫。
// 依賴：Features/*、Platform/Settings、Ui/WebViewHost

#include "MainWindow.g.h"
#include "Features/Agent/Agent.h"
#include "Features/CanvasView/CanvasView.h"
#include "Features/Editor/Editor.h"
#include "Features/FileTree/FileTree.h"
#include "Features/ImageViewer/ImageViewer.h"
#include "Features/PdfViewer/PdfViewer.h"
#include "Features/WebViewer/WebViewer.h"
#include "Features/Layout/Layout.h"
#include "Features/Mcp/Mcp.h"
#include "Features/Preview/Preview.h"
#include "Features/SettingsPage/SettingsPage.h"
#include "Features/Tabs/Tabs.h"
#include "Features/Terminal/Terminal.h"
#include "Platform/Settings.h"

namespace winrt::MarkdownShell::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;
        void InitializeComponent();

    private:
        void SetupWindow();
        void CreateFeatures();
        void OnClosed();
        void ShowStatus(std::wstring const& text);

        // MainWindowTabs.cpp
        void CreateCanvasView();
        void CreatePreview();
        void ShowDocument(bool resetScroll);
        void OpenFile(std::filesystem::path const& path, bool newTab);
        winrt::fire_and_forget CloseTab(int id, bool isSettings);
        winrt::fire_and_forget HandleCloseRequest();
        winrt::fire_and_forget SwitchFolder(std::filesystem::path folder);
        void RestoreTabs();
        void SaveTabs();
        void ApplySettings(Platform::Settings const& preferences, bool save);
        void ApplyTheme();

        Platform::Settings m_settings;
        bool m_forceClose{ false };

        std::shared_ptr<Features::FileTree> m_fileTree;
        std::shared_ptr<Features::Editor> m_editor;
        std::shared_ptr<Features::Preview> m_preview;
        std::shared_ptr<Features::ImageViewer> m_imageViewer;
        std::shared_ptr<Features::PdfViewer> m_pdfViewer;
        std::shared_ptr<Features::WebViewer> m_webViewer;
        std::shared_ptr<Features::CanvasView> m_canvas;
        std::shared_ptr<Features::Terminal> m_terminal;
        std::shared_ptr<Features::Layout> m_layout;
        std::shared_ptr<Features::Agent> m_agent;
        std::shared_ptr<Features::Mcp> m_mcp;
        std::shared_ptr<Features::Tabs> m_tabs;
        std::shared_ptr<Features::SettingsPage> m_settingsPage;
    };
}

namespace winrt::MarkdownShell::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
