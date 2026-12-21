#include "pch.h"
#include "Features/SettingsPage/SettingsPage.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace
{
    // 用 XamlReader 建立需要 {ThemeResource} 的元素：切換深淺色時顏色才會跟著變
    template <typename T>
    T LoadXaml(std::wstring const& xaml)
    {
        return Markup::XamlReader::Load(xaml).as<T>();
    }

    constexpr wchar_t const* Ns = L" xmlns='http://schemas.microsoft.com/winfx/2006/xaml/presentation' ";
}

namespace Features
{
    std::shared_ptr<SettingsPage> SettingsPage::Create(Views views, Hooks hooks, Platform::Settings const& settings)
    {
        auto page = std::shared_ptr<SettingsPage>(new SettingsPage(std::move(views), std::move(hooks), settings));
        page->Build();
        return page;
    }

    SettingsPage::SettingsPage(Views views, Hooks hooks, Platform::Settings const& settings)
        : m_views(std::move(views)), m_hooks(std::move(hooks)), m_settings(settings)
    {
    }

    void SettingsPage::Build()
    {
        auto root = LoadXaml<Grid>(std::wstring(L"<Grid") + Ns + L">"
            L"<Grid.ColumnDefinitions><ColumnDefinition Width='220'/><ColumnDefinition Width='*'/></Grid.ColumnDefinitions>"
            L"<Border Padding='8,16' BorderThickness='0,0,1,0' BorderBrush='{ThemeResource DividerStrokeColorDefaultBrush}'>"
            L"<ListView SelectionMode='Single'/></Border>"
            L"<ScrollViewer Grid.Column='1' Padding='40,24' HorizontalScrollMode='Disabled'/>"
            L"</Grid>");
        m_nav = root.Children().GetAt(0).as<Border>().Child().as<ListView>();
        m_scroller = root.Children().GetAt(1).as<ScrollViewer>();
        m_views.host.Children().Append(root);

        BuildGeneral();
        BuildEditor();
        BuildTerminal();
        BuildAgent();

        for (auto const& section : m_sections)
        {
            StackPanel item;
            item.Orientation(Orientation::Horizontal);
            item.Spacing(10);
            item.Children().Append(Ui::MakeIcon(section.glyph));
            TextBlock text;
            text.Text(section.name);
            item.Children().Append(text);
            m_nav.Items().Append(item);
        }
        m_nav.SelectionChanged(Ui::Weak(this, [](SettingsPage& self, auto&&, auto&&) { self.ShowSection(self.m_nav.SelectedIndex()); }));
        m_nav.SelectedIndex(0);
        ShowSection(0);
    }

    void SettingsPage::ShowSection(int index)
    {
        if (index < 0 || index >= static_cast<int>(m_sections.size())) return;
        m_scroller.Content(m_sections[index].panel);
        m_scroller.ChangeView(nullptr, winrt::Windows::Foundation::IReference<double>(0.0), nullptr, true);
    }

    void SettingsPage::Changed()
    {
        m_hooks.changed(m_settings);
    }

    SettingsPage::Panel SettingsPage::AddSection(std::wstring const& name, wchar_t const* glyph)
    {
        StackPanel panel;
        panel.MaxWidth(760);
        panel.HorizontalAlignment(HorizontalAlignment::Left);
        TextBlock title;
        title.Text(name);
        title.FontSize(22);
        title.FontWeight(winrt::Microsoft::UI::Text::FontWeights::SemiBold());
        title.Margin({ 0, 0, 0, 12 });
        panel.Children().Append(title);
        m_sections.push_back({ name, glyph, panel });
        return panel;
    }

    void SettingsPage::AddHeading(Panel const& panel, std::wstring const& text)
    {
        TextBlock heading;
        heading.Text(text);
        heading.FontSize(15);
        heading.FontWeight(winrt::Microsoft::UI::Text::FontWeights::SemiBold());
        heading.Margin({ 0, 20, 0, 6 });
        panel.Children().Append(heading);
    }

    void SettingsPage::AddRow(Panel const& panel, std::wstring const& name, std::wstring const& description, FrameworkElement const& control)
    {
        auto row = LoadXaml<Grid>(std::wstring(L"<Grid") + Ns + L"Padding='0,14' ColumnSpacing='32' MinWidth='560' "
            L"BorderThickness='0,1,0,0' BorderBrush='{ThemeResource DividerStrokeColorDefaultBrush}'>"
            L"<Grid.ColumnDefinitions><ColumnDefinition Width='*'/><ColumnDefinition Width='Auto'/></Grid.ColumnDefinitions>"
            L"<StackPanel VerticalAlignment='Center' Spacing='3'>"
            L"<TextBlock TextWrapping='Wrap'/>"
            L"<TextBlock FontSize='12' TextWrapping='Wrap' Foreground='{ThemeResource TextFillColorSecondaryBrush}'/>"
            L"</StackPanel></Grid>");
        auto texts = row.Children().GetAt(0).as<StackPanel>().Children();
        texts.GetAt(0).as<TextBlock>().Text(name);
        auto desc = texts.GetAt(1).as<TextBlock>();
        desc.Text(description);
        if (description.empty()) desc.Visibility(Visibility::Collapsed);

        control.VerticalAlignment(VerticalAlignment::Center);
        control.HorizontalAlignment(HorizontalAlignment::Right);
        Grid::SetColumn(control, 1);
        row.Children().Append(control);
        panel.Children().Append(row);
    }

    void SettingsPage::AddToggle(Panel const& panel, std::wstring const& name, std::wstring const& description, bool Platform::Settings::* field)
    {
        ToggleSwitch toggle;
        toggle.OnContent(box_value(L""));
        toggle.OffContent(box_value(L""));
        toggle.MinWidth(0);
        toggle.IsOn(m_settings.*field);
        toggle.Toggled(Ui::Weak(this, [field](SettingsPage& self, winrt::Windows::Foundation::IInspectable const& sender, auto&&)
        {
            self.m_settings.*field = sender.as<ToggleSwitch>().IsOn();
            self.Changed();
        }));
        AddRow(panel, name, description, toggle);
    }

    void SettingsPage::AddButton(Panel const& panel, std::wstring const& name, std::wstring const& description, std::wstring const& label,
        std::function<void()> action)
    {
        Button button;
        button.Content(box_value(label));
        button.Click(Ui::Weak(this, [action = std::move(action)](SettingsPage&, auto&&, auto&&) { action(); }));
        AddRow(panel, name, description, button);
    }

    void SettingsPage::AddChoice(Panel const& panel, std::wstring const& name, std::wstring const& description,
        std::vector<std::wstring> labels, std::function<int(Platform::Settings const&)> get, std::function<void(Platform::Settings&, int)> set)
    {
        ComboBox combo;
        combo.MinWidth(180);
        for (auto const& label : labels) combo.Items().Append(box_value(label));
        combo.SelectedIndex(std::clamp(get(m_settings), 0, static_cast<int>(labels.size()) - 1));
        combo.SelectionChanged(Ui::Weak(this, [set](SettingsPage& self, winrt::Windows::Foundation::IInspectable const& sender, auto&&)
        {
            int index = sender.as<ComboBox>().SelectedIndex();
            if (index < 0) return;
            set(self.m_settings, index);
            self.Changed();
        }));
        AddRow(panel, name, description, combo);
    }

    void SettingsPage::AddText(Panel const& panel, std::wstring const& name, std::wstring const& description,
        std::wstring Platform::Settings::* field, std::wstring const& placeholder, double width)
    {
        TextBox box;
        box.Width(width);
        box.Text(m_settings.*field);
        box.PlaceholderText(placeholder);
        box.IsSpellCheckEnabled(false);
        // 打字時不套用，離開輸入框或按 Enter 才套用
        auto commit = [field](SettingsPage& self, winrt::Windows::Foundation::IInspectable const& sender)
        {
            std::wstring value{ sender.as<TextBox>().Text() };
            if (value == self.m_settings.*field) return;
            self.m_settings.*field = value;
            self.Changed();
        };
        box.LostFocus(Ui::Weak(this, [commit](SettingsPage& self, winrt::Windows::Foundation::IInspectable const& sender, auto&&) { commit(self, sender); }));
        box.KeyDown(Ui::Weak(this, [commit](SettingsPage& self, winrt::Windows::Foundation::IInspectable const& sender, Input::KeyRoutedEventArgs const& e)
        {
            if (e.Key() != winrt::Windows::System::VirtualKey::Enter) return;
            e.Handled(true);
            commit(self, sender);
        }));
        AddRow(panel, name, description, box);
    }

    void SettingsPage::AddNumber(Panel const& panel, std::wstring const& name, std::wstring const& description,
        double Platform::Settings::* field, double min, double max)
    {
        NumberBox box;
        box.Minimum(min);
        box.Maximum(max);
        box.Value(m_settings.*field);
        box.SpinButtonPlacementMode(NumberBoxSpinButtonPlacementMode::Inline);
        box.SmallChange(1);
        box.MinWidth(130);
        box.ValueChanged(Ui::Weak(this, [field, min, max](SettingsPage& self, NumberBox const& sender, NumberBoxValueChangedEventArgs const& args)
        {
            double value = args.NewValue();
            if (std::isnan(value))
            {
                sender.Value(self.m_settings.*field);   // 清空輸入框時還原
                return;
            }
            value = std::clamp(std::round(value), min, max);
            if (value == self.m_settings.*field) return;
            self.m_settings.*field = value;
            self.Changed();
        }));
        AddRow(panel, name, description, box);
    }
}
