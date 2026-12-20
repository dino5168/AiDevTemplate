#include "pch.h"
#include "SplitterBar.h"
#if __has_include("SplitterBar.g.cpp")
#include "SplitterBar.g.cpp"
#endif

using namespace winrt;
using namespace winrt::Microsoft::UI::Input;

namespace winrt::MarkdownShell::implementation
{
    SplitterBar::SplitterBar()
    {
        UpdateCursor();
    }

    void SplitterBar::IsVertical(bool value)
    {
        m_isVertical = value;
        UpdateCursor();
    }

    void SplitterBar::UpdateCursor()
    {
        ProtectedCursor(InputSystemCursor::Create(
            m_isVertical ? InputSystemCursorShape::SizeWestEast : InputSystemCursorShape::SizeNorthSouth));
    }
}
