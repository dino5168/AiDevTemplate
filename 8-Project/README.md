# Markdown Shell

C++/WinRT + WinUI 3（Windows App SDK 1.7）桌面程式。版面依照 `1-Plan/Images/Design.png`：

| 區域 | 內容 |
|---|---|
| 左 | 資料夾樹（延遲載入子資料夾；右鍵選單、拖曳搬移、自動偵測檔案變更） |
| 右上 | Content 區：分頁（檔案／新分頁／設定）＋ Markdown 編輯器（保留原檔編碼與換行）＋ 即時預覽（編輯 / 分割 / 預覽三種模式） |
| 右下 | 完整終端機（ConPTY + xterm.js 執行 PowerShell；ANSI 色彩、vim 等互動程式、PSReadLine） |

所有分隔線（樹｜右側、編輯器｜預覽、上｜下）都可以拖曳調整大小。啟動時視窗最大化；隱藏原生標題列，改用自訂標題列（`AppTitleBar` 為拖曳區）。

## UI 風格（仿 Obsidian）

- 最左側 Ribbon：摺疊／展開左側面板（重開 App 會記住）、開啟資料夾（Ctrl+O）、儲存（Ctrl+S）、啟動 Claude Code；檔案總管上方：新增檔案（Ctrl+N）、新增資料夾、重新整理（F5）、全部摺疊；編輯器右上：編輯／分割／預覽。
- 底部列：左段（與資料夾樹同寬，摺疊時依內容縮短）顯示資料夾名稱與設定齒輪；右段是狀態列。
- 按鈕只放圖示，說明與快捷鍵放在 ToolTip。資料夾樹不顯示檔案圖示。
- 圖示庫：[Lucide](https://lucide.dev)（Obsidian 使用的同一套，ISC 授權），字型 `Assets/Fonts/lucide.ttf`（lucide-static 0.460.0），建置後複製到 exe 旁的 `Assets\`。
  - XAML：`<FontIcon Style="{StaticResource IconStyle}" Glyph="&#xE247;" />`；C++：`Ui::MakeIcon(L"\uE247")`。
  - 字碼查詢：`npm pack lucide-static@0.460.0` 後看 `font/lucide.css`（`.icon-<名稱>:before`）。換版本時字碼可能變動，要一起更新。

## 分頁與設定

- Content 區上方是分頁列：點樹上的檔案＝在目前分頁開啟；Ctrl+點選或右鍵「在新分頁開啟」＝開新分頁；檔案已開在其他分頁時直接切過去（同一檔案只在一個分頁編輯）。
- ＋／Ctrl+T 開空白的「新分頁」（新增檔案、開啟資料夾、關閉分頁捷徑）；Ctrl+W 關閉分頁（有未儲存變更會詢問）；Ctrl+Tab／Ctrl+Shift+Tab 切換；分頁可拖曳排序。
- 每個分頁各自有 ← → 歷史（Alt+← / Alt+→）。每個資料夾記住自己的檔案分頁：切換資料夾時收起目前的分頁（有未儲存的內容會先詢問，取消就不切換），還原新資料夾上次的分頁；重開 App 也會還原。設定中關閉「還原分頁」時，切換資料夾不會動到分頁。
- 所有分頁共用一個編輯器 TextBox，切換時換內容（保留未儲存內容、游標與捲動位置）。
- 設定：左下角齒輪或 Ctrl+, 開啟「設定」分頁（不是彈出視窗），改了立即套用並存檔：
  - 一般：外觀（跟隨系統／淺色／深色，含預覽與終端機）、啟動時開啟上次的資料夾、還原分頁。
  - 編輯器：字型、字級、自動換行、啟動時的檢視模式。
  - 終端機：字型、字級、主題、自訂顏色。
  - Claude Code：Windows 通知、閃爍工作列、狀態列顯示額度、提供 MCP 工具、開啟 Lua 工具資料夾。

## Markdown 預覽

- WebView2 載入 `Preview/index.html`，以 markdown-it 轉換；函式庫全部打包在 `Preview/lib`，**不需網路**。
- 支援：GitHub 風格（跟隨系統深淺色）、表格、核取方塊、程式碼語法上色（highlight.js）、Mermaid、KaTeX 數學（`$...$`、`...`）。
- 圖片相對路徑以檔案所在資料夾為基準；支援 Obsidian `![[圖.png]]` / `![[圖.png|300]]`（依序找：檔案資料夾 → 開啟的資料夾 → 兩者的子資料夾）。
- 點連結：網址交給系統瀏覽器；`.md` 等文字檔在編輯器開啟、圖片在圖片分頁開啟、PDF 在 PDF 分頁開啟；其他檔案用系統預設程式開啟。
- 輸入停 300ms 後更新；分割模式下預覽依編輯器捲動比例同步。
- 本機檔案經由 `https://files.example/C:/...`（`WebResourceRequested`）提供，只允許開啟的資料夾或目前檔案資料夾底下的檔案。
- WebView2 使用者資料：`%LOCALAPPDATA%\MarkdownShell\WebView2`。

### 直接編輯（預覽模式，Ctrl+3）

- 仿 Obsidian Live Preview：在排版後的畫面直接打字，游標碰到的元素才顯示 `**`、`#`、`[]()` 等符號；文件內容永遠是 Markdown 原文，沒改到的地方不會被重新排版。
- 停止輸入約 1 秒自動存檔；切換分頁、模式、關閉視窗時也會存。檔案同時被其他程式修改時會詢問，不會直接覆蓋。
- 表格：點儲存格就地編輯，Tab／Shift+Tab 換格、Enter 往下（最後一列會新增）、Esc 離開；滑過表格時右側與下方的 `+` 新增欄／列，`</>` 編輯原始碼；整列或整欄清空後按 Backspace 刪除。
- Mermaid、區塊公式、HTML：點一下或用方向鍵移入會顯示原始碼，離開後重新繪製。
- 連結點一下開啟（正在編輯的連結用 Ctrl+點）；核取方塊可直接勾選。
- Ctrl+B 粗體、Ctrl+I 斜體、Ctrl+K 連結、Ctrl+F 尋找取代、Tab／Shift+Tab 調整清單層級、Ctrl+Z／Ctrl+Y。
- 編輯器核心是 CodeMirror 6（`Preview/lib/codemirror.min.js`）。更新版本或增加匯出：在 `tools/codemirror` 執行 `pnpm install`、`pnpm build`。

### 拖入圖片

- 把圖檔從資料夾樹或 Windows 檔案總管（可多選）拖到編輯框或預覽模式（含表格儲存格），會在放開的位置插入 `![](路徑)`，多張各一行。分割模式請拖到左側的編輯框。
- 圖檔在開啟的資料夾或筆記所在資料夾內時直接連結；在其他位置時先複製到筆記旁的 `images\`，同名檔案加編號、不覆蓋。
- 在檔案總管複製圖片檔後按 Ctrl+V，效果相同。
- 支援 png、jpg、jfif、gif、bmp、webp、svg、ico、avif；其他檔案會略過。

### 貼上圖片

- 截圖後在 Markdown 的編輯框或預覽模式按 Ctrl+V（預覽模式的表格儲存格也可以）：圖片存成筆記所在資料夾的 `images\Pasted image 20261222171530.png`（資料夾不存在會自動建立），並插入 `![](images/Pasted%20image%2020261222171530.png)`。
- 剪貼簿同時有文字和圖片時（從 Word、Excel 複製）貼上文字。復原只會拿掉插入的文字，圖檔會留著。

## 圖片檢視

- 在樹上點 `.png`、`.jpg`、`.jpeg`、`.jfif`、`.gif`、`.bmp`、`.webp`、`.ico`、`.tif`、`.tiff`，會在分頁中顯示（唯讀）；分頁、← → 歷史、還原分頁、改名／搬移／刪除跟文字檔一樣。
- 預設「符合視窗」（只縮小不放大），視窗大小改變時跟著調整；Ctrl+滾輪縮放（10%～1000%），雙擊切換「符合視窗」和 100%。
- 右下角顯示 寬 × 高、檔案大小、縮放比例；格式不支援或檔案損毀時顯示錯誤訊息。
- 檔案整個讀進記憶體再解碼（上限 256 MB），不會鎖住檔案；外部修改時自動重新顯示。

## PDF 檢視

- 在樹上點 `.pdf`，會在分頁中以 WebView2 內建的 PDF 檢視器顯示（唯讀）：目錄、翻頁、縮放、旋轉、搜尋、列印都由檢視器工具列提供；分頁、← → 歷史、還原分頁、改名／搬移／刪除跟文字檔一樣。
- 外部修改時自動重新載入；切到別的分頁再切回同一個 PDF 會保持原本的頁面位置。
- PDF 內的網址連結交給系統瀏覽器。WebView2 第一次開 PDF 時才初始化。

## 網頁（.html）

- 在樹上點 `.html`／`.htm`，會在分頁中以網頁顯示（`Features/WebViewer`）。標題列右側：
  - `</>` 檢視原始碼（Ctrl+U，每個分頁各自記住）：切回一般文字編輯，可編輯、存檔，編輯／分割／預覽模式照舊。
  - 重新載入（F5）、開發人員工具（F12）。
- 右鍵選單「以原始碼開啟」直接開原始碼。
- 網站根目錄＝點開的 `.html` 所在資料夾：`/style.css` 指向根目錄。經由站內連結開的頁面沿用原本的根目錄（所以子資料夾頁面的 `../` 可以回上層）；直接從樹點子資料夾裡的頁面，根目錄就是那個子資料夾。
- 檔案由 `https://site.example/<相對路徑>`（`WebResourceRequested`，`Cache-Control: no-store`）提供，可用 `fetch`、ES module（`.js`／`.mjs` 送 `text/javascript`）；只提供根目錄底下的檔案。
- 站內連結：換頁由 App 在同一分頁開啟（分頁標題、← → 歷史跟著頁面走，`#錨點` 保留）；`target=_blank`／Ctrl+點選開新分頁；連到圖片、PDF、`.md` 會開在對應的分頁。站外網址與 `mailto:` 交給系統瀏覽器。
- 根目錄內任何檔案變更（html／css／js／資料）300ms 後自動重新載入（`Platform::FolderWatcher`，略過 `.git`、`node_modules` 等）；分頁不在前景時，切回來才重新載入。
- 開發人員工具在 Release 也可使用；F5／F12 由注入頁面的小段 script 轉送（瀏覽器快捷鍵已關閉）。

## 畫布（.canvas）

- 新增：資料夾樹右鍵或上方按鈕「新增畫布」、新分頁的「新增畫布」。格式是 [JSON Canvas 1.0](https://jsoncanvas.org/)（與 Obsidian 相同），不認識的欄位會保留。
- 工具列：圖形、線條、內容、檢視四組，各自拖曳握把停靠到四角或四邊中間（左中、右中直排），位置所有畫布共用；握把按右鍵還原預設位置。圖示一律單色、同樣大小（20px），顏色跟隨深淺色。
- 卡片：雙擊空白處新增文字卡片（Markdown）；「內容」工具列加入筆記、圖片、網址、群組；也可從資料夾樹拖檔案進來，或直接貼上文字／網址。
- 圖形：從「圖形」工具列拖到畫布上放開，或按一下後在畫布上拖曳畫出（Shift 等寬高），點一下用預設大小；雙擊圖示可連續畫，按 Esc 結束。種類：矩形、圓角矩形、橢圓／圓、菱形、膠囊形、平行四邊形、圓柱、文件、三角形、六角形、星形、雲、純文字、UML 類別（以一行 `---` 分格）。圖形內是純文字，不是 Markdown。
- 箭頭與線條：「線條」工具列有直線／折線／曲線／雙向／無箭頭，操作與圖形相同；端點靠近圖形時吸附並跟著移動，否則是獨立端點。選取一條線後可拖曳兩端圓點重接。
- 連接點：滑鼠移到節點上會顯示外框上的 ×（同 draw.io）：矩形 16 個（每邊 5 個，含四角），其他圖形依外框 8～16 個，卡片與群組 12 個。從 × 拉出連線，或把線的端點拉到 × 附近（該點變成圓點）即接在該處；沒有對準任何一點時接在最近一邊的中點。選取中的節點四角用來縮放，要從角落拉線請先取消選取。
- 樣式：選取圖形或線後按上方工具列的「樣式」，右側面板調整填滿、框線、粗細、線型、文字、走法、箭頭。
- 操作：拖曳移動（10px 格點，群組連同框內的卡片）、拖邊框縮放、從外框的連接點拉出連線（放在空白處會新增相連的卡片）、雙擊編輯（檔案卡片則在新分頁開啟）、選取後上方出現工具列（刪除、顏色、連線方向與標籤）。
- 格式擴充（Obsidian 沒有的欄位）：圖形是帶 `shape` 的 text 節點，另有 `fill`、`lineWidth`、`dash`、`fontSize`、`bold`、`align`、`valign`；連線有 `route`（`straight`／`ortho`，省略為曲線）、`lineWidth`、`dash`，獨立端點以 `fromPoint`／`toPoint` 取代 `fromNode`／`toNode`，不在邊中點的連接點以 `fromAt`／`toAt` 記沿 `fromSide`／`toSide` 該邊的比例（0～1，由左到右、由上到下）。沒用到這些功能的畫布仍是標準格式。
- 平移縮放：滾輪、Shift+滾輪、中鍵或空白鍵＋拖曳；Ctrl+滾輪縮放；Shift+1 顯示全部、Shift+2 縮放到選取範圍。
- 鍵盤：Ctrl+Z／Ctrl+Y、Ctrl+A／C／X／V、Delete、Enter 編輯、Esc 結束、方向鍵移動。
- 匯出 PNG：「檢視」工具列最後一個按鈕，或在空白處按右鍵 →「匯出成 PNG…」。輸出整份畫布（不只看得到的部分），兩倍解析度、目前的深淺色、不含格點；很大的畫布會自動降低倍率（邊長上限 16000px、總像素上限 1 億）。卡片內要捲動才看得到的內容不會輸出。
- 自動存檔：停止操作約 1 秒後寫入，切換分頁與關閉時也會寫入。檔案不是合法的 JSON Canvas 時只顯示錯誤，不會寫入；`</>`（Ctrl+U）可檢視並修改原始碼。
- 檔案路徑的基準：往上最近的 Obsidian vault（含 `.obsidian`）→ 開啟的資料夾 → 畫布所在資料夾；只能使用基準資料夾底下的檔案。
- 頁面：`Preview/canvas.html`，`canvas-model.js`（格式與幾何）、`canvas-shapes.js`（圖形定義與連接點，新增圖形只改這裡）、`canvas-lines.js`（連線走法與端點）、`canvas-view.js`（繪製）、`canvas-export.js`（匯出 PNG 的排版，擷取在 `CanvasExport.cpp`）、`canvas-ui.js`（圖示、選單、面板）、`canvas-style.js`（樣式面板）、`canvas-docks.js`（工具列停靠計算）、`canvas-bars.js`（工具列與拖曳）、`canvas.js`（互動）；Markdown 繪製與預覽共用 `markdown.js`。
- 測試：`node --test "tests/*.test.js"`。

## 檔案管理

- 新增檔案／資料夾直接建立「未命名.md」／「新資料夾」並在樹上就地改名（Enter 確認、Esc 保留預設名稱；檔案沒打副檔名時補 `.md`，畫布補 `.canvas`）；重新命名（F2）也是就地編輯。
- 右鍵選單：新增檔案、新增畫布、新增資料夾、重新命名（F2）、刪除（Delete，送到資源回收筒並先確認）、在檔案總管中顯示、複製路徑、在終端機開啟。在空白處按右鍵 = 對根資料夾操作。
- 拖曳項目到資料夾即可搬移（放在檔案上 = 移到該檔案所在的資料夾，放在空白處 = 移到根資料夾）。
- 重新命名或搬移開啟中的檔案（或它所在的資料夾）時，分頁會跟著更新路徑；刪除時該分頁變成空白的新分頁。
- 重新命名或搬移檔案（例如貼上的圖片）或資料夾時，開啟的資料夾內所有 Markdown 檔指向它的相對連結與 `![[嵌入]]` 會自動更新，狀態列顯示更新了幾個檔案。在 App 以外改名不會更新。
- 以 `ReadDirectoryChangesW` 監看開啟的資料夾：外部新增／刪除／改名時樹自動更新；目前檔案被外部修改時，沒有未存檔變更就自動重新載入，有的話詢問要重新載入還是保留目前版本。
- 不顯示的項目：`.` 開頭的項目（.git、.vs…）、`node_modules`、`bin`、`obj`、Hidden／System 屬性的項目。

## 終端機

- 後端：`Platform::PseudoTerminal` 以 ConPTY（`CreatePseudoConsole`）啟動 `pwsh.exe`（找不到時用 `powershell.exe`），收送 UTF-8 VT 文字流。
- 前端：WebView2 載入 `Terminal/index.html`，以 xterm.js 6 顯示（附 fit、web-links、unicode11 外掛）；函式庫打包在 `Terminal/lib`，**不需網路**。
- 支援 16／256／True Color、替代畫面（vim、less、edit）、PSReadLine（Tab 補全、歷史、語法上色）、中文輸入法與寬字元、可點擊網址（交給系統瀏覽器）。
- 頁面量好行列數後才啟動 shell；面板大小改變時同步 `ResizePseudoConsole`。
- shell 結束（例如輸入 `exit`）後按 Enter 重新啟動；標題列有「清除畫面」與「重新啟動」按鈕。
- 從左側資料夾樹把檔案／資料夾拖到終端機：終端機上出現放置區，放開後在輸入列插入 `@完整路徑 `（路徑有空白時加引號，以 bracketed paste 送出），**不按 Enter**，給 claude 的 @檔案 用；按 Enter 才送出。
- 「在終端機開啟」與開啟新資料夾時，直接送出 `Set-Location -LiteralPath '...'`。
- 環境變數有 `NO_COLOR` 時，PowerShell 會拿掉輸出顏色（這是 PowerShell 的行為）。
- 外觀可在「設定」分頁調整（也可以在程式關閉時直接編輯 `settings.ini`）：

| 鍵 | 預設 | 說明 |
|---|---|---|
| `terminalFontFamily` | `'Cascadia Mono', Consolas, 'Microsoft JhengHei UI', monospace` | CSS font-family（要顯示 Nerd Font 圖示就改成已安裝的 Nerd Font） |
| `terminalFontSize` | `13` | 6～48 |
| `terminalTheme` | `auto` | `auto`（跟隨系統）／`dark`（Campbell）／`light`（One Half Light，自動提高對比） |
| `terminalColors` | （空） | 覆寫個別顏色，例：`background=#1e1e2e; foreground=#cdd6f4; red=#f38ba8`。可用鍵：background、foreground、cursor、cursorAccent、selectionBackground、black、red、green、yellow、blue、magenta、cyan、white 與 bright 開頭的版本（brightRed…） |

## Claude Code 監控

- 在 App 的終端機執行 `claude`（或按 Ribbon 的機器人按鈕／Ctrl+Shift+A），狀態列左側會顯示：● 灰 就緒、● 藍 執行中（工具名稱＋經過時間）、● 橘 需要你（權限詢問）、● 綠 已完成（這一輪的用時＋回覆摘要），以及 5 小時／7 天額度與重置倒數（超過 80% 變橘色；沒有訂閱額度時顯示 context 與費用）。
- 需要你或完成、且 App 不在前景時：閃工作列按鈕＋Windows 通知，點通知回到 App 並聚焦終端機。
- 原理：Claude Code 的 hooks 與 statusLine 指向 `AgentBridge.exe`（與 MarkdownShell.exe 同資料夾），它把 stdin 的 JSON 經 named pipe `\\.\pipe\MarkdownShell-<pid>` 送給 App。
  - 設定檔：App 產生 `%LOCALAPPDATA%\MarkdownShell\agent-settings.json`，以 `claude --settings` 帶入，**不修改** `~/.claude/settings.json`。
  - 終端機啟動 pwsh 時設環境變數 `MDSHELL_PIPE`，並用 `-NoExit -Command` 定義 `claude` 函式自動加上 `--settings`（只在 App 的終端機有效）。在 App 外執行的 claude 沒有這個變數，AgentBridge 會直接結束。
  - statusLine：沿用使用者原本的設定，AgentBridge 先把 JSON 轉給 App，再執行原本的指令（存在 `statusline-original.txt`）並印出結果，所以 claude 裡看到的 statusLine 不變。
- 限制：尚未被 Claude Code「信任」的資料夾不會執行 hooks；同一個終端機只追蹤一個 claude session。

## MCP（Lua 工具）

- App 終端機裡的 `claude` 會自動連上 App 的 MCP 伺服器 `markdown-shell`，工具（`mcp__markdown-shell__*`）由 **Lua 5.4** 腳本提供：
  讀取／取代目前文件（含未儲存的修改）、存檔、把檔案開到分頁、搜尋筆記、在狀態列顯示訊息。在 claude 中執行 `/mcp` 可看到工具清單。
- 內建工具在 `MarkdownShell/Mcp/tools/`（建置後複製到 exe 旁的 `Mcp\`）；自己的工具放 `%LOCALAPPDATA%\MarkdownShell\mcp-tools\*.lua`（設定 → Claude Code →「開啟資料夾」），同名覆蓋內建，**存檔即生效**。
- Lua 可用：`app.*`（操作 App）、`fs.*`／`io.open`（**只限開啟的資料夾內**，支援中文路徑）、`sys.exec`／`os.execute`（外部指令，不受限）、`json.*`、`print`（附在結果後）。寫法與 API 見 [`MarkdownShell/Mcp/README.md`](MarkdownShell/Mcp/README.md)。
- 原理：`--mcp-config %LOCALAPPDATA%\MarkdownShell\mcp-<pid>.json` 指定 stdio 伺服器 `AgentBridge.exe mcp MarkdownShell-<pid>-mcp`，
  它把 stdin／stdout 轉到 App 的 named pipe；App 端每個連線一條執行緒處理 JSON-RPC（`initialize`、`tools/list`、`tools/call`），
  每次都重新讀腳本、以全新的 lua_State 執行；`app.*` 送到 UI 執行緒。使用者工具資料夾變動時送 `notifications/tools/list_changed`。
- 設定檔隨 App 關閉刪除；`claude` 函式在終端機啟動時就帶上 `--mcp-config`，所以「提供 MCP 工具」關閉時伺服器仍在，只是工具清單為空。
- Lua 原始碼（5.4.9，MIT）在 `8-Project/Lua/`，編成靜態函式庫 `Lua.lib`（以 C++ 編譯，Lua 錯誤以例外展開）。

## 原始碼結構

分層（Core → Platform → Ui → Features → App）、模組地圖與 C++ 寫作規範見根目錄的 [`CPlusPlus.md`](../CPlusPlus.md)。建置前會自動執行 `tools/Check-CppRules.ps1` 檢查分層與檔案大小。

## 建置與執行

需求：Visual Studio 2026（含「WinUI 應用程式開發」/ Windows App SDK C++ 元件）、Windows SDK 10.0.26100。

```powershell
cd 8-Project
nuget restore MarkdownShell\packages.config -PackagesDirectory packages
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" MarkdownShell.sln /p:Configuration=Release /p:Platform=x64
.\x64\Release\MarkdownShell\MarkdownShell.exe
```

或直接用 Visual Studio 開啟 `MarkdownShell.sln`，按 F5。
程式為免安裝（unpackaged）並自帶 Windows App SDK 執行階段，不需要 MSIX 安裝。

## 快捷鍵

| 按鍵 | 功能 |
|---|---|
| Ctrl+O | 開啟資料夾 |
| F5 | 重新整理資料夾樹 |
| F2 / Delete（焦點在樹上） | 重新命名 / 刪除選取的項目 |
| Ctrl+S | 儲存目前檔案（焦點在預覽也有效） |
| Ctrl+1 / 2 / 3 | 編輯 / 分割 / 預覽（可直接編輯）模式 |
| Ctrl+Shift+A | 在終端機啟動 Claude Code（焦點在終端機時無效，直接打 `claude` 即可） |
| 終端機 Ctrl+C | 有選取時複製，否則中斷（^C） |
| 終端機 Ctrl+V / Ctrl+Shift+V / Shift+Insert | 貼上 |
| 終端機 右鍵 | 有選取時複製，否則貼上 |

焦點在終端機時，Ctrl+1/2/3 仍可切換模式；Ctrl+S 則交給 shell（PSReadLine 的往後搜尋），不會存檔。

## 檔案說明

| 檔案 | 說明 |
|---|---|
| `MainWindow.xaml(.h/.cpp)` | 主畫面版面與所有互動邏輯 |
| `SplitterBar.*` | 可拖曳分隔條（設定游標外觀） |
| `PseudoTerminal.*` | ConPTY：啟動 PowerShell、讀取／寫入執行緒、UTF-8 斷字處理、調整大小 |
| `TextFile.*` | 文字檔讀寫（UTF-8 / BOM / UTF-16 / 系統字碼頁，CRLF / LF） |
| `FolderWatcher.*` | 背景執行緒以 ReadDirectoryChangesW 監看資料夾變更 |
| `Settings.*` | 記住上次資料夾、面板大小、預覽模式與比例、終端機外觀：`%LOCALAPPDATA%\MarkdownShell\settings.ini` |
| `Terminal/` | 終端機頁（`index.html`、`terminal.js`、`terminal.css`）與 xterm.js `lib/`；建置時複製到 exe 旁 |
| `Mcp/` | MCP 內建 Lua 工具（`tools/*.lua`）與 Lua API 說明（`README.md`）；建置時複製到 exe 旁 |
| `../Lua/` | Lua 5.4.9 原始碼（未修改）與 `Lua.vcxproj`（靜態函式庫），授權見 `Lua/LICENSE.txt` |
| `Preview/` | 預覽頁（`index.html`、`preview.js`、`preview.css`；直接編輯 `live*.js`、`live.css`）與打包的函式庫 `lib/`（授權見 `lib/LICENSES`）；建置時複製到 exe 旁 |

## 已知限制（之後可擴充）

- 終端機只有一個工作階段（沒有分頁）。
- 捲動同步是依捲動比例，長圖片或圖表多時位置只會大致對齊。
