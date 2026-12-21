#pragma once
// 職責：Content 區的「設定」分頁（Obsidian 風格：左側分類、右側設定列）。SettingsPage.cpp：版面與控制項；
//       SettingsPageItems.cpp：各分類的設定項目。改了立即透過 Hook 通知（由 App 套用並存檔）。
// 依賴：Platform/Settings、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include "Platform/Settings.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Features
{
    class SettingsPage : public std::enable_shared_from_this<SettingsPage>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::Grid host{ nullptr };   // 設定頁內容放這裡
        };

        struct Hooks
        {
            std::function<void(Platform::Settings const&)> changed;   // 只有偏好欄位有意義（見 Settings::AssignPreferences）
            std::function<void()> openToolsFolder;                    // 開啟 MCP 的 Lua 工具資料夾
        };

        static std::shared_ptr<SettingsPage> Create(Views views, Hooks hooks, Platform::Settings const& settings);

    private:
        using Panel = winrt::Microsoft::UI::Xaml::Controls::StackPanel;
        struct Section
        {
            std::wstring name;
            wchar_t const* glyph;
            Panel panel{ nullptr };
        };

        SettingsPage(Views views, Hooks hooks, Platform::Settings const& settings);
        void Build();
        void ShowSection(int index);
        void Changed();

        // SettingsPage.cpp：設定列
        Panel AddSection(std::wstring const& name, wchar_t const* glyph);
        void AddHeading(Panel const& panel, std::wstring const& text);
        void AddRow(Panel const& panel, std::wstring const& name, std::wstring const& description, winrt::Microsoft::UI::Xaml::FrameworkElement const& control);
        void AddToggle(Panel const& panel, std::wstring const& name, std::wstring const& description, bool Platform::Settings::* field);
        void AddChoice(Panel const& panel, std::wstring const& name, std::wstring const& description,
            std::vector<std::wstring> labels, std::function<int(Platform::Settings const&)> get, std::function<void(Platform::Settings&, int)> set);
        void AddText(Panel const& panel, std::wstring const& name, std::wstring const& description, std::wstring Platform::Settings::* field,
            std::wstring const& placeholder, double width = 280);
        void AddNumber(Panel const& panel, std::wstring const& name, std::wstring const& description, double Platform::Settings::* field, double min, double max);
        void AddButton(Panel const& panel, std::wstring const& name, std::wstring const& description, std::wstring const& label, std::function<void()> action);

        // SettingsPageItems.cpp
        void BuildGeneral();
        void BuildEditor();
        void BuildTerminal();
        void BuildAgent();

        Views m_views;
        Hooks m_hooks;
        Platform::Settings m_settings;
        std::vector<Section> m_sections;
        winrt::Microsoft::UI::Xaml::Controls::ListView m_nav{ nullptr };
        winrt::Microsoft::UI::Xaml::Controls::ScrollViewer m_scroller{ nullptr };
    };
}
