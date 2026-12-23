#include "pch.h"
#include "Features/Editor/Editor.h"
#include "Core/PastedImage.h"
#include "Core/PathUtil.h"
#include "Platform/ClipboardImage.h"

#include <winrt/Windows.UI.Core.h>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using winrt::Windows::System::VirtualKey;

namespace
{
    bool IsDown(VirtualKey key)
    {
        auto state = winrt::Microsoft::UI::Input::InputKeyboardSource::GetKeyStateForCurrentThread(key);
        return (state & winrt::Windows::UI::Core::CoreVirtualKeyStates::Down) == winrt::Windows::UI::Core::CoreVirtualKeyStates::Down;
    }
}

namespace Features
{
    // 剪貼簿只有圖片時 TextBox 不會貼上任何東西，所以在按鍵階段就接手；有文字時維持內建的貼上
    void Editor::OnPreviewKeyDown(Input::KeyRoutedEventArgs const& args)
    {
        bool ctrl = IsDown(VirtualKey::Control), shift = IsDown(VirtualKey::Shift), alt = IsDown(VirtualKey::Menu);
        bool paste = (args.Key() == VirtualKey::V && ctrl && !shift && !alt) || (args.Key() == VirtualKey::Insert && shift && !ctrl && !alt);
        if (!paste || !Core::IsMarkdown(m_currentFile)) return;
        if (auto files = Platform::ClipboardFiles(); !files.empty())
        {
            args.Handled(true);
            if (!args.KeyStatus().WasKeyDown) InsertImages(files);
            return;
        }
        if (!Platform::ClipboardHasImage()) return;
        args.Handled(true);
        if (!args.KeyStatus().WasKeyDown) PasteImage();   // 按住不放時只貼一張
    }

    fire_and_forget Editor::PasteImage()
    {
        auto self = shared_from_this();
        auto file = m_currentFile;
        auto png = co_await Platform::ReadClipboardPngAsync();
        if (file != m_currentFile) co_return;   // 讀取期間切換了文件
        if (!png)
        {
            m_hooks.status(L"無法讀取剪貼簿的圖片");
            co_return;
        }
        auto markdown = Core::SavePastedImage(file, { png.data(), png.Length() });
        if (!markdown)
        {
            m_hooks.status(L"貼上圖片失敗：" + markdown.error());
            co_return;
        }
        auto const& editor = m_views.editor;
        int start = editor.SelectionStart();
        editor.SelectedText(*markdown);
        editor.Select(start + static_cast<int>(markdown->size()), 0);
        m_hooks.status(L"已貼上圖片，存到 " + (file.parent_path() / L"images").wstring());
    }
}
