#include "pch.h"
#include "Features/PdfViewer/PdfViewer.h"
#include "Core/FileUrl.h"
#include "Platform/Shell.h"
#include "Ui/WebViewHost.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::Web::WebView2::Core;
namespace fs = std::filesystem;

namespace Features
{
    std::shared_ptr<PdfViewer> PdfViewer::Create(Views views, Hooks hooks)
    {
        return std::shared_ptr<PdfViewer>(new PdfViewer(std::move(views), std::move(hooks)));
    }

    PdfViewer::PdfViewer(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void PdfViewer::Show(fs::path const& path, bool reload)
    {
        m_path = path;
        if (reload) m_shown.clear();
        if (m_ready) Navigate();
        else if (!m_initializing) Initialize();
    }

    void PdfViewer::Clear()
    {
        m_path.clear();
    }

    fire_and_forget PdfViewer::Initialize()
    {
        auto self = shared_from_this();
        m_initializing = true;
        // 沒有本機頁面：只允許 file:/// 導覽（PDF 本身），PDF 內的網址連結交給預設瀏覽器
        Ui::WebViewSetup setup{ .label = L"PDF 檢視", .allowedPrefix = L"file:///" };
        auto error = co_await Ui::PrepareWebViewAsync(m_views.view, setup, [](std::wstring const& uri)
        {
            if (Core::IsWebUrl(uri)) Platform::OpenUrl(uri);
        });
        m_initializing = false;
        if (!error.empty())
        {
            ShowMessage(std::wstring(error));
            co_return;
        }

        auto core = m_views.view.CoreWebView2();
        core.NavigationCompleted(Ui::Weak(this, [](PdfViewer& s, auto&&, CoreWebView2NavigationCompletedEventArgs const& args)
        {
            if (!args.IsSuccess() && !s.m_shown.empty())
            {
                s.m_hooks.status(L"無法開啟 PDF：" + s.m_shown.filename().wstring());
            }
        }));
        m_ready = true;
        Navigate();
    }

    void PdfViewer::Navigate()
    {
        if (m_path.empty() || m_path == m_shown) return;
        m_shown = m_path;
        m_views.message.Visibility(Visibility::Collapsed);
        m_views.view.Visibility(Visibility::Visible);
        try
        {
            m_views.view.CoreWebView2().Navigate(Core::FileToFileUri(m_path));
        }
        catch (hresult_error const& e)
        {
            m_shown.clear();
            ShowMessage(L"無法開啟 PDF：" + std::wstring(e.message()));
        }
    }

    void PdfViewer::ShowMessage(std::wstring const& text)
    {
        m_views.message.Text(text);
        m_views.message.Visibility(Visibility::Visible);
        m_views.view.Visibility(Visibility::Collapsed);
    }
}
