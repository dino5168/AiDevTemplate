#include "pch.h"
#include "Features/Tabs/Tabs.h"
#include "Core/PathUtil.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Input;
using winrt::Windows::System::VirtualKey;
using winrt::Windows::System::VirtualKeyModifiers;
namespace fs = std::filesystem;

namespace
{
    // Obsidian 的分頁標題不顯示 .md
    std::wstring TabTitle(fs::path const& file)
    {
        if (file.empty()) return L"新分頁";
        auto ext = file.extension().wstring();
        for (auto& c : ext) c = static_cast<wchar_t>(towlower(c));
        return ext == L".md" || ext == L".markdown" ? file.stem().wstring() : file.filename().wstring();
    }
}

namespace Features
{
    std::shared_ptr<Tabs> Tabs::Create(Views views, Hooks hooks)
    {
        auto tabs = std::shared_ptr<Tabs>(new Tabs(std::move(views), std::move(hooks)));
        tabs->Attach();
        return tabs;
    }

    Tabs::Tabs(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void Tabs::Attach()
    {
        auto view = m_views.tabView;
        view.AddTabButtonClick(Ui::Weak(this, [](Tabs& self, auto&&, auto&&) { self.NewTab(); }));
        view.TabCloseRequested(Ui::Weak(this, [](Tabs& self, auto&&, TabViewTabCloseRequestedEventArgs const& args)
        {
            self.RequestClose(self.IdOf(args.Tab()));
        }));
        view.SelectionChanged(Ui::Weak(this, [](Tabs& self, auto&&, auto&&) { self.Activate(self.IdOf(self.m_views.tabView.SelectedItem())); }));

        m_views.backButton.Click(Ui::Weak(this, [](Tabs& self, auto&&, auto&&) { self.m_hooks.back(); }));
        m_views.forwardButton.Click(Ui::Weak(this, [](Tabs& self, auto&&, auto&&) { self.m_hooks.forward(); }));
        m_views.closeTabButton.Click(Ui::Weak(this, [](Tabs& self, auto&&, auto&&) { self.RequestClose(self.m_activeId); }));
        m_views.sourceButton.Click(Ui::Weak(this, [](Tabs& self, auto&&, auto&&)
        {
            self.ShowSource(self.m_activeId, unbox_value_or<bool>(self.m_views.sourceButton.IsChecked(), false));
        }));

        m_views.acceleratorHost.KeyboardAcceleratorPlacementMode(KeyboardAcceleratorPlacementMode::Hidden);   // 不要在滑鼠停留時顯示快捷鍵提示
        using M = VirtualKeyModifiers;
        AddAccelerator(VirtualKey::T, M::Control, [](Tabs& self) { self.NewTab(); });
        AddAccelerator(VirtualKey::W, M::Control, [](Tabs& self) { self.RequestClose(self.m_activeId); });
        AddAccelerator(VirtualKey::Tab, M::Control, [](Tabs& self) { self.Cycle(1); });
        AddAccelerator(VirtualKey::Tab, M::Control | M::Shift, [](Tabs& self) { self.Cycle(-1); });
        AddAccelerator(VirtualKey::Left, M::Menu, [](Tabs& self) { if (self.m_canBack) self.m_hooks.back(); });
        AddAccelerator(VirtualKey::Right, M::Menu, [](Tabs& self) { if (self.m_canForward) self.m_hooks.forward(); });
        AddAccelerator(static_cast<VirtualKey>(VK_OEM_COMMA), M::Control, [](Tabs& self) { self.ShowSettings(); });
    }

    void Tabs::AddAccelerator(VirtualKey key, VirtualKeyModifiers modifiers, std::function<void(Tabs&)> action)
    {
        KeyboardAccelerator accel;
        accel.Key(key);
        accel.Modifiers(modifiers);
        accel.Invoked(Ui::Weak(this, [action](Tabs& self, auto&&, KeyboardAcceleratorInvokedEventArgs const& args)
        {
            args.Handled(true);
            action(self);
        }));
        m_views.acceleratorHost.KeyboardAccelerators().Append(accel);
    }

    int Tabs::NewTab()
    {
        int id = Add(false);
        Select(id);
        return id;
    }

    void Tabs::ShowSettings()
    {
        for (auto const& tab : m_tabs)
        {
            if (tab.isSettings)
            {
                Select(tab.id);
                return;
            }
        }
        Select(Add(true));
    }

    int Tabs::Add(bool isSettings)
    {
        Tab tab;
        tab.id = m_nextId++;
        tab.isSettings = isSettings;
        tab.item = TabViewItem();
        tab.item.Tag(box_value(tab.id));
        if (isSettings)
        {
            FontIconSource icon;
            icon.FontFamily(Application::Current().Resources().Lookup(box_value(L"IconFont")).as<Media::FontFamily>());
            icon.Glyph(L"\uE158");
            tab.item.IconSource(icon);
        }
        UpdateHeader(tab);

        // 新分頁放在目前分頁的右邊（同 Obsidian）
        auto items = m_views.tabView.TabItems();
        uint32_t index = items.Size();
        if (auto active = Find(m_activeId))
        {
            uint32_t at = 0;
            if (items.IndexOf(active->item, at)) index = at + 1;
        }
        m_tabs.push_back(tab);
        items.InsertAt(index, tab.item);
        return tab.id;
    }

    // SelectionChanged 不保證同步觸發，這裡直接切換，呼叫端回來時 Editor 已經在新分頁
    void Tabs::Select(int id)
    {
        auto tab = Find(id);
        if (!tab) return;
        m_views.tabView.SelectedItem(tab->item);
        Activate(id);
    }

    void Tabs::RequestClose(int id)
    {
        if (auto tab = Find(id)) m_hooks.closeRequested(id, tab->isSettings);
    }

    void Tabs::Remove(int id)
    {
        auto tab = Find(id);
        if (!tab) return;
        auto items = m_views.tabView.TabItems();
        uint32_t index = 0;
        items.IndexOf(tab->item, index);

        // 先切到相鄰的分頁再移除，避免 TabView 短暫沒有選取
        if (id == m_activeId)
        {
            if (items.Size() <= 1) NewTab();
            else Select(IdOf(items.GetAt(index + 1 < items.Size() ? index + 1 : index - 1)));
        }

        tab = Find(id);   // NewTab() 可能讓 m_tabs 重新配置
        if (items.IndexOf(tab->item, index)) items.RemoveAt(index);
        std::erase_if(m_tabs, [id](Tab const& t) { return t.id == id; });
    }

    void Tabs::SetDocumentInfo(int id, fs::path const& file, bool dirty)
    {
        auto tab = Find(id);
        if (!tab || tab->isSettings) return;
        bool kindChanged = tab->file.empty() != file.empty() || Core::IsImage(tab->file) != Core::IsImage(file)
            || Core::IsPdf(tab->file) != Core::IsPdf(file) || Core::IsWebPage(tab->file) != Core::IsWebPage(file)
            || Core::IsCanvas(tab->file) != Core::IsCanvas(file);
        tab->file = file;
        tab->dirty = dirty;
        UpdateHeader(*tab);
        if (kindChanged && id == m_activeId) UpdatePanels();
    }

    void Tabs::SetHistory(bool canBack, bool canForward)
    {
        m_canBack = canBack;
        m_canForward = canForward;
        UpdatePanels();
    }

    void Tabs::ShowSource(int id, bool source)
    {
        auto tab = Find(id);
        if (!tab || tab->isSettings) return;
        tab->showSource = source;
        if (id == m_activeId) UpdatePanels();
    }

    bool Tabs::IsSettings(int id) const
    {
        auto tab = Find(id);
        return tab && tab->isSettings;
    }

    std::vector<int> Tabs::DocumentIds() const
    {
        std::vector<int> ids;
        for (auto const& item : m_views.tabView.TabItems())
        {
            int id = IdOf(item);
            if (id != 0 && !IsSettings(id)) ids.push_back(id);
        }
        return ids;
    }

    Tabs::Tab* Tabs::Find(int id)
    {
        auto it = std::ranges::find(m_tabs, id, &Tab::id);
        return it == m_tabs.end() ? nullptr : &*it;
    }

    Tabs::Tab const* Tabs::Find(int id) const
    {
        auto it = std::ranges::find(m_tabs, id, &Tab::id);
        return it == m_tabs.end() ? nullptr : &*it;
    }

    int Tabs::IdOf(winrt::Windows::Foundation::IInspectable const& item) const
    {
        auto element = item.try_as<FrameworkElement>();
        if (!element || !element.Tag()) return 0;
        return unbox_value_or<int>(element.Tag(), 0);
    }

    void Tabs::Activate(int id)
    {
        if (id == 0 || id == m_activeId) return;
        m_activeId = id;
        bool isSettings = IsSettings(id);
        UpdatePanels();
        m_hooks.activated(id, isSettings);
    }

    void Tabs::UpdateHeader(Tab const& tab)
    {
        auto title = tab.isSettings ? std::wstring(L"設定") : TabTitle(tab.file);
        tab.item.Header(box_value(tab.dirty ? L"● " + title : title));
        ToolTipService::SetToolTip(tab.item, box_value(tab.file.empty() ? title : tab.file.wstring()));
    }

    void Tabs::UpdatePanels()
    {
        auto tab = Find(m_activeId);
        if (!tab) return;
        bool settings = tab->isSettings;
        bool document = !settings && !tab->file.empty();
        bool image = document && Core::IsImage(tab->file);
        bool pdf = document && Core::IsPdf(tab->file);
        bool web = document && Core::IsWebPage(tab->file);
        bool canvas = document && Core::IsCanvas(tab->file);
        bool source = (web || canvas) && tab->showSource;   // 顯示原始碼時跟一般文字檔一樣
        bool text = document && !image && !pdf && (source || !(web || canvas));
        bool newTab = !settings && tab->file.empty();
        auto show = [](UIElement const& element, bool visible) { element.Visibility(visible ? Visibility::Visible : Visibility::Collapsed); };

        show(m_views.documentPanel, text);
        show(m_views.imagePanel, image);
        show(m_views.pdfPanel, pdf);
        show(m_views.webPanel, web && !source);
        show(m_views.canvasPanel, canvas && !source);
        show(m_views.newTabPanel, newTab);
        show(m_views.settingsPanel, settings);
        show(m_views.documentHeader, document);
        show(m_views.modeButtons, text);
        show(m_views.webButtons, web && !source);
        show(m_views.sourceButton, web || canvas);
        m_views.sourceButton.IsChecked(source);
        show(m_views.pageTitle, !document);
        m_views.pageTitle.Text(settings ? L"設定" : L"新分頁");
        m_views.backButton.IsEnabled(!settings && m_canBack);
        m_views.forwardButton.IsEnabled(!settings && m_canForward);
    }

    void Tabs::Cycle(int step)
    {
        auto items = m_views.tabView.TabItems();
        int count = static_cast<int>(items.Size());
        if (count < 2) return;
        int index = m_views.tabView.SelectedIndex();
        Select(IdOf(items.GetAt(((index + step) % count + count) % count)));
    }
}
