#include "pch.h"
#include "MainWindow.xaml.h"
#if __has_include("MainWindow.g.cpp")
#include "MainWindow.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;

namespace winrt::__APP__::implementation
{
    void MainWindow::InitializeComponent()
    {
        MainWindowT::InitializeComponent();
        m_settings = Platform::Settings::Load();
        SetupWindow();
        CreateFeatures();
        ShowStatus(L"就緒");
    }

    // 所有 Feature 的接線都在這裡：Feature 之間不互相認識，只透過 Hooks 由 App 轉接
    void MainWindow::CreateFeatures()
    {
        m_sample = Features::Sample::Create({ SampleInput(), SampleClearButton() }, {
            .status = [this](std::wstring const& text) { ShowStatus(text); },
            .textChanged = [this](std::wstring const& text) { m_settings.sampleText = text; } },
            m_settings.sampleText);
    }

    void MainWindow::SetupWindow()
    {
        auto appWindow = AppWindow();

        // 隱藏原生標題列，內容延伸到最上方；AppTitleBar 當拖曳區，系統按鈕背景透明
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
        appWindow.Resize({ static_cast<int32_t>(1000 * scale), static_cast<int32_t>(680 * scale) });

        using namespace winrt::Microsoft::UI::Windowing;
        if (auto area = DisplayArea::GetFromWindowId(appWindow.Id(), DisplayAreaFallback::Nearest))
        {
            auto work = area.WorkArea();
            auto size = appWindow.Size();
            appWindow.Move({ work.X + std::max(0, (work.Width - size.Width) / 2), work.Y + std::max(0, (work.Height - size.Height) / 2) });
        }

        Closed([weak = get_weak()](auto&&, auto&&)
        {
            if (auto self = weak.get()) self->m_settings.Save();
        });
    }

    void MainWindow::ShowStatus(std::wstring const& text)
    {
        StatusText().Text(text);
    }
}
