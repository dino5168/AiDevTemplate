#include "pch.h"
#include "Ui/XamlHelpers.h"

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
