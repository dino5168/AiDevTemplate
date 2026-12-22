#include "pch.h"
#include "Features/Sample/Sample.h"
#include "Ui/Dialog.h"
#include "Ui/XamlHelpers.h"

using namespace winrt::Microsoft::UI::Xaml::Controls;

namespace Features
{
    std::shared_ptr<Sample> Sample::Create(Views views, Hooks hooks, std::wstring const& text)
    {
        auto self = std::shared_ptr<Sample>(new Sample(std::move(views), std::move(hooks)));
        self->m_views.input.Text(text);   // 先還原再訂閱，避免把還原當成使用者輸入
        self->Attach();
        return self;
    }

    Sample::Sample(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks)) {}

    void Sample::Attach()
    {
        m_views.input.TextChanged(Ui::Weak(this, [](Sample& self, auto&&...)
        {
            std::wstring text(self.m_views.input.Text());
            self.m_hooks.textChanged(text);
            self.m_hooks.status(L"字數：" + std::to_wstring(text.size()));
        }));
        m_views.clearButton.Click(Ui::Weak(this, [](Sample& self, auto&&...) { self.ClearAsync(); }));
    }

    winrt::fire_and_forget Sample::ClearAsync()
    {
        auto self = shared_from_this();   // 對話框開著時保住物件
        if (m_views.input.Text().empty() || Ui::IsDialogOpen()) co_return;

        auto result = co_await Ui::ShowDialogAsync(m_views.input.XamlRoot(),
            { .title = L"清除文字", .content = L"確定要清除輸入的文字嗎？", .primary = L"清除", .close = L"取消" });
        if (result == ContentDialogResult::Primary) m_views.input.Text(L"");
    }
}
