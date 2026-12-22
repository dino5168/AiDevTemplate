#include "pch.h"
#include "Platform/ClipboardImage.h"

#include <winrt/Windows.Graphics.Imaging.h>

using namespace winrt;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Graphics::Imaging;
using namespace winrt::Windows::Storage::Streams;

namespace Platform
{
    namespace
    {
        constexpr wchar_t PngFormat[] = L"PNG";   // 瀏覽器、剪取工具等程式另外提供的原始 PNG

        winrt::Windows::Foundation::IAsyncOperation<IBuffer> ReadAllAsync(IRandomAccessStream stream)
        {
            auto size = static_cast<uint32_t>(stream.Size());
            co_return co_await stream.GetInputStreamAt(0).ReadAsync(Buffer(size), size, InputStreamOptions::None);
        }
    }

    bool ClipboardHasImage()
    {
        try
        {
            auto content = Clipboard::GetContent();
            return !content.Contains(StandardDataFormats::Text())
                && (content.Contains(StandardDataFormats::Bitmap()) || content.Contains(PngFormat));
        }
        catch (hresult_error const&)
        {
            return false;   // 剪貼簿被其他程式佔用
        }
    }

    winrt::Windows::Foundation::IAsyncOperation<IBuffer> ReadClipboardPngAsync()
    {
        try
        {
            auto content = Clipboard::GetContent();
            if (content.Contains(PngFormat))
            {
                auto data = co_await content.GetDataAsync(PngFormat);
                if (auto stream = data.try_as<IRandomAccessStream>(); stream && stream.Size() > 0) co_return co_await ReadAllAsync(stream);
            }
            if (!content.Contains(StandardDataFormats::Bitmap())) co_return nullptr;

            auto reference = co_await content.GetBitmapAsync();
            auto decoder = co_await BitmapDecoder::CreateAsync(co_await reference.OpenReadAsync());
            // 許多程式的 DIB 沒有填 alpha（全為 0），照用會變成整張透明
            auto bitmap = co_await decoder.GetSoftwareBitmapAsync(BitmapPixelFormat::Bgra8, BitmapAlphaMode::Ignore);
            InMemoryRandomAccessStream png;
            auto encoder = co_await BitmapEncoder::CreateAsync(BitmapEncoder::PngEncoderId(), png);
            encoder.SetSoftwareBitmap(bitmap);
            co_await encoder.FlushAsync();
            co_return co_await ReadAllAsync(png);
        }
        catch (hresult_error const&)
        {
            co_return nullptr;
        }
    }
}
