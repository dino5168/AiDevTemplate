# C++ 程式設計規範（Markdown Shell）

讀者是 AI Agent。目標：**讀最少的檔案就能安全修改**、依賴單向不循環、規則固定不必每次重新決定。
強制項目由 `8-Project/tools/Check-CppRules.ps1` 在每次建置前自動檢查，違規會讓建置失敗。

---

## 0. 讀程式碼的順序（省 token）

1. 先看本檔最後的**模組地圖**，找出要改的模組。
2. 只開該模組的 `.h`（檔頭有職責／依賴說明，公開 API 都在這裡）。
3. 確定要改哪裡再開對應的 `.cpp`；跨模組的接線只在 `MainWindow.xaml.cpp`。
4. 用 Grep 找符號，不要整個資料夾讀。**不要讀** `Generated Files/`、`x64/`、`packages/`、`Preview/`、`Terminal/` 的第三方 js。

## 1. 分層與依賴

```
App（專案根目錄）      MainWindow、App、SplitterBar、pch       ← 組裝、接線
  ↓
Features/<功能>/       FileTree、Editor、Preview、Terminal、Layout ← 一個 UI 功能一個資料夾
  ↓
Ui/                    共用的 WinUI 小工具（對話框、圖示、WebView2 初始化）
  ↓
Platform/              有狀態的 OS 資源：執行緒、handle、行程、Shell API、設定檔
  ↓
Core/                  純邏輯：字串、路徑、檔案格式、網址轉換
```

| 規則 | 說明 |
|---|---|
| 只能往下 include | 上層可以 include 下層；下層**絕不可** include 上層。 |
| Feature 之間不互相 include | `Features/Editor` 不能 include `Features/Preview`。需要溝通就用 **Hooks**（第 5 節），由 App 接線。 |
| 同層（Core、Platform、Ui）可互相 include | 但不可形成循環（腳本會偵測）。 |
| Core／Platform 不碰 UI | 不可出現 `Microsoft::UI`、`Microsoft::Web::WebView2`、XAML 型別。 |
| Core 不持有 OS 資源 | 沒有執行緒、handle、COM 物件；可用 std、Win32 純函式、非 UI 的 WinRT（`Windows::Foundation`、`Windows::Data::Json`）。 |
| App 只做組裝 | 建立 Feature、把 XAML 元素交給它、接 Hooks、處理視窗生命週期與設定檔。功能邏輯不寫在 MainWindow。 |

新功能放哪裡：
- 跟 UI 無關、可單獨測試 → `Core/`
- 要呼叫 OS、開執行緒或行程 → `Platform/`
- 兩個以上 Feature 都會用到的 WinUI 程式碼 → `Ui/`
- 一塊畫面的行為 → `Features/<功能>/`（新功能就開新資料夾）

## 2. 目錄與檔案

- 原始碼根目錄：`8-Project/MarkdownShell/`。`.xaml`、`.idl` 一律留在根目錄（XAML 編譯器與 MIDL 的產生檔以根目錄為準），屬於 App 層。
- 一個類別或一組函式對應一組 `.h` / `.cpp`，檔名＝主要類別名稱（PascalCase）。
- 同一類別太大時拆成多個 `.cpp`：`FileTree.cpp`、`FileTreeEdit.cpp`、`FileTreeMenu.cpp`，共用同一個 `FileTree.h`。
- **檔名全專案唯一**（obj 輸出在同一個資料夾，同名會互相覆蓋）。
- 新增檔案要同時加進 `MarkdownShell.vcxproj` 的 `ClInclude` / `ClCompile`。

## 3. 檔案大小

| | 建議 | 上限（建置失敗） |
|---|---|---|
| `.cpp` / `.h` | 300 行 | 500 行 |

超過建議值時，依職責拆分（先拆 `.cpp`，再考慮拆類別），不要用縮減空行、擠成一行的方式規避。

## 4. Header 寫法

```cpp
#pragma once
// 職責：一句話說明這個模組做什麼。
// 依賴：Core/Text、Platform/Shell（只列專案內的模組）
// 執行緒：UI 執行緒｜任何執行緒｜回呼在背景執行緒（需要時才寫）

#include "Core/PathUtil.h"

namespace Core
{
    // 公開函式上方一行註解：用途、回傳值的意義（特別是失敗時）
    std::wstring ValidateName(std::wstring const& name);   // 回傳錯誤訊息；空字串代表可用
}
```

- 檔頭 2～4 行註解是**給 Agent 讀的摘要**，讓它不必開 `.cpp`。改了職責或依賴就要同步更新。
- `.h` 只放公開 API 與必要的私有成員；輔助函式放 `.cpp` 的匿名 namespace。
- 專案內 include 一律寫**根目錄相對路徑**：`#include "Core/Text.h"`（同資料夾也一樣）。
- 每個 `.cpp` 第一行 `#include "pch.h"`。header 可假設 pch 已包含 `windows.h`、C++/WinRT、WIL 與常用 std 標頭；pch 沒有的標頭由使用的檔案自行 include。
- namespace 與層級一致：`Core`、`Platform`、`Ui`、`Features`；App 層在 `winrt::MarkdownShell::implementation`。
- header 不可寫 `using namespace` 或 `namespace fs = ...`（`.cpp` 內可以）。
- 在 `winrt` namespace 之外（Core／Platform／Ui／Features 都是），WinRT 型別一律寫 `winrt::Microsoft::...`、`winrt::Windows::...`、`winrt::Windows::Foundation::IInspectable`：全域也有 `::Microsoft`、`::Windows`、`::IInspectable`，只寫一半會「模稜兩可」或型別不符。

## 5. Feature 模組的固定寫法

每個 Feature 都長這樣，照抄就好：

```cpp
namespace Features
{
    class Editor : public std::enable_shared_from_this<Editor>
    {
    public:
        struct Views    // App 交給它的 XAML 元素
        {
            winrt::Microsoft::UI::Xaml::Controls::TextBox editor{ nullptr };
        };
        struct Hooks    // 它需要外界做的事（由 App 接到其他 Feature）
        {
            std::function<void(std::wstring const&)> status;
        };

        static std::shared_ptr<Editor> Create(Views views, Hooks hooks);
        // 公開操作…

    private:
        Editor(Views views, Hooks hooks);
        void Attach();   // 訂閱事件；Create() 在 make_shared 之後呼叫
    };
}
```

- **建立**：一律 `Create()` → `shared_ptr`。建構子是 private，所以 `Create()` 內寫 `std::shared_ptr<T>(new T(...))`，接著呼叫 `Attach()`。建構子不可訂閱事件（那時 `weak_from_this()` 還不能用）。
- **事件訂閱**寫在 Feature 的 `Attach()`，XAML 不寫 `Click="..."` 等處理常式屬性。
- **非同步／事件回呼一律捕捉 weak**：用 `Ui::Weak(this, [](Editor& self, auto&&...) { ... })`。
- **協程**（`fire_and_forget`、`IAsyncOperation`）第一行 `auto self = shared_from_this();`。
- **Hooks 只描述需求，不描述對象**：寫 `openFile(path)`，不寫 `editorOpenFile(path)`。Hook 可以是空的，呼叫前不必檢查（App 一定會接）。
- Feature 之間需要的資料型別定義在**使用方**的 Hooks 旁（例如 `Preview::Document`），由 App 轉換。

## 6. 命名與格式

| 對象 | 寫法 | 例 |
|---|---|---|
| 型別、函式、namespace | PascalCase | `FolderWatcher`、`OpenFile()` |
| 成員變數 | `m_` + camelCase | `m_currentFile` |
| 區域變數、參數、struct 欄位 | camelCase | `startDir`、`views.editor` |
| 常數 | `constexpr` + PascalCase | `MinTreeWidth` |
| Hooks 欄位 | 動詞或事件名 camelCase | `openFile`、`documentChanged` |

- 縮排 4 個空白，大括號換行（Allman），與現有程式碼一致。
- 註解與使用者看得到的字串用繁體中文；`.idl` 只能用 ASCII。
- 參數：唯讀的物件用 `T const&`；要保存或在協程中跨 `co_await` 使用的用傳值。

## 7. 錯誤處理

| 情況 | 回傳型別 |
|---|---|
| 失敗時需要原因 | `std::expected<T, std::wstring>`（`T` 可為 `void`），錯誤訊息是給使用者看的中文 |
| 只需要成功／失敗 | `bool` |
| 可能沒有結果（不算錯誤） | `std::optional<T>` |

- 例外只用在 C++/WinRT 拋出的 `winrt::hresult_error`，並在**呼叫 WinRT 的那一層**接住轉成上表的型別；例外不可穿越層級，也不可從背景執行緒的回呼拋出。
- 給使用者的訊息經由 `status` Hook 顯示在狀態列；需要使用者決定時才用 `Ui::ShowDialogAsync`。
- 既有 API（例如 `Core::TextFile`）不必為了套用這張表而改寫，新程式碼照表。

## 8. 字串、路徑、執行緒

- 文字用 `std::wstring`／`std::wstring_view`；與 WinRT 交界處才轉 `winrt::hstring`。路徑用 `std::filesystem::path`。
- 檔案 I/O 一律 UTF-8；原始碼以 `/utf-8` 編譯。
- 只有 UI 執行緒可以碰 XAML 元素。背景執行緒的結果用 `DispatcherQueue::TryEnqueue` 送回 UI 執行緒，lambda 內捕捉 weak。
- 有背景執行緒的類別（`Platform::PseudoTerminal`、`Platform::FolderWatcher`）在 header 註明哪些回呼在背景執行緒。

## 9. C++23 與禁用項目

- 標準：C++23（`/std:c++23`）。可用 `std::expected`、`std::ranges`、`std::format`、`contains`、`starts_with`、指定初始化等。
- 不用：C++20 modules（與 C++/WinRT、pch 搭配不穩）、裸 `new`/`delete`（用 `std::make_shared`/`make_unique`、WIL 的 `unique_handle`；唯一例外是第 5 節 `Create()` 直接交給 `shared_ptr` 的 `new`）、自訂巨集（平台必要的除外）、全域可變狀態（`Ui` 的對話框旗標是唯一例外）。

## 10. 第三方函式庫

| 種類 | 管理方式 | 現有 |
|---|---|---|
| Windows 平台套件（WinAppSDK、C++/WinRT、WebView2、WIL、SDK BuildTools） | NuGet `packages.config` | 全部都是這類 |
| 純 C++ 函式庫（JSON、正規表示式、測試框架…） | vcpkg manifest（`8-Project/vcpkg.json`） | 尚無 |
| C 原始碼直接內嵌的函式庫 | 原始碼放 `8-Project/<名稱>/`，獨立的靜態函式庫專案＋ProjectReference | Lua 5.4.9（`8-Project/Lua/`，只在 `Platform/Lua*.cpp` include） |
| 網頁端 js（markdown-it、xterm.js…） | 直接放在 `Preview/`、`Terminal/` 的 `vendor` 檔案 | 見 `8-Project/README.md`；CodeMirror 6 由 `8-Project/tools/codemirror` 打包 |

- **新增任何函式庫前先問使用者**。能用 std、WIL、Windows API 解決就不加。
- NuGet：改 `packages.config`，並手動在 vcxproj 加 `Import`（`.props` 與 `.targets`）。
- vcpkg（第一次啟用時）：在 `8-Project/` 建立 `vcpkg.json`（列 `name`、`builtin-baseline`、`dependencies`），在 vcxproj 的 `Globals` 加 `<VcpkgEnableManifest>true</VcpkgEnableManifest>`；VS 18 內建 vcpkg（`VC\vcpkg`），需先執行一次 `vcpkg integrate install`。
- 第三方標頭只在 `.cpp` 中 include，或在 `Platform/` 包一層後才給上層使用，不要讓第三方型別出現在 Feature 的公開 API。
- 新增後在本節表格的「現有」欄登記。

## 11. 自動檢查

`8-Project/tools/Check-CppRules.ps1` 在每次建置前執行（vcxproj 的 `CheckCppRules` target），也可手動執行：

```powershell
pwsh -NoProfile -File C:\1-MyTools\Markdown-Shell\8-Project\tools\Check-CppRules.ps1
```

檢查項目：
1. include 方向（第 1 節）與 Feature 之間互相 include
2. include 循環
3. Core／Platform 使用 UI 型別
4. 檔案行數（超過 300 行警告、超過 500 行錯誤）
5. 專案內 include 沒有寫根目錄相對路徑

## 12. 修改後的檢查清單

- [ ] 建置成功（同時通過 `Check-CppRules.ps1`），沒有新增警告
- [ ] 新增／刪除／搬移模組時更新下方的**模組地圖**
- [ ] 改了 header 的職責或依賴時更新檔頭註解

---

## 模組地圖

路徑相對於 `8-Project/MarkdownShell/`。

### App（根目錄）
| 檔案 | 職責 |
|---|---|
| `App.xaml.*` | 程式進入點，建立 MainWindow |
| `MainWindow.xaml(.h/.cpp)` | 版面（XAML）；建立各 Feature、接 Hooks、視窗標題列／關閉確認 |
| `MainWindowTabs.cpp` | 分頁與文件的接線（開檔、關分頁、切換資料夾、還原／儲存各資料夾的分頁）、套用設定（外觀、編輯器、終端機、Agent） |
| `SplitterBar.*` | 分隔條控制項（只設定滑鼠游標，拖曳邏輯在 `Features/Layout`） |
| `pch.h` | 預先編譯標頭 |

### Features
| 檔案 | 職責 |
|---|---|
| `FileTree/FileTree.*` | 資料夾樹：開啟資料夾、延遲展開、依磁碟同步、監看變更 |
| `FileTree/FileTreeEdit.cpp` | 新增、就地重新命名、刪除到資源回收筒、搬移 |
| `FileTree/FileTreeMenu.cpp` | 點選開檔、全部收合、右鍵選單、F2／Delete、拖曳搬移 |
| `Editor/Editor.*` | 目前文件：開啟、儲存、未儲存標記、視窗標題、字型外觀（圖片、PDF 也是一份文件，唯讀、沒有文字） |
| `Editor/EditorDocuments.cpp` | 多文件（每個分頁一份，共用一個 TextBox）：切換、關閉確認、← → 歷史、路徑搬移／刪除 |
| `Editor/EditorExternal.cpp` | 外部修改／刪除偵測與重新載入、由畫布提供內容的存檔（`SaveContent`）、預覽直接編輯的存檔（`SaveEdited`，磁碟版本已變時先詢問） |
| `Editor/EditorPaste.cpp` | 編輯框 Ctrl+V 貼上剪貼簿的圖片，或從檔案總管複製的圖檔 |
| `Editor/EditorDrop.cpp` | 把圖檔拖進編輯框（資料夾樹、檔案總管）：座標換算字元位置、插入連結 |
| `Editor/EditorLinks.cpp` | 改名／搬移後更新 Markdown 內的連結（開啟中的直接改，其餘在背景改寫） |
| `Preview/Preview.*` | Markdown 預覽（WebView2）：繪製、捲動同步、本機檔案提供、連結處理 |
| `Preview/PreviewEdit.cpp` | 預覽模式直接編輯：內容合併後自動存檔（經 Hook 交給 Editor，頁面端是 `Preview/live*.js`）、貼上圖片 |
| `Preview/PreviewDrop.cpp` | 把圖檔拖進預覽模式：XAML 接收拖放，位置交給頁面（`Preview/live-drop.js`）顯示插入線與插入 |
| `Terminal/Terminal.*` | 終端機：xterm.js（WebView2）與 ConPTY 之間的訊息、shell 啟動／重啟、從樹拖入檔案插入 @路徑 |
| `Layout/Layout.*` | 三個分隔條拖曳、左側面板摺疊、編輯／分割／預覽模式、面板大小（底部列左段與樹同寬） |
| `Tabs/Tabs.*` | Content 區分頁列（TabView）、← →、依分頁切換內容面板（文字檔／圖片／PDF／網頁／畫布／新分頁／設定）、網頁與畫布的原始碼切換、分頁快捷鍵 |
| `ImageViewer/ImageViewer.*` | 圖片分頁：背景讀檔、符合視窗／100%、Ctrl+滾輪縮放、尺寸與縮放資訊 |
| `PdfViewer/PdfViewer.*` | PDF 分頁：WebView2 內建 PDF 檢視器（file:/// 導覽）、延遲初始化、網址連結交給瀏覽器 |
| `WebViewer/WebViewer.*` | 網頁分頁：本機 .html（https://site.example/ 由 WebResourceRequested 提供、根目錄＝檔案所在資料夾）、站內換頁交給 App 開檔、站外交給瀏覽器、檔案變更自動重新載入、F5／F12 |
| `CanvasView/CanvasView.*` | 畫布分頁（.canvas）：WebView2 載入 `Preview/canvas.html`、合併變更後自動存檔（經 Hook 交給 Editor）、從樹拖入檔案 |
| `CanvasView/CanvasMessages.cpp` | 畫布頁的訊息：變更、檔案卡片內容、檔案清單、連結 |
| `CanvasView/CanvasExport.cpp` | 匯出 PNG：選檔、以 DevTools 協定擷取整份畫布、寫檔 |
| `SettingsPage/SettingsPage.*` | 設定分頁的版面與控制項（左側分類、右側設定列），變更透過 Hook 通知 |
| `SettingsPage/SettingsPageItems.cpp` | 各分類的設定項目（一般、編輯器、終端機、Claude Code） |
| `Agent/Agent.*` | Claude Code 監控：產生 --settings 檔、啟動 pipe、處理 hook／statusLine 訊息、通知 |
| `Agent/AgentView.cpp` | 狀態列的狀態燈號、文字、額度與倒數 |
| `Mcp/Mcp.*` | MCP（Lua 工具）：啟動伺服器、mcp-config 檔、監看使用者工具資料夾（沒有畫面） |
| `Mcp/McpAppFunctions.cpp` | Lua 的 app.* 函式（送到 UI 執行緒執行） |

### Ui
| 檔案 | 職責 |
|---|---|
| `Ui/XamlHelpers.*` | `Weak()` 回呼包裝、`MakeIcon()`、在視覺樹中找元素、`DroppedFilesAsync()` 讀取拖入的檔案 |
| `Ui/Dialog.*` | `ShowDialogAsync()` 與「對話框開啟中」旗標 |
| `Ui/WebViewHost.*` | WebView2 共用初始化（設定、虛擬主機、攔截站外導覽；可不帶本機頁面、自訂允許的網址開頭、Release 開放 DevTools）、網頁深淺色、本機檔案回應（`FileResponse`） |

### Platform
| 檔案 | 職責 |
|---|---|
| `Platform/Shell.*` | Shell／檔案系統操作：選資料夾、選存檔位置、建立／搬移／回收、開啟檔案或網址、剪貼簿、特殊資料夾 |
| `Platform/ClipboardImage.*` | 剪貼簿是否有圖片、讀成 PNG；從檔案總管複製的檔案路徑 |
| `Platform/FolderWatcher.*` | `ReadDirectoryChangesW` 監看（回呼在背景執行緒） |
| `Platform/PseudoTerminal.*` | ConPTY 執行 PowerShell（回呼在背景執行緒） |
| `Platform/Settings.*` | `%LOCALAPPDATA%\MarkdownShell\settings.ini` 讀寫（新增設定：欄位＋Load／Save／AssignPreferences） |
| `Platform/AgentChannel.*` | named pipe 伺服器，接收 AgentBridge.exe 的訊息（回呼在背景執行緒） |
| `Platform/Notifier.*` | 閃工作列（FlashWindowEx）、Windows 通知（AppNotification） |
| `Platform/ProcessRunner.*` | 執行外部指令取得輸出（Job 物件、逾時、可取消） |
| `Platform/McpChannel.*` | 雙向 named pipe、多連線、逐行收送（回呼在各連線的背景執行緒） |
| `Platform/McpServer.*` | MCP 伺服器：分派 JSON-RPC、掃描工具資料夾的 *.lua、呼叫 Lua |
| `Platform/LuaEngine.h` | Lua 工具的公開 API：`LoadLuaTool`／`RunLuaTool`、`LuaEnvironment`（root＋app.* 函式） |
| `Platform/LuaRuntime.h` | Lua*.cpp 內部共用宣告（不給其他模組 include） |
| `Platform/LuaEngine.cpp` | lua_State 建立（記憶體上限、逾時 hook）、載入腳本、保護模式呼叫、app.* 轉接 |
| `Platform/LuaToolDefinition.cpp` | 工具定義表格 → LuaTool（params → JSON Schema） |
| `Platform/LuaJson.cpp` | JSON ↔ Lua 值、json.* 函式庫 |
| `Platform/LuaFiles.cpp` | fs.*、io.open、os.remove／rename（限開啟的資料夾內、UTF-8 路徑） |
| `Platform/LuaSystem.cpp` | print／io.write 收集、os.execute、sys.exec／sleep、移除不安全的標準函式 |

### Core
| 檔案 | 職責 |
|---|---|
| `Core/Text.*` | 大小寫、去空白、換行正規化、UTF-8 轉換 |
| `Core/PathUtil.*` | 路徑比較、隱藏項目、檔名驗證、可開啟的副檔名（`IsEditableText`／`IsImage`／`IsPdf`／`IsWebPage`／`IsCanvas`／`IsViewOnly`／`IsOpenable`） |
| `Core/SiteUrl.*` | 網頁分頁的 `https://site.example/<相對路徑>` ↔ 網站根目錄下的檔案（擋 `..`）、取 `#錨點` |
| `Core/CanvasFiles.*` | 畫布內檔案路徑的規則：基準資料夾（Obsidian vault）、解析、可加入的檔案清單 |
| `Core/BinaryFile.*` | 整個二進位檔讀進記憶體（圖片用，不鎖檔）、寫入二進位檔 |
| `Core/PastedImage.*` | 貼上的圖片存到文件旁的 `images/` 並產生 Markdown |
| `Core/ImageLink.*` | 現有圖檔（拖入、複製）→ Markdown：資料夾內直接連結，其他的複製到 `images/` |
| `Core/FileUrl.*` | 本機檔案 ↔ `https://files.example/` 網址、`file:///` 網址、Content-Type |
| `Core/Embeds.*` | 找出 `![[名稱]]` 並解析成檔案網址（含快取） |
| `Core/LinkUpdate.*` | 改名／搬移後改寫 Markdown 的相對連結與 `![[嵌入]]`（單一文字、整個資料夾）；連結網址編碼 `EncodeLinkPath` |
| `Core/TextFile.*` | 文字檔讀寫（編碼與換行偵測、保留原格式） |
| `Core/AgentEvent.*` | 解析 Claude Code hook／statusLine 的 JSON |
| `Core/AgentState.*` | Agent 狀態機（Off／Idle／Working／NeedsYou／Done）與是否通知 |
| `Core/AgentConfig.*` | 產生 agent-settings.json、mcp-config 與終端機的 `claude` 函式 |
| `Core/McpProtocol.*` | MCP 的 JSON-RPC 訊息：解析請求、initialize／tools/list／tools/call 回應 |

### 其他專案
| 路徑（相對於 `8-Project/`） | 職責 |
|---|---|
| `AgentBridge/AgentBridge.cpp` | Claude Code hook／statusLine 指令：stdin JSON → named pipe；`mcp` 模式：stdio ↔ named pipe 雙向轉送；輸出到 MarkdownShell.exe 同資料夾（不受 Check-CppRules 檢查） |
| `Lua/` | Lua 5.4.9 原始碼與靜態函式庫專案（第三方，不受 Check-CppRules 檢查） |
