#include "pch.h"
#include "Features/Preview/Preview.h"
#include "Core/ImageLink.h"
#include "Core/PathUtil.h"
#include "Ui/XamlHelpers.h"

using namespace winrt;
using namespace winrt::Microsoft::UI::Xaml;
using namespace winrt::Windows::ApplicationModel::DataTransfer;
using namespace winrt::Windows::Data::Json;
using winrt::Windows::Foundation::Point;
namespace fs = std::filesystem;

// 把圖檔拖進預覽模式的直接編輯。一律由 XAML 接收，再把位置傳給頁面（Preview/live-drop.js）：
// 檔案總管的拖曳由外層容器接收（不要對 WebView2 設 AllowDrop：網頁引擎也會收到，並留下自己的插入游標）；
// 資料夾樹的拖曳由覆蓋在上面的放置區接收。
namespace Features
{
    void Preview::AttachDrop()
    {
        for (UIElement const& target : { m_views.dropHost, m_views.dropZone })
        {
            target.DragOver(Ui::Weak(this, [](Preview& self, auto&&, DragEventArgs const& e) { self.OnDragOver(e); }));
            target.DragLeave(Ui::Weak(this, [](Preview& self, auto&&, auto&&) { self.PostDropCursor(std::nullopt); }));
            target.Drop(Ui::Weak(this, [](Preview& self, auto&&, DragEventArgs const& e) { self.OnDrop(e); }));
        }
    }

    void Preview::OnDragOver(DragEventArgs const& args)
    {
        bool fromTree = !m_dragPath.empty();
        if (!m_ready || m_liveFile.empty() || (!fromTree && !args.DataView().Contains(StandardDataFormats::StorageItems()))) return;
        args.Handled(true);
        args.AcceptedOperation(DataPackageOperation::Copy);
        auto ui = args.DragUIOverride();
        ui.Caption(fromTree ? L"插入 " + Core::DisplayName(m_dragPath) : std::wstring(L"插入圖片"));
        ui.IsCaptionVisible(true);
        ui.IsGlyphVisible(false);
        PostDropCursor(PageRatio(args.GetPosition(m_views.view)));
    }

    fire_and_forget Preview::OnDrop(DragEventArgs args)
    {
        auto self = shared_from_this();
        args.Handled(true);
        auto document = m_liveFile;
        auto point = PageRatio(args.GetPosition(m_views.view));
        std::vector<fs::path> files;
        if (!m_dragPath.empty())
        {
            files.push_back(m_dragPath);
            EndFileDrag();
        }
        else
        {
            PostDropCursor(std::nullopt);
            for (auto const& path : co_await Ui::DroppedFilesAsync(args)) files.emplace_back(std::wstring(path));
        }
        if (files.empty())
        {
            m_hooks.status(L"無法讀取拖曳的檔案");
            co_return;
        }
        m_views.view.Focus(FocusState::Programmatic);
        InsertImages(document, files, point);
    }

    void Preview::BeginFileDrag(fs::path const& path)
    {
        if (!m_ready || m_liveFile.empty() || !Core::IsLinkableImage(path)) return;
        m_dragPath = path;
        m_views.dropZone.Visibility(Visibility::Visible);
    }

    void Preview::EndFileDrag()
    {
        if (m_dragPath.empty()) return;
        m_dragPath.clear();
        m_views.dropZone.Visibility(Visibility::Collapsed);
        PostDropCursor(std::nullopt);
    }

    // 以比例傳給頁面：頁面可能有縮放，座標單位不同
    Point Preview::PageRatio(Point position) const
    {
        auto width = std::max(1.0, m_views.view.ActualWidth()), height = std::max(1.0, m_views.view.ActualHeight());
        return { static_cast<float>(position.X / width), static_cast<float>(position.Y / height) };
    }

    void Preview::PostDropCursor(std::optional<Point> point)
    {
        if (!m_ready) return;
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"dropCursor"));
        if (point)
        {
            msg.SetNamedValue(L"x", JsonValue::CreateNumberValue(point->X));
            msg.SetNamedValue(L"y", JsonValue::CreateNumberValue(point->Y));
        }
        m_views.view.CoreWebView2().PostWebMessageAsJson(msg.Stringify());
    }

    void Preview::InsertImages(fs::path const& file, std::vector<fs::path> const& images, std::optional<Point> point)
    {
        if (file.empty() || file != m_liveFile) return;   // 已切換到其他文件
        auto links = Core::LinkImages(file, m_root, images);
        if (!links.markdown.empty()) PostInsert(file, links.markdown, point);
        m_hooks.status(links.message);
    }

    void Preview::PostInsert(fs::path const& file, std::wstring const& text, std::optional<Point> point)
    {
        JsonObject msg;
        msg.SetNamedValue(L"type", JsonValue::CreateStringValue(L"insertText"));
        msg.SetNamedValue(L"path", JsonValue::CreateStringValue(file.wstring()));
        msg.SetNamedValue(L"text", JsonValue::CreateStringValue(text));
        if (point)
        {
            msg.SetNamedValue(L"x", JsonValue::CreateNumberValue(point->X));
            msg.SetNamedValue(L"y", JsonValue::CreateNumberValue(point->Y));
        }
        m_views.view.CoreWebView2().PostWebMessageAsJson(msg.Stringify());
    }
}
