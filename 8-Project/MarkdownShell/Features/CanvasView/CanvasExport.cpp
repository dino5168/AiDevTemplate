#include "pch.h"
#include "Features/CanvasView/CanvasView.h"
#include "Core/BinaryFile.h"
#include "Platform/Shell.h"

#include <winrt/Windows.Security.Cryptography.h>

// CanvasView 匯出 PNG：選檔 → 頁面排成整份內容（canvas-export.js）→ 以 DevTools 協定擷取 → 寫檔。
// 不用 CapturePreviewAsync：它只能擷取視窗中看得到的部分，也不能指定解析度。

using namespace winrt;
using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace Features
{
    fire_and_forget CanvasView::PickExportFile()
    {
        auto self = shared_from_this();
        auto canvas = m_file;
        // 離開 WebMessageReceived 再開對話框：在 WebView2 的事件中跑 modal 訊息迴圈會卡住它的其他事件
        co_await wil::resume_foreground(winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread());
        if (canvas != m_file) co_return;

        auto suggested = canvas;
        suggested.replace_extension(L".png");
        auto picked = Platform::PickSaveFile(m_views.owner, suggested, L"匯出成 PNG", L"PNG 圖片");
        if (!picked)
        {
            m_hooks.status(picked.error());
            co_return;
        }
        if (!*picked || canvas != m_file) co_return;

        m_exportPath = **picked;
        m_hooks.status(L"正在匯出 PNG…");
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"export"));
        Post(msg);
    }

    fire_and_forget CanvasView::CaptureExport(double width, double height, double scale)
    {
        auto self = shared_from_this();
        auto target = std::exchange(m_exportPath, {});
        if (target.empty()) co_return;

        std::wstring result;
        try
        {
            JsonObject clip;
            clip.SetNamedValue(L"x", JsonValue::CreateNumberValue(0));
            clip.SetNamedValue(L"y", JsonValue::CreateNumberValue(0));
            clip.SetNamedValue(L"width", JsonValue::CreateNumberValue(width));
            clip.SetNamedValue(L"height", JsonValue::CreateNumberValue(height));
            clip.SetNamedValue(L"scale", JsonValue::CreateNumberValue(scale));
            JsonObject params;
            params.SetNamedValue(L"format", JsonValue::CreateStringValue(L"png"));
            params.SetNamedValue(L"captureBeyondViewport", JsonValue::CreateBooleanValue(true));
            params.SetNamedValue(L"clip", clip);

            auto json = co_await m_views.view.CoreWebView2().CallDevToolsProtocolMethodAsync(L"Page.captureScreenshot", params.Stringify());
            auto png = winrt::Windows::Security::Cryptography::CryptographicBuffer::DecodeFromBase64String(JsonObject::Parse(json).GetNamedString(L"data"));
            auto written = Core::WriteBinaryFile(target, { png.data(), png.Length() });
            result = written ? L"已匯出：" + target.wstring() : L"無法匯出 PNG：" + written.error();
        }
        catch (hresult_error const& e)
        {
            result = L"無法匯出 PNG：" + std::wstring(e.message());
        }

        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"exportDone"));
        Post(msg);
        m_hooks.status(result);
    }
}
