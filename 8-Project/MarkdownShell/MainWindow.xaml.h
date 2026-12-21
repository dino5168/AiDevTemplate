#pragma once
// 職責：主視窗。建立各 Feature、把 XAML 元素交給它們、接 Hooks；標題列、關閉確認、設定檔讀寫。
// 依賴：Features/*、Platform/Settings

#include "MainWindow.g.h"
#include "Features/Agent/Agent.h"
#include "Features/Editor/Editor.h"
#include "Features/FileTree/FileTree.h"
#include "Features/Layout/Layout.h"
#include "Features/Preview/Preview.h"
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
        winrt::fire_and_forget HandleCloseRequest();
        void ShowStatus(std::wstring const& text);

        Platform::Settings m_settings;
        bool m_forceClose{ false };

        std::shared_ptr<Features::FileTree> m_fileTree;
        std::shared_ptr<Features::Editor> m_editor;
        std::shared_ptr<Features::Preview> m_preview;
        std::shared_ptr<Features::Terminal> m_terminal;
        std::shared_ptr<Features::Layout> m_layout;
        std::shared_ptr<Features::Agent> m_agent;
    };
}

namespace winrt::MarkdownShell::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
