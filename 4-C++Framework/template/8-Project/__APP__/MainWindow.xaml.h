#pragma once
// 職責：主視窗。建立各 Feature、把 XAML 元素交給它們、接 Hooks；標題列、設定檔讀寫。
// 依賴：Features/*、Platform/Settings

#include "MainWindow.g.h"
#include "Features/Sample/Sample.h"
#include "Platform/Settings.h"

namespace winrt::__APP__::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow() = default;
        void InitializeComponent();

    private:
        void SetupWindow();
        void CreateFeatures();
        void ShowStatus(std::wstring const& text);

        Platform::Settings m_settings;
        std::shared_ptr<Features::Sample> m_sample;
    };
}

namespace winrt::__APP__::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
