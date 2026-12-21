#include "pch.h"
#include "Features/WebViewer/WebViewer.h"
#include "Core/FileUrl.h"
#include "Core/PathUtil.h"
#include "Core/SiteUrl.h"
#include "Core/Text.h"
#include "Platform/Shell.h"
#include "Ui/WebViewHost.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::Web::WebView2::Core;
namespace fs = std::filesystem;

namespace
{
    constexpr wchar_t MessagePrefix[] = L"markdown-shell:";

    // 瀏覽器快捷鍵已關閉（AreBrowserAcceleratorKeysEnabled），F5／F12 由頁面送訊息回來處理
    constexpr wchar_t KeyScript[] = LR"(addEventListener('keydown', e => {
  const k = e.key;
  let cmd = '';
  if (k === 'F12' || (e.ctrlKey && e.shiftKey && (k === 'I' || k === 'i'))) cmd = 'devtools';
  else if (k === 'F5' || (e.ctrlKey && !e.shiftKey && (k === 'r' || k === 'R'))) cmd = 'reload';
  if (cmd && window.chrome && chrome.webview) { e.preventDefault(); chrome.webview.postMessage('markdown-shell:' + cmd); }
}, true);)";

    std::wstring Key(fs::path const& p)
    {
        return Core::Lower(p.lexically_normal().wstring());
    }
}

namespace Features
{
    std::shared_ptr<WebViewer> WebViewer::Create(Views views, Hooks hooks)
    {
        auto viewer = std::shared_ptr<WebViewer>(new WebViewer(std::move(views), std::move(hooks)));
        viewer->Attach();
        return viewer;
    }

    WebViewer::WebViewer(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void WebViewer::Attach()
    {
        m_dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_reloadTimer = m_dispatcher.CreateTimer();
        m_reloadTimer.Interval(std::chrono::milliseconds(300));
        m_reloadTimer.IsRepeating(false);
        m_reloadTimer.Tick(Ui::Weak(this, [](WebViewer& self, auto&&, auto&&) { self.Reload(); }));

        m_views.reloadButton.Click(Ui::Weak(this, [](WebViewer& self, auto&&, auto&&) { self.Reload(); }));
        m_views.devToolsButton.Click(Ui::Weak(this, [](WebViewer& self, auto&&, auto&&) { self.OpenDevTools(); }));
    }

    void WebViewer::Show(fs::path const& path, bool reload)
    {
        // 根目錄：經由站內連結開的頁面沿用連結所在網站的根目錄（子資料夾的頁面才能用 ../ 回到上層）；其他情況＝檔案所在資料夾
        bool fromLink = !m_linkTarget.empty() && Core::SamePath(path, m_linkTarget);
        std::wstring fragment = fromLink ? m_linkFragment : L"";
        m_linkTarget.clear();
        m_linkFragment.clear();
        if (fromLink) m_linkRoots[Key(path)] = m_root;
        else if (auto it = m_linkRoots.find(Key(path)); it != m_linkRoots.end() && Core::IsUnder(path, it->second)) m_root = it->second;
        else m_root = path.parent_path();

        m_path = path;
        m_fragment = fragment;
        if (m_ready && fragment.empty() && Core::SamePath(path, m_shown))
        {
            // 切回同一頁：保持捲動位置；檔案有變更才重新載入
            if (reload || m_stale) Reload();
            m_stale = false;
        }
        else
        {
            m_shown.clear();
            m_stale = false;
            if (m_ready) Navigate();
            else if (!m_initializing) Initialize();
        }
        WatchRoot();
    }

    void WebViewer::Clear()
    {
        m_path.clear();
    }

    void WebViewer::Reload()
    {
        m_reloadTimer.Stop();
        if (!m_ready || m_shown.empty()) return;
        if (m_path.empty())
        {
            m_stale = true;
            return;
        }
        m_views.view.CoreWebView2().Reload();
    }

    void WebViewer::OpenDevTools()
    {
        if (m_ready) m_views.view.CoreWebView2().OpenDevToolsWindow();
    }

    void WebViewer::Stop()
    {
        m_watcher.Stop();
        m_watchedRoot.clear();
    }

    fire_and_forget WebViewer::Initialize()
    {
        auto self = shared_from_this();
        m_initializing = true;
        // 沒有本機頁面對應：網站檔案由 WebResourceRequested 依目前的根目錄提供，根目錄可隨時切換
        Ui::WebViewSetup setup{ .label = L"網頁檢視", .allowedPrefix = Core::SitePrefix, .devTools = true };
        auto weak = weak_from_this();
        auto error = co_await Ui::PrepareWebViewAsync(m_views.view, setup, [weak](std::wstring const& uri)
        {
            if (auto strong = weak.lock()) strong->OnExternal(uri);
        });
        m_initializing = false;
        if (!error.empty())
        {
            ShowMessage(std::wstring(error));
            co_return;
        }

        auto core = m_views.view.CoreWebView2();
        try
        {
            co_await core.AddScriptToExecuteOnDocumentCreatedAsync(KeyScript);
        }
        catch (hresult_error const&)
        {
            // 沒有 F5／F12 快捷鍵，工具列按鈕仍可使用
        }
        core.AddWebResourceRequestedFilter(std::wstring(Core::SitePrefix) + L"*", CoreWebView2WebResourceContext::All);
        core.WebResourceRequested(Ui::Weak(this, [](WebViewer& s, auto&&, CoreWebView2WebResourceRequestedEventArgs const& args)
        {
            auto file = Core::SiteUrlToFile(std::wstring(args.Request().Uri()), s.m_root);
            args.Response(Ui::FileResponse(s.m_views.view.CoreWebView2().Environment(), file.value_or(fs::path()), L"no-store"));
        }));
        core.NavigationStarting(Ui::Weak(this, [](WebViewer& s, auto&&, CoreWebView2NavigationStartingEventArgs const& args)
        {
            s.OnNavigationStarting(args);
        }));
        core.NavigationCompleted(Ui::Weak(this, [](WebViewer& s, auto&&, CoreWebView2NavigationCompletedEventArgs const& args)
        {
            if (!args.IsSuccess() && args.WebErrorStatus() != CoreWebView2WebErrorStatus::OperationCanceled && !s.m_shown.empty())
            {
                s.m_hooks.status(L"網頁無法載入：" + s.m_shown.filename().wstring());
            }
        }));
        core.WebMessageReceived(Ui::Weak(this, [](WebViewer& s, auto&&, CoreWebView2WebMessageReceivedEventArgs const& args)
        {
            std::wstring text;
            try
            {
                text = args.TryGetWebMessageAsString();
            }
            catch (hresult_error const&)
            {
                return;   // 頁面自己送的 JSON 訊息，不處理
            }
            if (text == std::wstring(MessagePrefix) + L"reload") s.Reload();
            else if (text == std::wstring(MessagePrefix) + L"devtools") s.OpenDevTools();
        }));
        m_ready = true;
        m_views.reloadButton.IsEnabled(true);
        m_views.devToolsButton.IsEnabled(true);
        Navigate();
    }

    void WebViewer::Navigate()
    {
        if (m_path.empty() || m_path == m_shown) return;
        auto url = Core::FileToSiteUrl(m_path, m_root);
        if (url.empty()) return;
        url += m_fragment;
        m_fragment.clear();
        m_shown = m_path;
        m_views.message.Visibility(Visibility::Collapsed);
        m_views.view.Visibility(Visibility::Visible);
        try
        {
            m_views.view.CoreWebView2().Navigate(url);
        }
        catch (hresult_error const& e)
        {
            m_shown.clear();
            ShowMessage(L"無法開啟網頁：" + std::wstring(e.message()));
        }
    }

    void WebViewer::ShowMessage(std::wstring const& text)
    {
        m_views.message.Text(text);
        m_views.message.Visibility(Visibility::Visible);
        m_views.view.Visibility(Visibility::Collapsed);
    }

    // 站內換頁：取消 WebView2 的導覽，改由 App 在分頁中開啟，← → 與分頁標題才會跟著頁面走。
    // 同一頁（重新載入、?query、#錨點）與不能在分頁開啟的檔案照常在 WebView2 內導覽。
    void WebViewer::OnNavigationStarting(CoreWebView2NavigationStartingEventArgs const& args)
    {
        std::wstring uri{ args.Uri() };
        if (!Core::Lower(uri).starts_with(Core::SitePrefix)) return;   // 站外由 WebViewHost 取消並交給 OnExternal
        auto file = Core::SiteUrlToFile(uri, m_root);
        if (!file || Core::SamePath(*file, m_shown)) return;
        if (OpenLinked(uri, false)) args.Cancel(true);
    }

    void WebViewer::OnExternal(std::wstring const& uri)
    {
        if (Core::Lower(uri).starts_with(Core::SitePrefix))   // 站內連結要開新視窗（target=_blank、Ctrl+點選）
        {
            OpenLinked(uri, true);
            return;
        }
        if (Core::IsWebUrl(uri) || Core::Lower(uri).starts_with(L"mailto:")) Platform::OpenUrl(uri);
    }

    bool WebViewer::OpenLinked(std::wstring const& uri, bool newTab)
    {
        auto file = Core::SiteUrlToFile(uri, m_root);
        std::error_code ec;
        if (!file || !fs::is_regular_file(*file, ec) || !Core::IsOpenable(*file)) return false;
        if (Core::IsWebPage(*file))   // 圖片、PDF 等不會回到 Show，不必記
        {
            m_linkTarget = *file;
            m_linkFragment = Core::UrlFragment(uri);
        }
        m_hooks.openFile(*file, newTab);
        return true;
    }

    void WebViewer::WatchRoot()
    {
        if (m_root.empty() || Core::SamePath(m_root, m_watchedRoot)) return;
        m_watcher.Stop();
        m_watchedRoot = m_root;
        auto weak = weak_from_this();
        auto dispatcher = m_dispatcher;
        m_watcher.Start(m_root, [weak, dispatcher](std::vector<std::wstring> const& changed)
        {
            // .git、node_modules 等隱藏項目的變更不影響頁面
            bool relevant = changed.empty() || std::ranges::any_of(changed, [](std::wstring const& rel) { return !Core::IsHiddenRelative(rel); });
            if (!relevant) return;
            dispatcher.TryEnqueue([weak]
            {
                if (auto self = weak.lock()) self->ScheduleReload();
            });
        });
    }

    void WebViewer::ScheduleReload()
    {
        if (!m_ready || m_shown.empty()) return;
        if (m_path.empty())
        {
            m_stale = true;
            return;
        }
        m_reloadTimer.Stop();
        m_reloadTimer.Start();
    }
}
