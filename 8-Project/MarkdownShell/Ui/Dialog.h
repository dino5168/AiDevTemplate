#pragma once
// 職責：顯示 ContentDialog，並記錄「目前有對話框開著」（WinUI 同時只能開一個）。
// 依賴：無
// 執行緒：UI 執行緒

#include <string>

namespace Ui
{
    struct DialogText
    {
        std::wstring title;
        std::wstring content;
        std::wstring primary;     // 空字串＝不顯示該按鈕
        std::wstring secondary;
        std::wstring close;
        winrt::Microsoft::UI::Xaml::Controls::ContentDialogButton defaultButton{ winrt::Microsoft::UI::Xaml::Controls::ContentDialogButton::Close };
    };

    bool IsDialogOpen();

    // 呼叫前先檢查 IsDialogOpen()；已有對話框時直接回傳 None
    winrt::Windows::Foundation::IAsyncOperation<winrt::Microsoft::UI::Xaml::Controls::ContentDialogResult>
        ShowDialogAsync(winrt::Microsoft::UI::Xaml::XamlRoot root, DialogText text);
}
