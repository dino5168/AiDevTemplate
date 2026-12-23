#pragma once
// 職責：Feature 共用的 WinUI 小工具：weak 回呼包裝、Lucide 圖示、在視覺樹中找元素、讀取拖入的檔案。
// 依賴：無
// 執行緒：UI 執行緒

#include <memory>
#include <string_view>

namespace Ui
{
    // 事件／DispatcherQueue 回呼：捕捉 weak_ptr，物件已釋放就略過。
    // 用法：button.Click(Ui::Weak(this, [](Editor& self, auto&&...) { self.Save(); }));
    template <typename T, typename F>
    auto Weak(T* self, F f)
    {
        return [weak = self->weak_from_this(), f](auto&&... args)
        {
            if (auto strong = weak.lock()) f(*strong, args...);
        };
    }

    // 圖示一律用 Lucide 字型（與 XAML 的 IconFont 相同），字碼見 lucide-static 的 lucide.css
    winrt::Microsoft::UI::Xaml::Controls::FontIcon MakeIcon(wchar_t const* glyph);

    // 從檔案總管等外部程式拖入的檔案；要在 Drop 事件中直接 co_await（args 的 deferral 由這裡處理），回傳完整路徑；讀不到時回傳空的
    winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Foundation::Collections::IVectorView<winrt::hstring>> DroppedFilesAsync(winrt::Microsoft::UI::Xaml::DragEventArgs args);

    // 深度優先找第一個 T 型別的子孫元素
    template <typename T>
    T FindDescendant(winrt::Microsoft::UI::Xaml::DependencyObject const& root)
    {
        using winrt::Microsoft::UI::Xaml::Media::VisualTreeHelper;
        int count = VisualTreeHelper::GetChildrenCount(root);
        for (int i = 0; i < count; ++i)
        {
            auto child = VisualTreeHelper::GetChild(root, i);
            if (auto match = child.try_as<T>()) return match;
            if (auto found = FindDescendant<T>(child)) return found;
        }
        return nullptr;
    }

    // 找文字等於 text 的 TextBlock；找不到回傳 nullptr
    winrt::Microsoft::UI::Xaml::Controls::TextBlock FindTextBlock(winrt::Microsoft::UI::Xaml::DependencyObject const& root, std::wstring_view text);
}
