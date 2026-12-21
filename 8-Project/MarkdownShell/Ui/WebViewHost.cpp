#include "pch.h"
#include "Ui/WebViewHost.h"
#include "Platform/Shell.h"

using namespace winrt;
using namespace winrt::Microsoft::Web::WebView2::Core;

namespace Ui
{
    std::wstring HomeUrl(std::wstring const& hostName)
    {
        return L"https://" + hostName + L"/index.html";
    }

    winrt::Windows::Foundation::IAsyncOperation<hstring> PrepareWebViewAsync(
        winrt::Microsoft::UI::Xaml::Controls::WebView2 view, WebViewSetup setup, std::function<void(std::wstring const&)> onExternal)
    {
        auto index = setup.folder / L"index.html";
        std::error_code ec;
        if (!std::filesystem::exists(index, ec))
        {
            co_return hstring(L"找不到" + setup.label + L"頁面：" + index.wstring());
        }

        Platform::UseLocalWebView2DataFolder();
        try
        {
            co_await view.EnsureCoreWebView2Async();
        }
        catch (hresult_error const& e)
        {
            co_return hstring(L"無法啟動" + setup.label + L"，請確認已安裝 Microsoft Edge WebView2 Runtime。\n" + std::wstring(e.message()));
        }

        auto core = view.CoreWebView2();
        auto settings = core.Settings();
        settings.IsStatusBarEnabled(false);
        settings.AreBrowserAcceleratorKeysEnabled(false);   // F5、Ctrl+P 等瀏覽器快捷鍵交給頁面或停用
        settings.IsGeneralAutofillEnabled(false);
        settings.IsPasswordAutosaveEnabled(false);
        if (setup.pageHandlesInput)
        {
            settings.AreDefaultContextMenusEnabled(false);
            settings.IsZoomControlEnabled(false);
        }
#ifndef _DEBUG
        settings.AreDevToolsEnabled(false);
#endif
        core.SetVirtualHostNameToFolderMapping(setup.hostName, setup.folder.wstring(), CoreWebView2HostResourceAccessKind::Allow);

        auto ownPrefix = L"https://" + setup.hostName + L"/";
        core.NavigationStarting([ownPrefix, onExternal](auto&&, CoreWebView2NavigationStartingEventArgs const& args)
        {
            std::wstring uri{ args.Uri() };
            if (uri.starts_with(ownPrefix)) return;
            args.Cancel(true);
            onExternal(uri);
        });
        core.NewWindowRequested([onExternal](auto&&, CoreWebView2NewWindowRequestedEventArgs const& args)
        {
            args.Handled(true);
            onExternal(std::wstring(args.Uri()));
        });
        co_return hstring();
    }
}
