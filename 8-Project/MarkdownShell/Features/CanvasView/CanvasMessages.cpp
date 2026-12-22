#include "pch.h"
#include "Features/CanvasView/CanvasView.h"
#include "Core/CanvasFiles.h"
#include "Core/FileUrl.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Core/TextFile.h"
#include "Platform/Shell.h"
#include "Ui/WebViewHost.h"
#include "Ui/XamlHelpers.h"

// CanvasView 與 Preview/canvas.js 的訊息：變更、檔案卡片的內容、檔案清單、連結。

using namespace winrt;
using namespace winrt::Microsoft::Web::WebView2::Core;
using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace Features
{
    void CanvasView::Post(JsonObject const& message)
    {
        m_views.view.CoreWebView2().PostWebMessageAsJson(message.Stringify());
    }

    void CanvasView::OnMessage(hstring const& json)
    {
        JsonObject msg{ nullptr };
        if (!JsonObject::TryParse(json, msg)) return;
        auto type = msg.GetNamedString(L"type", L"");
        if (type == L"ready")
        {
            m_ready = true;
            PostLoad();
        }
        else if (type == L"changed")
        {
            // 可能是剛切走的那份畫布送來的，所以依訊息的路徑存檔，不用 m_file
            fs::path file{ std::wstring(msg.GetNamedString(L"path", L"")) };
            if (!Core::IsCanvas(file)) return;
            if (!m_pendingFile.empty() && m_pendingFile != file) Flush();
            m_pendingFile = file;
            m_pendingText = msg.GetNamedString(L"text", L"");
            m_saveTimer.Stop();
            m_saveTimer.Start();
        }
        else if (type == L"save") Flush();
        else if (type == L"source")
        {
            Flush();
            m_hooks.showSource();
        }
        else if (type == L"link") OnLink(std::wstring(msg.GetNamedString(L"href", L"")));
        else if (std::wstring(msg.GetNamedString(L"path", L"")) != m_file.wstring()) return;   // 以下都以目前畫布的基準資料夾解析
        else if (type == L"requestFile") SendFile(std::wstring(msg.GetNamedString(L"file", L"")));
        else if (type == L"listFiles") SendFileList();
        else if (type == L"exportPng") PickExportFile();
        else if (type == L"exportReady")
        {
            CaptureExport(msg.GetNamedNumber(L"width", 0), msg.GetNamedNumber(L"height", 0), msg.GetNamedNumber(L"scale", 1));
        }
        else if (type == L"openFile")
        {
            auto name = std::wstring(msg.GetNamedString(L"file", L""));
            if (auto file = Core::ResolveCanvasFile(m_base, name)) OnLink(Core::FileToUrl(*file));
            else m_hooks.status(L"找不到檔案：" + name);
        }
    }

    // 文字中 ![[名稱]] 對應的網址，以及相對路徑的基準
    JsonObject CanvasView::RenderContext(std::wstring const& text, fs::path const& folder)
    {
        m_embeds.SetFolders(m_base, folder);
        JsonObject embeds;
        for (auto const& name : Core::FindEmbeds(text))
        {
            auto url = m_embeds.Resolve(name);
            if (!url.empty()) embeds.SetNamedValue(name, JsonValue::CreateStringValue(url));
        }
        JsonObject context;
        context.SetNamedValue(L"embeds", embeds);
        context.SetNamedValue(L"docBase", JsonValue::CreateStringValue(Core::FileToUrl(folder) + L"/"));
        return context;
    }

    void CanvasView::SendFile(std::wstring const& file)
    {
        JsonObject info;
        auto kind = L"missing";
        if (auto path = Core::ResolveCanvasFile(m_base, file))
        {
            kind = L"other";
            if (Core::IsImage(*path))
            {
                kind = L"image";
                // 網址帶修改時間：圖片被改過時網址不同，頁面才會重新載入
                auto time = Core::WriteTime(*path);
                auto version = time ? std::to_wstring(time->time_since_epoch().count()) : std::wstring();
                info.SetNamedValue(L"url", JsonValue::CreateStringValue(Core::FileToUrl(*path) + L"?v=" + version));
            }
            else if (Core::IsMarkdown(*path))
            {
                auto loaded = Core::TextFile::Load(*path);
                if (loaded.ok)
                {
                    kind = L"markdown";
                    auto text = Core::CrToLf(std::move(loaded.text));
                    info = RenderContext(text, path->parent_path());
                    info.SetNamedValue(L"text", JsonValue::CreateStringValue(text));
                }
            }
        }
        info.SetNamedValue(L"kind", JsonValue::CreateStringValue(kind));

        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"file"));
        msg.SetNamedValue(L"path", JsonValue::CreateStringValue(m_file.wstring()));
        msg.SetNamedValue(L"file", JsonValue::CreateStringValue(file));
        msg.SetNamedValue(L"info", info);
        Post(msg);
    }

    fire_and_forget CanvasView::SendFileList()
    {
        auto self = shared_from_this();
        auto base = m_base;
        auto dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        co_await winrt::resume_background();
        auto files = Core::ListCanvasFiles(base);   // 資料夾可能很大，不卡住 UI
        co_await wil::resume_foreground(dispatcher);

        JsonArray list;
        for (auto const& file : files) list.Append(JsonValue::CreateStringValue(file));
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"files"));
        msg.SetNamedValue(L"files", list);
        Post(msg);
    }

    void CanvasView::OnLink(std::wstring const& url)
    {
        if (auto file = Core::UrlToFile(url))
        {
            std::error_code ec;
            if (!fs::is_regular_file(*file, ec)) m_hooks.status(L"找不到連結的檔案：" + file->wstring());
            else if (Core::IsOpenable(*file)) m_hooks.openFile(*file);
            else Platform::OpenWithDefaultApp(*file);
        }
        else if (Core::IsWebUrl(url) || Core::Lower(url).starts_with(L"mailto:"))
        {
            m_hooks.status(Platform::LaunchUri(url) ? L"已在瀏覽器開啟：" + url : L"無法開啟連結：" + url);
        }
        else
        {
            m_hooks.status(L"不支援的連結：" + url);
        }
    }

    // 圖片：只提供畫布的基準資料夾或開啟的資料夾底下的檔案
    void CanvasView::OnResourceRequested(CoreWebView2WebResourceRequestedEventArgs const& args)
    {
        auto file = Core::UrlToFile(std::wstring(args.Request().Uri()));
        bool allowed = file && (Core::IsUnder(*file, m_base) || Core::IsUnder(*file, m_root));
        args.Response(Ui::FileResponse(m_views.view.CoreWebView2().Environment(), allowed ? *file : fs::path()));
    }
}
