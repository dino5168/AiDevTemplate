# 進度

## 已完成
- [x] 1-系統初始畫面（2026-12-19）→ `History/2026-12-19-系統初始畫面.md`
- [x] 2-Markdown預覽（2026-12-19）→ `History/2026-12-19-Markdown預覽.md`
- [x] 3-檔案管理（2026-12-19）→ `History/2026-12-19-檔案管理.md`
- [x] 4-完整終端機（2026-12-19）→ `History/2026-12-19-完整終端機.md`
- [x] 2-Tasks/1-UI調整01（2026-12-20）→ `History/2026-12-20-UI調整01.md`
- [x] 升級 C++23（2026-12-21）→ `History/2026-12-21-升級C++23.md`
- [x] 5-C++程式設計管理（2026-12-21）→ `History/2026-12-21-C++程式設計管理.md`
- [x] 6-系統目標V1：Claude Code 監控（2026-12-21）→ `History/2026-12-21-系統目標V1.md`
- [x] 3-UI/1-Ui調整：分頁＋設定分頁（2026-12-21）→ `History/2026-12-21-Ui調整-分頁與設定.md`
- [x] 2-Tasks/2-功能新增顯示Png：圖片分頁（2026-12-21）→ `History/2026-12-21-圖片檢視.md`
- [x] 2-Tasks/3-Mcp功能：MCP 伺服器＋Lua 工具（2026-12-21）→ `History/2026-12-21-MCP與Lua.md`
- [x] 2-Tasks/6-拖曳檔案：從資料夾樹拖到終端機插入 @路徑（2026-12-21）→ `History/2026-12-21-拖曳檔案到終端機.md`
- [x] 2-Tasks/7-支援可以看PDF：PDF 分頁（2026-12-21）→ `History/2026-12-21-PDF檢視.md`
- [x] 2-Tasks/8-網站支援：網頁分頁（2026-12-21）→ `History/2026-12-21-網站支援.md`
- [x] 終端機起始資料夾是 C:\：原因是使用者 pwsh 設定檔的 `Set-Location C:\`，已刪除（2026-12-21）→ `History/2026-12-21-終端機起始資料夾.md`
- [x] 測試網站 `98-TestWeb/WebSite`：Three.js × Anime.js 範例頁（2026-12-21）→ `History/2026-12-21-測試網站ThreeAnime.md`
- [x] 2-Tasks/4-繪製圖形功能：畫布分頁（.canvas，2026-12-22）→ `History/2026-12-22-畫布.md`
- [x] 2-Tasks/繪圖/1-繪圖功能調整：畫布圖形、箭頭、樣式（2026-12-22）→ `History/2026-12-22-畫布圖形.md`
- [x] 2-Tasks/繪圖/2-繪圖功能畫面調整：停靠工具列、彩色圖示（2026-12-22）→ `History/2026-12-22-畫布工具列.md`
- [x] 2-Tasks/繪圖/3-圖示大小調整：單色同大小圖示、匯出 PNG（2026-12-22）→ `History/2026-12-22-畫布圖示與匯出PNG.md`
- [x] 2-Tasks/繪圖/4-箭頭連接點：同 draw.io 的多個連接點（2026-12-22）→ `History/2026-12-22-畫布連接點.md`
- [x] 4-C++Framework/1-輸出ps1：WinUI 3 專案產生器（2026-12-22）→ `History/2026-12-22-WinUI3專案產生器.md`
- [x] 2-Tasks/9-Markdown 編輯：預覽模式直接編輯（仿 Obsidian Live Preview，2026-12-22）→ `History/2026-12-22-即時編輯.md`
- [x] 2-Tasks/功能/1-複製貼上：Markdown 貼上截圖（2026-12-22）→ `History/2026-12-22-貼上圖片.md`

## 現況
- 三區版面、分隔條可拖曳、資料夾樹、編輯／儲存都可使用；Debug／Release x64 都能建置；語言標準 C++23（VS 18／v145）。
- 預覽模式（Ctrl+3）可直接編輯 Markdown：CodeMirror 6，游標碰到的元素才顯示符號；表格就地編輯、核取方塊可勾；停止輸入約 1 秒自動存檔（`Preview/live*.js`）。
- 貼上圖片：編輯框與預覽模式（含表格儲存格）按 Ctrl+V，截圖存成筆記旁的 `images/Pasted image 日期時間.png`，插入 `![](images/...)`。
- Markdown 預覽：編輯／分割／預覽三種模式（Ctrl+1/2/3），使用 markdown-it、highlight.js、Mermaid、KaTeX，GitHub 風格並跟隨系統深淺色，不需網路。
- 檔案管理：右鍵選單（新增、重新命名 F2、刪除 Delete 到資源回收筒、檔案總管、複製路徑、在終端機開啟）、拖曳搬移、`ReadDirectoryChangesW` 監看。
- 終端機：ConPTY（`Platform::PseudoTerminal`）＋ xterm.js 6（WebView2，`Terminal/`），支援 ANSI 色彩、vim 等互動程式、PSReadLine、中文寬字元；複製／貼上（Ctrl+C 有選取時複製、Ctrl+V、右鍵）；shell 結束後按 Enter 重新啟動；從資料夾樹拖檔案到終端機會插入 `@路徑 `（不按 Enter）。
- UI（仿 Obsidian）：啟動最大化；自訂標題列；左側 Ribbon、檔案總管圖示列；底部列左段＝資料夾名稱＋設定齒輪（與樹同寬）、右段＝狀態列；按鈕只用圖示＋ToolTip；圖示庫 Lucide（`Assets/Fonts/lucide.ttf`）。
- 圖片：樹上點 png／jpg／gif／bmp／webp…在分頁中顯示（符合視窗、Ctrl+滾輪縮放、雙擊 100%），`Features/ImageViewer`。
- PDF：樹上點 .pdf 在分頁中以 WebView2 內建 PDF 檢視器顯示（目錄、縮放、搜尋、列印），外部修改自動重新載入，`Features/PdfViewer`。
- 網頁：樹上點 .html 在分頁中以網頁顯示（`Features/WebViewer`）：根目錄＝檔案所在資料夾、`https://site.example/` 提供檔案（fetch、ES module 可用）；站內換頁在同一分頁開檔（← → 跟著走）、站外交給瀏覽器；根目錄內檔案變更自動重新載入；`</>`／Ctrl+U 切原始碼、F5、F12。測試網站：`99-TestWeb/WebSite`、`98-TestWeb/WebSite`（Three.js＋Anime.js，WebGL／CDN）。
- 畫布：樹上點 .canvas 或「新增畫布」（右鍵選單、樹上方按鈕、新分頁）在分頁中編輯（`Features/CanvasView`＋`Preview/canvas*.js`）：文字／筆記／圖片／網址卡片、群組、14 種圖形（流程圖、幾何、純文字、UML 類別）、可連接或獨立的箭頭、外框上多個連接點（矩形 16 個）、樣式面板、復原；四組工具列可停靠到八個位置，圖形與線條可直接拖到畫布；圖示單色、同大小；可將整份畫布匯出成 PNG；JSON Canvas 格式加上自訂欄位；停止操作約 1 秒自動存檔，切換分頁與關閉時也存；`</>`／Ctrl+U 切原始碼。
- 分頁：Content 區（右上）有分頁列（TabView），每個分頁一份文件、各自 ← → 歷史；＋／Ctrl+T 新分頁（捷徑頁）、Ctrl+W 關閉、Ctrl+點選開新分頁；重開 App 還原分頁。終端機仍在右下。
- 設定分頁（齒輪／Ctrl+,，不是彈出視窗）：一般（深淺色、啟動行為）、編輯器、終端機、Claude Code；改了立即套用並存檔。
- Claude Code 監控：終端機裡的 `claude` 透過 hooks／statusLine → `AgentBridge.exe` → named pipe 回報；狀態列左側顯示 就緒／執行中／需要你／已完成與 5h／7d 額度；不在前景時閃工作列＋Windows 通知。不修改 `~/.claude/settings.json`（用 `--settings`）。
- MCP（Lua 工具）：App 終端機的 `claude` 自動帶 `--mcp-config`，經 `AgentBridge.exe mcp` 連上 App 的 MCP 伺服器 `markdown-shell`；工具是 Lua 5.4 腳本（內建 7 個：get_workspace、read／replace／save_active_document、open_file、search_notes、show_status），使用者工具放 `%LOCALAPPDATA%\MarkdownShell\mcp-tools`，存檔即生效。Lua 檔案存取限開啟的資料夾，外部指令可用。API 文件 `8-Project/MarkdownShell/Mcp/README.md`。
- 原始碼分層：Core → Platform → Ui → Features → App（MainWindow 只接線），規範與模組地圖在 `CPlusPlus.md`；建置前自動跑 `8-Project/tools/Check-CppRules.ps1`。
- 設定檔：`%LOCALAPPDATA%\MarkdownShell\settings.ini`（視窗配置、分頁、設定分頁的所有偏好，含 `mcpEnabled`）
- 專案產生器：`4-C++Framework/createWinUI3.ps1 <目錄> [-Name 名稱]` 產生乾淨骨架＋示範 Feature；共用層與 vcxproj 取自 `8-Project`，其餘在 `4-C++Framework/template/`。

## 下一步
- 使用者用真正的截圖工具（Win+Shift+S）試貼上圖片（Debug、Release 都已含）。
- 分支 `canvas-connectors-winui3-generator` 已 push（2026-12-22，含畫布連接點、WinUI 3 專案產生器、即時編輯），尚未開 PR 合併到 `main`。
- 使用者試預覽模式直接編輯的手感：注音輸入、表格（Tab／Enter、滑過時的 +）、連結點一下就開啟是否合意（Debug、Release 都已含）。
- 使用者用 `createWinUI3.ps1` 產生一個真實專案試用，再決定要不要做 `-Features` 選配（見 `Backlog.md`）。
- 使用者試畫布連接點的手感（Debug、Release 都已含）：點的大小、吸附距離、選取時四角改為縮放。
- 使用者看新的單色圖示是否合意，並用真實的畫布試匯出 PNG（底色跟隨目前深淺色，是否要固定淺色或透明）。
- 使用者重新啟動 App 後試畫布工具列：拖曳停靠、從工具列拖圖形到畫布、雙擊連續畫，並確認重開 App 後工具列位置有保留（localStorage，只在 headless Chrome 測過重新載入）。
- 使用者重新啟動 App 後試畫布的圖形與箭頭（中文輸入法、自訂顏色的選色視窗沒有自動測試）。
- 使用者試畫布：從資料夾樹拖檔案到畫布、中文輸入法打字、同一個 .canvas 與 Obsidian 互開（這三項沒有自動測試）。Debug、Release 都已含畫布。
- 使用者用真實網站試網頁分頁（`99-TestWeb/WebSite`、自己的專案），確認根目錄規則是否合用、要不要「往上找 index.html」；試 F12、Ctrl+點選開新分頁。
- 在 App 網頁分頁開 `98-TestWeb/WebSite/index.html`，確認 WebGL 繪製、CDN 腳本可載入（`https://site.example/` 下引用外部 cdnjs）、五個按鈕動畫與 FPS 正常、改檔後自動重新載入。
- 確認重啟 App 後分頁有還原：2026-12-21 commit 36b0f45 後啟動 Debug 版，標題為「B.md — Markdown Shell」，作用中分頁已還原；其餘分頁與終端機是否停在開啟的資料夾仍待使用者確認。
- 使用者在 App 終端機的 claude 裡實際拖檔案試 @路徑（含有空白的路徑），確認 claude 能讀到。
- 使用者在 App 終端機實際用 claude 試 MCP 工具（`/mcp` 看清單），並試寫自己的 Lua 工具；提出要加的 app.* 函式。
- 使用者實際開幾個真實的 PDF（大檔、含中文、含連結）試 PDF 分頁，提出調整（例如：分頁快捷鍵在 PDF 有焦點時不作用）。
- 使用者實際操作圖片分頁、分頁與設定分頁，提出調整（專案 x64\Debug exe 已重新建置為最新版）。
- 使用者實際在 App 終端機使用 claude，確認：權限詢問時「需要你」、Windows 通知與點通知回到 App、statusLine 額度顯示。
- 之後：`2-Tasks/5-功能增加.md`（PlantUML，是否要做待使用者決定），或 `3-UI/` 下一個調整（候選項目見 `Backlog.md`，含 Agent V2）。
