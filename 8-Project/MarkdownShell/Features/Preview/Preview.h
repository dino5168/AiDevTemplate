#pragma once
// 職責：Markdown 預覽（WebView2 + Preview/index.html）：繪製、延遲更新、捲動同步、提供本機圖片、處理連結。
//       預覽模式（2）的 Markdown 可直接編輯（Preview/live.js）：收到的內容合併後自動存檔，經 saveText Hook 交給 Editor（PreviewEdit.cpp，含貼上圖片；PreviewDrop.cpp：拖入圖檔）。
// 依賴：Core/Embeds、Core/FileUrl、Core/ImageLink、Core/PastedImage、Core/PathUtil、Core/Text、Platform/ClipboardImage、Platform/Shell、Ui/WebViewHost、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include "Core/Embeds.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace Features
{
    class Preview : public std::enable_shared_from_this<Preview>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::WebView2 view{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法載入時顯示錯誤
            winrt::Microsoft::UI::Xaml::UIElement dropHost{ nullptr };             // 預覽的外層容器：接收檔案總管拖來的檔案
            winrt::Microsoft::UI::Xaml::UIElement dropZone{ nullptr };             // 覆蓋在預覽上，從樹拖曳圖檔時才顯示
        };

        struct Document
        {
            std::filesystem::path file;   // 空＝沒有開啟檔案
            std::wstring text;
        };

        struct Hooks
        {
            std::function<Document()> document;
            std::function<std::optional<double>()> scrollRatio;      // 編輯器捲動比例
            std::function<void(std::filesystem::path const&)> openFile;
            std::function<void()> save;                              // 預覽頁按 Ctrl+S（沒有待存的編輯時）
            std::function<void(std::filesystem::path const&, std::wstring const& text)> saveText;   // 直接編輯的內容，text 以 '\n' 換行
            std::function<void(int mode)> setViewMode;               // 預覽頁按 Ctrl+1/2/3
            std::function<void(std::wstring const&)> status;
        };

        static std::shared_ptr<Preview> Create(Views views, Hooks hooks);

        winrt::fire_and_forget Initialize();
        void SetRoot(std::filesystem::path const& root);   // 開啟的資料夾：其下的檔案可被預覽頁讀取
        void SetViewMode(int mode);                        // 0＝隱藏、1＝分割（同步捲動）、2＝只有預覽（可直接編輯）
        void Schedule();                                   // 300ms 後更新（編輯中）
        void Update(bool resetScroll = false);
        void SyncScroll();
        bool Flush();                                      // 立即存下直接編輯的內容（切換、關閉前）；沒有待存的變更回傳 false
        void ClearCache();                                 // 檔案有增刪時，重新解析 ![[嵌入]]
        void BeginFileDrag(std::filesystem::path const& path);   // 資料夾樹開始拖曳：可直接編輯且是圖檔時顯示放置區
        void EndFileDrag();

    private:
        Preview(Views views, Hooks hooks);
        void Attach();
        void OnMessage(winrt::hstring const& json);
        void OnEdit(winrt::Windows::Data::Json::JsonObject const& message);
        winrt::fire_and_forget PasteImage(std::filesystem::path file);   // 直接編輯時貼上圖片：存檔後請頁面插入 Markdown

        // PreviewDrop.cpp；point 是頁面上的位置（寬高的比例）
        void AttachDrop();
        void OnDragOver(winrt::Microsoft::UI::Xaml::DragEventArgs const& args);
        winrt::fire_and_forget OnDrop(winrt::Microsoft::UI::Xaml::DragEventArgs args);
        winrt::Windows::Foundation::Point PageRatio(winrt::Windows::Foundation::Point position) const;
        void PostDropCursor(std::optional<winrt::Windows::Foundation::Point> point);   // nullopt＝隱藏插入點
        void InsertImages(std::filesystem::path const& file, std::vector<std::filesystem::path> const& images, std::optional<winrt::Windows::Foundation::Point> point);
        void PostInsert(std::filesystem::path const& file, std::wstring const& text, std::optional<winrt::Windows::Foundation::Point> point);   // 沒有 point 時插在游標處

        void AddContext(winrt::Windows::Data::Json::JsonObject const& message, std::wstring const& text);
        void PostScroll();
        void OnLink(std::wstring const& url);
        void OnResourceRequested(winrt::Microsoft::Web::WebView2::Core::CoreWebView2WebResourceRequestedEventArgs const& args);

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_timer{ nullptr };
        int m_viewMode{ 1 };
        bool m_ready{ false };   // 預覽頁已載入並送出 ready
        std::filesystem::path m_root;
        std::filesystem::path m_docFolder;   // 目前檔案所在資料夾（相對路徑的基準）
        Core::EmbedResolver m_embeds;

        // 直接編輯
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_saveTimer{ nullptr };
        int m_seq{ 0 };                        // 每次送出內容加一；頁面回報編輯時帶回，用來分辨過期的訊息
        std::filesystem::path m_liveFile;      // 頁面正在直接編輯的檔案；空＝沒有
        std::wstring m_liveText;               // 最後一次與 Editor 交換的內容（'\n' 換行）
        std::filesystem::path m_pendingFile;   // 還沒存檔的編輯
        std::wstring m_pendingText;
        std::filesystem::path m_dragPath;      // 正從資料夾樹拖曳的圖檔；空＝沒有
    };
}
