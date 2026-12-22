#pragma once
// 職責：畫布分頁（.canvas，JSON Canvas 格式，與 Obsidian 相容）：WebView2 載入 Preview/canvas.html 顯示與編輯。
//       CanvasView.cpp：初始化、載入、合併變更後自動存檔、拖入檔案；CanvasMessages.cpp：頁面訊息、提供卡片用的檔案內容；
//       CanvasExport.cpp：匯出 PNG。
//       文件內容由 App 接到 Editor（存檔、未儲存標記、外部修改偵測都沿用），這裡只負責畫面。
// 依賴：Core/BinaryFile、Core/CanvasFiles、Core/Embeds、Core/FileUrl、Core/PathUtil、Core/Text、Core/TextFile、Platform/Shell、Ui/WebViewHost、Ui/XamlHelpers
// 執行緒：UI 執行緒

#include "Core/Embeds.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <string>

namespace Features
{
    class CanvasView : public std::enable_shared_from_this<CanvasView>
    {
    public:
        struct Views
        {
            winrt::Microsoft::UI::Xaml::Controls::WebView2 view{ nullptr };
            winrt::Microsoft::UI::Xaml::Controls::TextBlock message{ nullptr };   // 無法顯示時的錯誤
            winrt::Microsoft::UI::Xaml::UIElement dropZone{ nullptr };            // 拖曳檔案時蓋在畫布上（WebView2 不會把拖放交給 XAML）
            winrt::Microsoft::UI::Xaml::Controls::TextBlock dropText{ nullptr };
            HWND owner{ nullptr };   // 存檔對話框的擁有者視窗
        };

        struct Hooks
        {
            std::function<void(std::wstring const&)> status;
            std::function<bool(std::filesystem::path const&, std::wstring const& text)> save;   // text 以 '\n' 換行
            std::function<void(std::filesystem::path const&)> openFile;   // 雙擊檔案卡片、點連結
            std::function<void()> showSource;                             // 畫布有焦點時按 Ctrl+U
        };

        static std::shared_ptr<CanvasView> Create(Views views, Hooks hooks);

        void SetRoot(std::filesystem::path const& root);   // 開啟的資料夾
        void Show(std::filesystem::path const& file, std::wstring const& text, bool reload);   // reload＝同一份文件在外部被修改或改了路徑
        void Clear();        // 切到非畫布文件
        void SyncText(std::filesystem::path const& file, std::wstring const& text);   // 原始碼被編輯：與畫布不同時重新載入
        void Flush();        // 立即存檔（切換、關閉前）；沒有待存的變更時不做事
        void RefreshFiles(); // 磁碟上的檔案有變動：更新檔案卡片
        void BeginFileDrag(std::filesystem::path const& file);
        void EndFileDrag();

    private:
        CanvasView(Views views, Hooks hooks);
        void Attach();
        winrt::fire_and_forget Initialize();
        void PostLoad();
        void ShowMessage(std::wstring const& text);
        void DropFile(winrt::Windows::Foundation::Point position);

        // CanvasMessages.cpp
        void Post(winrt::Windows::Data::Json::JsonObject const& message);
        void OnMessage(winrt::hstring const& json);
        void OnLink(std::wstring const& url);
        void OnResourceRequested(winrt::Microsoft::Web::WebView2::Core::CoreWebView2WebResourceRequestedEventArgs const& args);
        void SendFile(std::wstring const& file);
        winrt::fire_and_forget SendFileList();
        winrt::Windows::Data::Json::JsonObject RenderContext(std::wstring const& text, std::filesystem::path const& folder);

        // CanvasExport.cpp
        winrt::fire_and_forget PickExportFile();
        winrt::fire_and_forget CaptureExport(double width, double height, double scale);   // 頁面已排好版，擷取左上角起的範圍

        Views m_views;
        Hooks m_hooks;
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_saveTimer{ nullptr };
        std::filesystem::path m_root;
        std::filesystem::path m_file;    // 顯示中的畫布（空白＝目前不是畫布分頁）
        std::filesystem::path m_base;    // 畫布內檔案路徑的基準資料夾
        std::wstring m_text;             // 最後一次與 Editor 交換的內容（'\n' 換行）
        std::filesystem::path m_pendingFile;   // 還沒存檔的變更
        std::wstring m_pendingText;
        Core::EmbedResolver m_embeds;
        std::filesystem::path m_dragPath;
        std::filesystem::path m_exportPath;    // 匯出中的 PNG（等頁面排好版）
        bool m_initializing{ false };
        bool m_ready{ false };           // 頁面已載入並送出 ready
    };
}
