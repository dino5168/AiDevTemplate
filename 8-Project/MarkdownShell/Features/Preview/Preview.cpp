#include "pch.h"
#include "Features/Preview/Preview.h"
#include "Core/FileUrl.h"
#include "Core/PathUtil.h"
#include "Core/Text.h"
#include "Platform/Shell.h"
#include "Ui/WebViewHost.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Microsoft::Web::WebView2::Core;
using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

namespace
{
    constexpr wchar_t HostName[] = L"preview.example";
    constexpr auto SaveDelay = std::chrono::milliseconds(800);
    constexpr int LiveMode = 2;
}

namespace Features
{
    std::shared_ptr<Preview> Preview::Create(Views views, Hooks hooks)
    {
        auto preview = std::shared_ptr<Preview>(new Preview(std::move(views), std::move(hooks)));
        preview->Attach();
        return preview;
    }

    Preview::Preview(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void Preview::Attach()
    {
        m_timer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
        m_timer.Interval(std::chrono::milliseconds(300));
        m_timer.IsRepeating(false);
        m_timer.Tick(Ui::Weak(this, [](Preview& self, auto&&, auto&&) { self.Update(); }));

        m_saveTimer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
        m_saveTimer.Interval(SaveDelay);
        m_saveTimer.IsRepeating(false);
        m_saveTimer.Tick(Ui::Weak(this, [](Preview& self, auto&&, auto&&) { self.Flush(); }));
    }

    fire_and_forget Preview::Initialize()
    {
        auto self = shared_from_this();
        auto weak = weak_from_this();
        Ui::WebViewSetup setup{ HostName, Platform::ExecutableFolder() / L"Preview", L"預覽" };
        auto error = co_await Ui::PrepareWebViewAsync(m_views.view, setup, [weak](std::wstring const& uri)
        {
            if (auto s = weak.lock()) s->OnLink(uri);   // 預覽頁之外的導覽改由主程式處理
        });
        if (!error.empty())
        {
            m_views.message.Text(error);
            m_views.message.Visibility(Visibility::Visible);
            m_views.view.Visibility(Visibility::Collapsed);
            co_return;
        }

        auto core = m_views.view.CoreWebView2();
        core.WebMessageReceived(Ui::Weak(this, [](Preview& s, auto&&, CoreWebView2WebMessageReceivedEventArgs const& args)
        {
            s.OnMessage(args.WebMessageAsJson());
        }));
        core.AddWebResourceRequestedFilter(std::wstring(Core::FilesPrefix) + L"*", CoreWebView2WebResourceContext::All);
        core.WebResourceRequested(Ui::Weak(this, [](Preview& s, auto&&, CoreWebView2WebResourceRequestedEventArgs const& args)
        {
            s.OnResourceRequested(args);
        }));
        core.Navigate(Ui::HomeUrl(HostName));
    }

    // 圖片等本機檔案：只提供開啟的資料夾或目前檔案所在資料夾底下的檔案
    void Preview::OnResourceRequested(CoreWebView2WebResourceRequestedEventArgs const& args)
    {
        auto file = Core::UrlToFile(std::wstring(args.Request().Uri()));
        bool allowed = file && (Core::IsUnder(*file, m_root) || Core::IsUnder(*file, m_docFolder));
        args.Response(Ui::FileResponse(m_views.view.CoreWebView2().Environment(), allowed ? *file : fs::path()));
    }

    void Preview::SetRoot(fs::path const& root)
    {
        m_root = root;
        m_embeds.SetFolders(m_root, m_docFolder);
        m_embeds.Clear();
    }

    void Preview::SetViewMode(int mode)
    {
        int previous = m_viewMode;
        if (previous == LiveMode && mode != LiveMode) Flush();   // 編輯器要拿到最新內容
        m_viewMode = mode;
        bool liveChanged = (previous == LiveMode) != (mode == LiveMode);
        if (mode != 0 && (previous == 0 || liveChanged)) Update();
        else if (mode == 1) SyncScroll();
        if (mode == 0) m_liveFile.clear();
        if (mode == LiveMode && previous == 0) PostScroll();   // 從編輯切過來：停在編輯器的位置
    }

    void Preview::Schedule()
    {
        if (!m_timer || m_viewMode == 0) return;
        m_timer.Stop();
        m_timer.Start();
    }

    void Preview::ClearCache()
    {
        m_embeds.Clear();
    }

    void Preview::Update(bool resetScroll)
    {
        auto doc = m_hooks.document();
        if (!m_pendingFile.empty() && !Core::SamePath(m_pendingFile, doc.file)) Flush();   // 已切到其他文件
        m_docFolder = doc.file.empty() ? fs::path() : doc.file.parent_path();
        m_embeds.SetFolders(m_root, m_docFolder);
        if (!m_ready || m_viewMode == 0) return;
        m_timer.Stop();

        auto text = Core::CrToLf(std::move(doc.text));
        bool live = m_viewMode == LiveMode && Core::IsMarkdown(doc.file);
        if (live && !resetScroll && doc.file == m_liveFile && text == m_liveText)
        {
            // 內容就是頁面送來的那一份：重送會蓋掉之後的輸入，只更新嵌入檔案的網址
            JsonObject context;
            context.SetNamedValue(L"type", JsonValue::CreateStringValue(L"context"));
            AddContext(context, m_pendingFile.empty() ? text : m_pendingText);
            m_views.view.CoreWebView2().PostWebMessageAsJson(context.Stringify());
            return;
        }
        // 到這裡表示內容來自頁面以外（換檔、外部修改、MCP），以它為準
        m_saveTimer.Stop();
        m_pendingFile.clear();
        m_liveFile = live ? doc.file : fs::path();
        m_liveText = live ? text : std::wstring();

        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"render"));
        msg.SetNamedValue(L"seq", JsonValue::CreateNumberValue(++m_seq));
        msg.SetNamedValue(L"path", JsonValue::CreateStringValue(doc.file.wstring()));
        msg.SetNamedValue(L"editable", JsonValue::CreateBooleanValue(live));
        msg.SetNamedValue(L"resetScroll", JsonValue::CreateBooleanValue(resetScroll));

        if (doc.file.empty())
        {
            msg.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"empty"));
            msg.SetNamedValue(L"text", JsonValue::CreateStringValue(L"從左側資料夾樹點選一個 Markdown 檔案，這裡會顯示預覽。"));
        }
        else
        {
            AddContext(msg, Core::IsMarkdown(doc.file) ? text : std::wstring());
            if (Core::IsMarkdown(doc.file))
            {
                msg.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"markdown"));
            }
            else
            {
                // 其他文字檔：以副檔名當語言做語法上色
                auto ext = Core::Lower(doc.file.extension().wstring());
                if (!ext.empty()) ext.erase(0, 1);
                msg.SetNamedValue(L"kind", JsonValue::CreateStringValue(L"code"));
                msg.SetNamedValue(L"lang", JsonValue::CreateStringValue(ext));
            }
            msg.SetNamedValue(L"text", JsonValue::CreateStringValue(text));
        }

        m_views.view.CoreWebView2().PostWebMessageAsJson(msg.Stringify());
        if (!resetScroll) SyncScroll();
    }

    // 相對路徑的基準，以及文字中 ![[名稱]] 對應的網址
    void Preview::AddContext(JsonObject const& message, std::wstring const& text)
    {
        JsonObject embeds;
        for (auto const& name : Core::FindEmbeds(text))
        {
            auto url = m_embeds.Resolve(name);
            if (!url.empty()) embeds.SetNamedValue(name, JsonValue::CreateStringValue(url));
        }
        message.SetNamedValue(L"embeds", embeds);
        message.SetNamedValue(L"docBase", JsonValue::CreateStringValue(Core::FileToUrl(m_docFolder) + L"/"));
    }

    void Preview::OnEdit(JsonObject const& message)
    {
        // 可能是剛切走的那份文件送來的，所以依訊息的路徑存檔
        fs::path file{ std::wstring(message.GetNamedString(L"path", L"")) };
        if (!Core::IsMarkdown(file)) return;
        bool current = file == m_liveFile;
        if (current && static_cast<int>(message.GetNamedNumber(L"seq", 0)) != m_seq) return;   // 送出後內容已被外部版本取代
        if (!m_pendingFile.empty() && m_pendingFile != file) Flush();
        m_pendingFile = file;
        m_pendingText = message.GetNamedString(L"text", L"");
        m_saveTimer.Stop();
        if (current) m_saveTimer.Start();
        else Flush();
    }

    bool Preview::Flush()
    {
        if (m_saveTimer) m_saveTimer.Stop();
        if (m_pendingFile.empty()) return false;
        auto file = std::exchange(m_pendingFile, {});
        auto text = std::exchange(m_pendingText, {});
        if (file == m_liveFile) m_liveText = text;
        m_hooks.saveText(file, text);
        return true;
    }

    void Preview::SyncScroll()
    {
        if (m_viewMode == 1) PostScroll();
    }

    void Preview::PostScroll()
    {
        if (!m_ready) return;
        auto ratio = m_hooks.scrollRatio();
        if (!ratio) return;
        wchar_t json[64];
        swprintf_s(json, L"{\"type\":\"scroll\",\"ratio\":%.4f}", *ratio);
        m_views.view.CoreWebView2().PostWebMessageAsJson(json);
    }

    void Preview::OnMessage(hstring const& json)
    {
        JsonObject msg{ nullptr };
        if (!JsonObject::TryParse(json, msg)) return;
        auto type = msg.GetNamedString(L"type", L"");
        if (type == L"ready")
        {
            m_ready = true;
            Update(true);
        }
        else if (type == L"edit") OnEdit(msg);
        else if (type == L"link")
        {
            OnLink(std::wstring(msg.GetNamedString(L"href", L"")));
        }
        else if (type == L"key")
        {
            auto key = msg.GetNamedString(L"key", L"");
            if (key == L"s")
            {
                if (!Flush()) m_hooks.save();
            }
            else if (key == L"1" || key == L"2" || key == L"3") m_hooks.setViewMode(key[0] - L'1');
        }
    }

    void Preview::OnLink(std::wstring const& url)
    {
        if (url.empty()) return;

        // 指向本機檔案的連結：文字檔與圖片在分頁開啟，其他檔案交給系統預設程式
        if (auto file = Core::UrlToFile(url))
        {
            std::error_code ec;
            if (!fs::exists(*file, ec)) m_hooks.status(L"找不到連結的檔案：" + file->wstring());
            else if (fs::is_directory(*file, ec)) m_hooks.status(L"連結指向資料夾：" + file->wstring());
            else if (Core::IsOpenable(*file)) m_hooks.openFile(*file);
            else Platform::OpenWithDefaultApp(*file);
            return;
        }

        auto lower = Core::Lower(url);
        if (lower.starts_with(L"http://") || lower.starts_with(L"https://") || lower.starts_with(L"mailto:"))
        {
            m_hooks.status(Platform::LaunchUri(url) ? L"已在瀏覽器開啟：" + url : L"無法開啟連結：" + url);
        }
        else
        {
            m_hooks.status(L"不支援的連結：" + url);
        }
    }
}
