#include "pch.h"
#include "Features/Preview/Preview.h"
#include "Core/PastedImage.h"
#include "Core/PathUtil.h"
#include "Platform/ClipboardImage.h"

using namespace winrt;
using namespace winrt::Windows::Data::Json;
namespace fs = std::filesystem;

// 預覽模式的直接編輯：收到頁面的內容、合併存檔、貼上圖片
namespace Features
{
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

    fire_and_forget Preview::PasteImage(fs::path file)
    {
        auto self = shared_from_this();
        auto png = co_await Platform::ReadClipboardPngAsync();
        if (file.empty() || file != m_liveFile) co_return;   // 讀取期間切換了文件
        if (!png)
        {
            m_hooks.status(L"無法讀取剪貼簿的圖片");
            co_return;
        }
        auto markdown = Core::SavePastedImage(file, { png.data(), png.Length() });
        if (!markdown)
        {
            m_hooks.status(L"貼上圖片失敗：" + markdown.error());
            co_return;
        }
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"insertText"));
        msg.SetNamedValue(L"path", JsonValue::CreateStringValue(file.wstring()));
        msg.SetNamedValue(L"text", JsonValue::CreateStringValue(*markdown));
        m_views.view.CoreWebView2().PostWebMessageAsJson(msg.Stringify());
        m_hooks.status(L"已貼上圖片，存到 " + (file.parent_path() / L"images").wstring());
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
}
