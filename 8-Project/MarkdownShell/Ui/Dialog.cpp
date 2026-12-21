#include "pch.h"
#include "Ui/Dialog.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace Ui
{
    namespace
    {
        bool g_dialogOpen = false;   // 只在 UI 執行緒讀寫
    }

    bool IsDialogOpen()
    {
        return g_dialogOpen;
    }

    winrt::Windows::Foundation::IAsyncOperation<ContentDialogResult> ShowDialogAsync(XamlRoot root, DialogText text)
    {
        if (g_dialogOpen) co_return ContentDialogResult::None;

        ContentDialog dialog;
        dialog.XamlRoot(root);
        // 對話框不在主視覺樹內，要自己跟上 App 的深淺色設定
        if (auto content = root.Content().try_as<FrameworkElement>()) dialog.RequestedTheme(content.ActualTheme());
        dialog.Title(box_value(text.title));
        dialog.Content(box_value(text.content));
        if (!text.primary.empty()) dialog.PrimaryButtonText(text.primary);
        if (!text.secondary.empty()) dialog.SecondaryButtonText(text.secondary);
        if (!text.close.empty()) dialog.CloseButtonText(text.close);
        dialog.DefaultButton(text.defaultButton);

        g_dialogOpen = true;
        ContentDialogResult result = ContentDialogResult::None;
        try
        {
            result = co_await dialog.ShowAsync();
        }
        catch (hresult_error const&)
        {
        }
        g_dialogOpen = false;
        co_return result;
    }
}
