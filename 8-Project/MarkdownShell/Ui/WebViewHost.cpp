#include "pch.h"
#include "Ui/WebViewHost.h"
#include "Core/FileUrl.h"
#include "Platform/Shell.h"

using namespace winrt;
using namespace winrt::Microsoft::Web::WebView2::Core;

namespace Ui
{
    namespace
    {
        std::wstring g_colorScheme = L"auto";

        void ApplyColorScheme(CoreWebView2 const& core)
        {
            auto scheme = g_colorScheme == L"dark" ? CoreWebView2PreferredColorScheme::Dark
                : g_colorScheme == L"light" ? CoreWebView2PreferredColorScheme::Light : CoreWebView2PreferredColorScheme::Auto;
            try
            {
                core.Profile().PreferredColorScheme(scheme);
            }
            catch (hresult_error const&)
            {
                // 舊版 WebView2 Runtime 沒有 Profile：維持跟隨系統
            }
        }
    }

    void SetColorScheme(std::wstring const& theme, std::initializer_list<winrt::Microsoft::UI::Xaml::Controls::WebView2> views)
    {
        g_colorScheme = theme;
        for (auto const& view : views)
        {
            if (auto core = view.CoreWebView2()) ApplyColorScheme(core);
        }
    }

    std::wstring HomeUrl(std::wstring const& hostName)
    {
        return L"https://" + hostName + L"/index.html";
    }

    CoreWebView2WebResourceResponse FileResponse(CoreWebView2Environment const& env, std::filesystem::path const& file, std::wstring const& cacheControl)
    {
        auto notFound = [&] { return env.CreateWebResourceResponse(nullptr, 404, L"Not Found", L""); };
        std::error_code ec;
        if (file.empty() || !std::filesystem::is_regular_file(file, ec)) return notFound();
        com_ptr<IStream> stream;
        if (FAILED(SHCreateStreamOnFileEx(file.c_str(), STGM_READ | STGM_SHARE_DENY_NONE, 0, FALSE, nullptr, stream.put())))
        {
            return notFound();
        }
        winrt::Windows::Storage::Streams::IRandomAccessStream content{ nullptr };
        if (FAILED(CreateRandomAccessStreamOverStream(stream.get(), BSOS_DEFAULT,
            guid_of<winrt::Windows::Storage::Streams::IRandomAccessStream>(), put_abi(content))))
        {
            return notFound();
        }
        return env.CreateWebResourceResponse(content, 200, L"OK",
            L"Content-Type: " + Core::ContentTypeFor(file) + L"\r\nCache-Control: " + cacheControl);
    }

    winrt::Windows::Foundation::IAsyncOperation<hstring> PrepareWebViewAsync(
        winrt::Microsoft::UI::Xaml::Controls::WebView2 view, WebViewSetup setup, std::function<void(std::wstring const&)> onExternal)
    {
        bool hasPage = !setup.hostName.empty();
        if (hasPage)
        {
            auto index = setup.folder / L"index.html";
            std::error_code ec;
            if (!std::filesystem::exists(index, ec))
            {
                co_return hstring(L"找不到" + setup.label + L"頁面：" + index.wstring());
            }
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
        ApplyColorScheme(core);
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
        settings.AreDevToolsEnabled(setup.devTools);
#endif
        if (hasPage)
        {
            core.SetVirtualHostNameToFolderMapping(setup.hostName, setup.folder.wstring(), CoreWebView2HostResourceAccessKind::Allow);
        }

        auto ownPrefix = !setup.allowedPrefix.empty() ? setup.allowedPrefix : L"https://" + setup.hostName + L"/";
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
