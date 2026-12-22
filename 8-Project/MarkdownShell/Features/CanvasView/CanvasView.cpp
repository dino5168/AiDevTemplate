#include "pch.h"
#include "Features/CanvasView/CanvasView.h"
#include "Core/CanvasFiles.h"
#include "Core/FileUrl.h"
#include "Core/PathUtil.h"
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
    constexpr wchar_t HostName[] = L"preview.example";   // 與預覽共用 Preview 資料夾（Markdown 繪製同一套）
    constexpr auto SaveDelay = std::chrono::milliseconds(800);
}

namespace Features
{
    std::shared_ptr<CanvasView> CanvasView::Create(Views views, Hooks hooks)
    {
        auto canvas = std::shared_ptr<CanvasView>(new CanvasView(std::move(views), std::move(hooks)));
        canvas->Attach();
        return canvas;
    }

    CanvasView::CanvasView(Views views, Hooks hooks) : m_views(std::move(views)), m_hooks(std::move(hooks))
    {
    }

    void CanvasView::Attach()
    {
        m_saveTimer = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread().CreateTimer();
        m_saveTimer.Interval(SaveDelay);
        m_saveTimer.IsRepeating(false);
        m_saveTimer.Tick(Ui::Weak(this, [](CanvasView& self, auto&&, auto&&) { self.Flush(); }));

        m_views.dropZone.DragOver(Ui::Weak(this, [](CanvasView& self, auto&&, DragEventArgs const& e)
        {
            if (self.m_dragPath.empty()) return;
            e.AcceptedOperation(winrt::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy);
            auto ui = e.DragUIOverride();
            ui.Caption(L"加入 " + Core::DisplayName(self.m_dragPath));
            ui.IsCaptionVisible(true);
            ui.IsGlyphVisible(false);
            e.Handled(true);
        }));
        m_views.dropZone.Drop(Ui::Weak(this, [](CanvasView& self, auto&&, DragEventArgs const& e)
        {
            e.Handled(true);
            self.DropFile(e.GetPosition(self.m_views.view));
        }));
    }

    fire_and_forget CanvasView::Initialize()
    {
        auto self = shared_from_this();
        auto weak = weak_from_this();
        m_initializing = true;
        Ui::WebViewSetup setup{ .hostName = HostName, .folder = Platform::ExecutableFolder() / L"Preview", .label = L"畫布", .pageHandlesInput = true };
        auto error = co_await Ui::PrepareWebViewAsync(m_views.view, setup, [weak](std::wstring const& uri)
        {
            if (auto s = weak.lock()) s->OnLink(uri);
        });
        m_initializing = false;
        if (!error.empty())
        {
            ShowMessage(std::wstring(error));
            co_return;
        }

        auto core = m_views.view.CoreWebView2();
        core.WebMessageReceived(Ui::Weak(this, [](CanvasView& s, auto&&, CoreWebView2WebMessageReceivedEventArgs const& args)
        {
            s.OnMessage(args.WebMessageAsJson());
        }));
        core.AddWebResourceRequestedFilter(std::wstring(Core::FilesPrefix) + L"*", CoreWebView2WebResourceContext::All);
        core.WebResourceRequested(Ui::Weak(this, [](CanvasView& s, auto&&, CoreWebView2WebResourceRequestedEventArgs const& args)
        {
            s.OnResourceRequested(args);
        }));
        core.Navigate(L"https://" + std::wstring(HostName) + L"/canvas.html");
    }

    void CanvasView::SetRoot(fs::path const& root)
    {
        m_root = root;
        m_embeds.Clear();
    }

    void CanvasView::Show(fs::path const& file, std::wstring const& text, bool reload)
    {
        if (reload && m_pendingFile == m_file)
        {
            if (Core::SamePath(file, m_file))
            {
                // 外部版本剛載入，以它為準，不再寫入較舊的變更
                m_saveTimer.Stop();
                m_pendingFile.clear();
            }
            else
            {
                m_pendingFile = file;   // 檔案改了名稱或位置
            }
        }
        Flush();

        m_file = file;
        m_text = text;
        m_base = Core::CanvasBase(file, m_root);
        if (m_ready) PostLoad();
        else if (!m_initializing) Initialize();
    }

    void CanvasView::Clear()
    {
        Flush();
        m_file.clear();
    }

    void CanvasView::SyncText(fs::path const& file, std::wstring const& text)
    {
        // 自己存檔造成的 TextChanged 內容會等於 m_text；有待存變更時以畫布為準
        if (file != m_file || text == m_text || !m_pendingFile.empty()) return;
        m_text = text;
        if (m_ready) PostLoad();
    }

    void CanvasView::Flush()
    {
        m_saveTimer.Stop();
        if (m_pendingFile.empty()) return;
        auto file = std::exchange(m_pendingFile, {});
        auto text = std::exchange(m_pendingText, {});
        if (file == m_file) m_text = text;
        m_hooks.save(file, text);
        if (file != m_file || !m_ready || Core::FindEmbeds(text).empty()) return;
        // 文字卡片可能剛加入 ![[圖片]]：把解析到的網址送回頁面
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"context"));
        msg.SetNamedValue(L"context", RenderContext(text, m_base));
        Post(msg);
    }

    void CanvasView::PostLoad()
    {
        if (m_file.empty()) return;
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"load"));
        msg.SetNamedValue(L"path", JsonValue::CreateStringValue(m_file.wstring()));
        msg.SetNamedValue(L"text", JsonValue::CreateStringValue(m_text));
        msg.SetNamedValue(L"context", RenderContext(m_text, m_base));
        Post(msg);
    }

    void CanvasView::RefreshFiles()
    {
        m_embeds.Clear();
        if (!m_ready || m_file.empty()) return;
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"filesChanged"));
        Post(msg);
    }

    void CanvasView::BeginFileDrag(fs::path const& file)
    {
        std::error_code ec;
        if (!m_ready || m_file.empty() || !fs::is_regular_file(file, ec)) return;
        m_dragPath = file;
        m_views.dropText.Text(L"放開以加入 " + Core::DisplayName(file));
        m_views.dropZone.Visibility(Visibility::Visible);
    }

    void CanvasView::EndFileDrag()
    {
        m_dragPath.clear();
        m_views.dropZone.Visibility(Visibility::Collapsed);
    }

    void CanvasView::DropFile(winrt::Windows::Foundation::Point position)
    {
        auto path = m_dragPath;
        EndFileDrag();
        if (path.empty() || m_file.empty()) return;
        auto file = Core::CanvasFilePath(m_base, path);
        if (file.empty())
        {
            m_hooks.status(L"只能加入這個資料夾底下的檔案：" + m_base.wstring());
            return;
        }
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"dropFile"));
        msg.SetNamedValue(L"file", JsonValue::CreateStringValue(file));
        msg.SetNamedValue(L"x", JsonValue::CreateNumberValue(position.X));
        msg.SetNamedValue(L"y", JsonValue::CreateNumberValue(position.Y));
        Post(msg);
        m_views.view.Focus(FocusState::Programmatic);
    }

    void CanvasView::ShowMessage(std::wstring const& text)
    {
        m_views.message.Text(text);
        m_views.message.Visibility(Visibility::Visible);
        m_views.view.Visibility(Visibility::Collapsed);
    }
}
