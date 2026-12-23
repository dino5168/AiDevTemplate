#include "pch.h"
#include "Ui/XamlHelpers.h"

#include <winrt/Windows.Storage.h>

using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace Ui
{
    FontIcon MakeIcon(wchar_t const* glyph)
    {
        static Media::FontFamily const iconFont{ L"ms-appx:///Assets/Fonts/lucide.ttf#lucide" };
        FontIcon icon;
        icon.FontFamily(iconFont);
        icon.Glyph(glyph);
        return icon;
    }

    winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Foundation::Collections::IVectorView<winrt::hstring>> DroppedFilesAsync(DragEventArgs args)
    {
        auto files = winrt::single_threaded_vector<winrt::hstring>();
        auto deferral = args.GetDeferral();
        try
        {
            for (auto const& item : co_await args.DataView().GetStorageItemsAsync())
            {
                if (!item.Path().empty()) files.Append(item.Path());   // 沒有路徑的是虛擬項目（例如壓縮檔內的檔案）
            }
        }
        catch (winrt::hresult_error const&)
        {
            files.Clear();
        }
        deferral.Complete();
        co_return files.GetView();
    }

    TextBlock FindTextBlock(DependencyObject const& root, std::wstring_view text)
    {
        int count = Media::VisualTreeHelper::GetChildrenCount(root);
        for (int i = 0; i < count; ++i)
        {
            auto child = Media::VisualTreeHelper::GetChild(root, i);
            if (auto block = child.try_as<TextBlock>(); block && block.Text() == text) return block;
            if (auto found = FindTextBlock(child, text)) return found;
        }
        return nullptr;
    }
}
