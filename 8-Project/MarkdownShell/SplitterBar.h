#pragma once

#include "SplitterBar.g.h"

namespace winrt::MarkdownShell::implementation
{
    struct SplitterBar : SplitterBarT<SplitterBar>
    {
        SplitterBar();

        bool IsVertical() const { return m_isVertical; }
        void IsVertical(bool value);

    private:
        void UpdateCursor();
        bool m_isVertical{ true };
    };
}

namespace winrt::MarkdownShell::factory_implementation
{
    struct SplitterBar : SplitterBarT<SplitterBar, implementation::SplitterBar>
    {
    };
}
