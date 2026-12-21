#include "pch.h"
#include "Features/ImageViewer/ImageViewer.h"
#include "Core/BinaryFile.h"
#include "Ui/XamlHelpers.h"

#include <winrt/Microsoft.UI.Xaml.Media.Imaging.h>
#include <format>

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::UI::Xaml::Controls;
using namespace winrt::Microsoft::UI::Xaml::Media::Imaging;
namespace fs = std::filesystem;

namespace Features
{
    namespace
    {
        constexpr float MinZoom = 0.1f;    // ScrollViewer 允許的範圍是 0.1～10，超出會丟 E_INVALIDARG
        constexpr float MaxZoom = 10.0f;

        std::wstring SizeText(std::uintmax_t bytes)
        {
            if (bytes < 1024) return std::format(L"{} B", bytes);
            if (bytes < 1024 * 1024) return std::format(L"{:.1f} KB", bytes / 1024.0);
            return std::format(L"{:.1f} MB", bytes / (1024.0 * 1024.0));
        }
    }

    std::shared_ptr<ImageViewer> ImageViewer::Create(Views views, Hooks hooks)
    {
        auto viewer = std::shared_ptr<ImageViewer>(new ImageViewer(std::move(views), std::move(hooks)));
        viewer->Attach();
        return viewer;
    }

    ImageViewer::ImageViewer(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void ImageViewer::Attach()
    {
        auto scroller = m_views.scroller;
        scroller.ZoomMode(ZoomMode::Enabled);
        scroller.MinZoomFactor(MinZoom);
        scroller.MaxZoomFactor(MaxZoom);

        // 視窗大小改變、或新圖片排版完成（ScrollViewer 的範圍更新後縮放才有效）時，重新符合視窗
        auto refit = Ui::Weak(this, [](ImageViewer& self, auto&&, auto&&)
        {
            if (self.m_fit) self.Fit();
        });
        scroller.SizeChanged(refit);
        m_views.image.SizeChanged(refit);
        scroller.ViewChanged(Ui::Weak(this, [](ImageViewer& self, auto&&, ScrollViewerViewChangedEventArgs const& args)
        {
            if (args.IsIntermediate()) return;
            if (std::abs(self.m_views.scroller.ZoomFactor() - self.m_fitFactor) > 0.001f) self.m_fit = false;   // 使用者自己縮放過
            self.UpdateInfo();
        }));
        scroller.DoubleTapped(Ui::Weak(this, [](ImageViewer& self, auto&&, auto&&)
        {
            if (self.m_pixelWidth == 0) return;
            if (self.m_fit && self.m_fitFactor < 1.0f) self.ZoomTo(1.0f);
            else self.Fit();
        }));
    }

    void ImageViewer::Show(fs::path const& path, bool reload)
    {
        if (!reload && path == m_path) return;
        m_path = path;
        Load(path);
    }

    void ImageViewer::Clear()
    {
        ++m_loadId;
        m_path.clear();
        m_pixelWidth = m_pixelHeight = 0;
        m_views.image.Source(nullptr);
        m_views.info.Visibility(Visibility::Collapsed);
        m_views.message.Visibility(Visibility::Collapsed);
    }

    fire_and_forget ImageViewer::Load(fs::path path)
    {
        auto self = shared_from_this();
        int id = ++m_loadId;
        auto dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();

        co_await winrt::resume_background();
        auto bytes = Core::ReadBinaryFile(path);   // 讀進記憶體，不鎖住檔案（樹可以照常改名、刪除）
        co_await wil::resume_foreground(dispatcher);
        if (id != m_loadId) co_return;

        if (!bytes)
        {
            m_views.image.Source(nullptr);
            ShowMessage(L"無法開啟：" + bytes.error());
            co_return;
        }
        m_fileSize = bytes->size();

        try
        {
            winrt::Windows::Storage::Streams::InMemoryRandomAccessStream stream;
            winrt::Windows::Storage::Streams::DataWriter writer(stream);
            writer.WriteBytes(*bytes);
            co_await writer.StoreAsync();
            writer.DetachStream();
            stream.Seek(0);

            BitmapImage bitmap;
            bitmap.ImageOpened(Ui::Weak(this, [id](ImageViewer& s, auto&&, auto&&)
            {
                if (id == s.m_loadId) s.OnOpened();
            }));
            bitmap.ImageFailed(Ui::Weak(this, [id](ImageViewer& s, auto&&, auto&&)
            {
                if (id == s.m_loadId) s.ShowMessage(L"無法顯示這張圖片（格式不支援或檔案損毀）");
            }));
            m_views.image.Source(bitmap);
            co_await bitmap.SetSourceAsync(stream);
        }
        catch (winrt::hresult_error const&)
        {
            if (id == m_loadId) ShowMessage(L"無法顯示這張圖片（格式不支援或檔案損毀）");
        }
    }

    void ImageViewer::OnOpened()
    {
        auto bitmap = m_views.image.Source().try_as<BitmapImage>();
        if (!bitmap) return;
        m_views.message.Visibility(Visibility::Collapsed);
        m_pixelWidth = bitmap.PixelWidth();
        m_pixelHeight = bitmap.PixelHeight();

        // 1 個影像像素 = 1 個螢幕像素，100% 才是真實大小
        double scale = m_views.image.XamlRoot() ? m_views.image.XamlRoot().RasterizationScale() : 1.0;
        m_views.image.Width(m_pixelWidth / scale);
        m_views.image.Height(m_pixelHeight / scale);

        m_fit = true;
        winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().TryEnqueue(
            winrt::Microsoft::UI::Dispatching::DispatcherQueuePriority::Low, Ui::Weak(this, [](ImageViewer& s) { s.Fit(); }));
        m_hooks.status(std::format(L"{}（{} × {} px，{}）", m_path.filename().wstring(), m_pixelWidth, m_pixelHeight, SizeText(m_fileSize)));
    }

    void ImageViewer::ShowMessage(std::wstring const& text)
    {
        m_pixelWidth = m_pixelHeight = 0;
        m_views.info.Visibility(Visibility::Collapsed);
        m_views.message.Text(text);
        m_views.message.Visibility(Visibility::Visible);
        m_hooks.status(m_path.filename().wstring() + L"：" + text);
    }

    void ImageViewer::Fit()
    {
        double width = m_views.image.Width();
        double height = m_views.image.Height();
        double viewWidth = m_views.scroller.ActualWidth();
        double viewHeight = m_views.scroller.ActualHeight();
        if (m_pixelWidth == 0 || !(width > 0) || !(height > 0) || viewWidth <= 0 || viewHeight <= 0) return;

        // 只縮小不放大：小圖維持原尺寸
        double factor = std::min({ 1.0, viewWidth / width, viewHeight / height });
        m_fitFactor = std::clamp(static_cast<float>(factor), MinZoom, MaxZoom);
        m_fit = true;
        m_views.scroller.ChangeView(0.0, 0.0, m_fitFactor, true);
        UpdateInfo();
    }

    void ImageViewer::ZoomTo(float factor)
    {
        m_fit = false;
        m_views.scroller.ChangeView(nullptr, nullptr, std::clamp(factor, MinZoom, MaxZoom), true);
    }

    void ImageViewer::UpdateInfo()
    {
        if (m_pixelWidth == 0) return;
        int percent = static_cast<int>(std::lround(m_views.scroller.ZoomFactor() * 100));
        m_views.info.Text(std::format(L"{} × {} · {} · {}%", m_pixelWidth, m_pixelHeight, SizeText(m_fileSize), percent));
        m_views.info.Visibility(Visibility::Visible);
    }
}
