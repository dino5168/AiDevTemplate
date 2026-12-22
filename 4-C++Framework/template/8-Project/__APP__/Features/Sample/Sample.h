#pragma once
// 職責：示範 Feature 的固定寫法（Views、Hooks、Create／Attach、協程）；有自己的功能後可刪除。
// 依賴：Ui/Dialog、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include <functional>
#include <memory>
#include <string>

namespace Features
{
    class Sample : public std::enable_shared_from_this<Sample>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::TextBox input{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::Button clearButton{ nullptr };
        };
        struct Hooks
        {
            std::function<void(std::wstring const&)> status;
            std::function<void(std::wstring const&)> textChanged;
        };

        static std::shared_ptr<Sample> Create(Views views, Hooks hooks, std::wstring const& text);

    private:
        Sample(Views views, Hooks hooks);
        void Attach();   // 訂閱事件；Create() 在建立 shared_ptr 之後呼叫
        winrt::fire_and_forget ClearAsync();

        Views m_views;
        Hooks m_hooks;
    };
}
