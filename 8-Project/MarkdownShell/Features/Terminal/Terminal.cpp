#include "pch.h"
#include "Features/Terminal/Terminal.h"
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
    constexpr wchar_t HostName[] = L"terminal.example";
}

namespace Features
{
    std::shared_ptr<Terminal> Terminal::Create(Views views, Hooks hooks, Platform::Settings const& settings)
    {
        auto terminal = std::shared_ptr<Terminal>(new Terminal(std::move(views), std::move(hooks), settings));
        terminal->Attach();
        return terminal;
    }

    Terminal::Terminal(Views views, Hooks hooks, Platform::Settings const& settings)
        : m_views(std::move(views)), m_hooks(std::move(hooks)), m_settings(settings)
    {
    }

    void Terminal::Attach()
    {
        m_dispatcher = winrt::Microsoft::UI::Dispatching::DispatcherQueue::GetForCurrentThread();
        m_views.clearButton.Click(Ui::Weak(this, [](Terminal& self, auto&&, auto&&)
        {
            self.Post(L"{\"type\":\"clear\"}");
            self.m_views.view.Focus(FocusState::Programmatic);
        }));
        m_views.restartButton.Click(Ui::Weak(this, [](Terminal& self, auto&&, auto&&) { self.RestartShell(); }));

        // 放置區只在檔案樹拖曳時顯示（WebView2 不會把拖放交給 XAML）；接受 Copy，樹不會搬動節點
        m_views.dropZone.DragOver(Ui::Weak(this, [](Terminal& self, auto&&, DragEventArgs const& e)
        {
            if (self.m_dragPath.empty()) return;
            e.AcceptedOperation(winrt::Windows::ApplicationModel::DataTransfer::DataPackageOperation::Copy);
            auto ui = e.DragUIOverride();
            ui.Caption(L"插入 @" + Core::DisplayName(self.m_dragPath));
            ui.IsCaptionVisible(true);
            ui.IsGlyphVisible(false);
            e.Handled(true);
        }));
        m_views.dropZone.Drop(Ui::Weak(this, [](Terminal& self, auto&&, DragEventArgs const& e)
        {
            e.Handled(true);
            self.DropFile();
        }));
    }

    void Terminal::BeginFileDrag(fs::path const& path)
    {
        if (m_views.view.Visibility() != Visibility::Visible) return;   // WebView2 無法載入
        m_dragPath = path;
        m_views.dropText.Text(L"放開以插入 @" + Core::DisplayName(path));
        m_views.dropZone.Visibility(Visibility::Visible);
    }

    void Terminal::EndFileDrag()
    {
        m_dragPath.clear();
        m_views.dropZone.Visibility(Visibility::Collapsed);
    }

    void Terminal::DropFile()
    {
        auto path = m_dragPath.wstring();
        EndFileDrag();
        if (path.empty() || m_shellExited) return;
        // 路徑有空白時加引號；用貼上（bracketed paste）送出，claude 的 @ 補全選單不會吃掉後續的 Enter
        auto mention = path.find(L' ') == std::wstring::npos ? L"@" + path : L"@\"" + path + L"\"";
        PostText(L"paste", mention + L" ");
        Focus();
    }

    fire_and_forget Terminal::Initialize()
    {
        auto self = shared_from_this();
        Ui::WebViewSetup setup{ HostName, Platform::ExecutableFolder() / L"Terminal", L"終端機", true };
        auto error = co_await Ui::PrepareWebViewAsync(m_views.view, setup, [](std::wstring const& uri)
        {
            if (Core::IsWebUrl(uri)) Platform::OpenUrl(uri);
        });
        if (!error.empty())
        {
            m_views.message.Text(error);
            m_views.message.Visibility(Visibility::Visible);
            m_views.view.Visibility(Visibility::Collapsed);
            co_return;
        }

        auto core = m_views.view.CoreWebView2();
        core.WebMessageReceived(Ui::Weak(this, [](Terminal& s, auto&&, CoreWebView2WebMessageReceivedEventArgs const& args)
        {
            s.OnMessage(args.WebMessageAsJson());
        }));
        // 頁面行程當掉時重新載入；shell 還在執行，載入後只會重新同步大小
        core.ProcessFailed(Ui::Weak(this, [](Terminal& s, auto&&, auto&&)
        {
            s.m_ready = false;
            if (auto c = s.m_views.view.CoreWebView2()) c.Reload();
        }));
        core.Navigate(Ui::HomeUrl(HostName));
    }

    void Terminal::Stop()
    {
        m_shell.Stop();
    }

    void Terminal::Post(hstring const& json)
    {
        if (auto core = m_views.view.CoreWebView2()) core.PostWebMessageAsJson(json);
    }

    void Terminal::PostText(std::wstring const& type, std::wstring const& text)
    {
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(type));
        msg.SetNamedValue(L"data", JsonValue::CreateStringValue(text));
        Post(msg.Stringify());
    }

    void Terminal::SetAppearance(Platform::Settings const& settings)
    {
        m_settings.terminalFontFamily = settings.terminalFontFamily;
        m_settings.terminalFontSize = settings.terminalFontSize;
        m_settings.terminalTheme = settings.terminalTheme;
        m_settings.terminalColors = settings.terminalColors;
        if (m_ready) SendConfig();
    }

    void Terminal::SendConfig()
    {
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"config"));
        msg.SetNamedValue(L"fontFamily", JsonValue::CreateStringValue(m_settings.terminalFontFamily));
        msg.SetNamedValue(L"fontSize", JsonValue::CreateNumberValue(m_settings.terminalFontSize));
        msg.SetNamedValue(L"theme", JsonValue::CreateStringValue(m_settings.terminalTheme));
        msg.SetNamedValue(L"colors", JsonValue::CreateStringValue(m_settings.terminalColors));
        Post(msg.Stringify());
    }

    void Terminal::OnMessage(hstring const& json)
    {
        JsonObject msg{ nullptr };
        if (!JsonObject::TryParse(json, msg)) return;
        auto type = msg.GetNamedString(L"type", L"");
        auto size = [&](wchar_t const* name, short fallback)
        {
            return static_cast<short>(std::clamp(msg.GetNamedNumber(name, fallback), 1.0, 2000.0));
        };

        if (type == L"input")
        {
            std::wstring data{ msg.GetNamedString(L"data", L"") };
            if (m_shellExited)
            {
                if (data.find(L'\r') != std::wstring::npos) RestartShell();
                return;
            }
            m_shell.Write(data);
        }
        else if (type == L"resize")
        {
            m_cols = size(L"cols", m_cols);
            m_rows = size(L"rows", m_rows);
            m_shell.Resize(m_cols, m_rows);
        }
        else if (type == L"init")
        {
            SendConfig();
        }
        else if (type == L"ready")
        {
            m_cols = size(L"cols", m_cols);
            m_rows = size(L"rows", m_rows);
            m_ready = true;
            if (m_shell.IsRunning()) m_shell.Resize(m_cols, m_rows);
            else if (!m_shellExited) StartShell();
        }
        else if (type == L"copy")
        {
            Platform::CopyText(std::wstring(msg.GetNamedString(L"text", L"")));
        }
        else if (type == L"paste")
        {
            Paste();
        }
        else if (type == L"link")
        {
            std::wstring url{ msg.GetNamedString(L"url", L"") };
            if (Core::IsWebUrl(url)) Platform::OpenUrl(url);
        }
        else if (type == L"key")
        {
            auto key = msg.GetNamedString(L"key", L"");
            if (key == L"1" || key == L"2" || key == L"3") m_hooks.setViewMode(key[0] - L'1');
        }
    }

    fire_and_forget Terminal::Paste()
    {
        auto self = shared_from_this();
        auto text = co_await Platform::ReadClipboardTextAsync();
        // 交給 xterm.js 處理：會轉換換行，並在 shell 支援時加上 bracketed paste 標記
        if (!text.empty()) PostText(L"paste", std::wstring(text));
    }

    void Terminal::StartShell()
    {
        auto weak = weak_from_this();
        Platform::PseudoTerminal::Callbacks callbacks;
        callbacks.output = [weak](std::wstring text)
        {
            if (auto self = weak.lock()) self->QueueOutput(std::move(text));
        };
        callbacks.exited = [weak, dispatcher = m_dispatcher](DWORD code)
        {
            dispatcher.TryEnqueue([weak, code]
            {
                if (auto self = weak.lock()) self->OnShellExited(code);
            });
        };

        auto startDir = m_hooks.startFolder();
        if (startDir.empty()) startDir = Platform::ProfileFolder();

        m_shellExited = false;
        std::wstring error;
        if (m_shell.Start(startDir.wstring(), m_cols, m_rows, std::move(callbacks), error, m_hooks.shellOptions()))
        {
            m_views.title.Text(m_shell.ShellName());
        }
        else
        {
            m_shellExited = true;
            PostText(L"output", L"\x1b[31m" + error + L"\x1b[0m\r\n\x1b[90m[按 Enter 重試]\x1b[0m\r\n");
        }
    }

    void Terminal::RestartShell()
    {
        m_shell.Stop();
        m_hooks.shellStopped();
        {
            std::lock_guard lock(m_pendingLock);
            m_pendingOutput.clear();   // 舊 shell 殘留的輸出不要出現在新畫面上
        }
        Post(L"{\"type\":\"reset\"}");
        StartShell();
        Focus();
    }

    void Terminal::OnShellExited(DWORD code)
    {
        if (m_shellExited) return;
        m_shell.Stop();
        m_hooks.shellStopped();
        FlushOutput();
        m_shellExited = true;
        PostText(L"output", L"\r\n\x1b[90m[" + m_shell.ShellName() + L" 已結束（代碼 " + std::to_wstring(code) +
            L"），按 Enter 重新啟動]\x1b[0m\r\n");
    }

    // 在讀取執行緒上呼叫：累積輸出，一次只排一個 UI 更新，避免大量輸出時塞爆訊息佇列
    void Terminal::QueueOutput(std::wstring text)
    {
        bool schedule = false;
        {
            std::lock_guard lock(m_pendingLock);
            m_pendingOutput += text;
            if (!m_flushScheduled)
            {
                m_flushScheduled = true;
                schedule = true;
            }
        }
        if (schedule)
        {
            m_dispatcher.TryEnqueue(Ui::Weak(this, [](Terminal& self) { self.FlushOutput(); }));
        }
    }

    void Terminal::FlushOutput()
    {
        std::wstring text;
        {
            std::lock_guard lock(m_pendingLock);
            text.swap(m_pendingOutput);
            m_flushScheduled = false;
        }
        if (!text.empty()) PostText(L"output", text);
    }

    void Terminal::SetLocation(fs::path const& folder)
    {
        // 直接當成使用者輸入送出（不檢查前景是否有程式在執行）
        std::wstring escaped;
        for (wchar_t c : folder.wstring())
        {
            escaped.push_back(c);
            if (c == L'\'' || c == L'\u2018' || c == L'\u2019') escaped.push_back(c);
        }
        m_shell.Write(L"Set-Location -LiteralPath '" + escaped + L"'\r");
    }

    bool Terminal::RunCommand(std::wstring const& command)
    {
        if (!m_shell.IsRunning() || m_shellExited) return false;
        m_shell.Write(command + L"\r");
        return true;
    }

    void Terminal::Focus()
    {
        m_views.view.Focus(FocusState::Programmatic);
        Post(L"{\"type\":\"focus\"}");
    }
}
