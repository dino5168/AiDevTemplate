# Backlog

尚未排入 `1-Plan/` 的候選功能與已知限制。挑選項目時寫成 `1-Plan/N-標題.md`，並從這裡刪除；完成紀錄放 `History/`。

## 終端機
- [ ] 多分頁
- [ ] 搜尋（xterm addon-search）
- [ ] Ctrl+滾輪縮放字級
- [ ] 拖檔案到終端機：檔案在開啟的資料夾內時改插入相對路徑（較短）；支援一次拖多個項目；支援從 Windows 檔案總管拖入（WebView2 目前會自己吃掉外部拖放）

## 預覽
- [ ] 依行號精準同步捲動
- [ ] `[[wikilink]]` 連結（找不到時可新建）
- [ ] 在預覽中勾選核取方塊時回寫原文

## 圖片檢視
- [ ] SVG 顯示（`SvgImageSource`；目前 .svg 不在可開啟清單）
- [ ] 工具列：符合視窗／100%／放大縮小按鈕、旋轉、複製圖片到剪貼簿
- [ ] 透明背景顯示棋盤格
- [ ] 雙擊放大到 100% 時以點擊位置為中心（目前從左上角開始）

## PDF 檢視
- [ ] PDF 有焦點時分頁快捷鍵（Ctrl+W、Ctrl+Tab）與 Ctrl+F 不作用：攔 WebView2 的 `AcceleratorKeyPressed` 轉給 Tabs，Ctrl+F 放行給檢視器
- [ ] 記住每個 PDF 的頁碼（重開 App 或在分頁間切換不同 PDF 時回到原頁）
- [ ] 預覽中嵌入 PDF（`![[檔.pdf]]` → iframe）

## 網頁檢視
- [ ] 網頁有焦點時分頁快捷鍵（Ctrl+W／T／Tab、Alt+←→、Ctrl+U）收不到：可沿用 F5／F12 的注入 script 轉送
- [ ] 根目錄可指定：從樹點子資料夾的頁面時，往上找最近的 index.html 或用開啟的資料夾當根目錄（目前＝檔案所在資料夾，`/xxx`、`../` 到不了上層）
- [ ] 以原始碼編輯時即時預覽（分割模式右側顯示網頁，而不是語法上色的原始碼）
- [ ] 「在瀏覽器開啟」按鈕（需要本機 HTTP 伺服器，或直接用 file:///）
- [ ] 記住每頁的捲動位置（← → 回到上一頁時目前從頂端開始）

## 檔案管理
- [ ] 複製／貼上
- [ ] 多選
- [ ] 從檔案總管拖檔案進來
- [ ] 復原（Ctrl+Z）

## 程式碼品質
- [ ] Core 層加單元測試（例如 vcpkg 的 GoogleTest／Catch2，需先取得使用者同意加入函式庫）
- [ ] 依規範清理舊模組：`Platform/Settings.cpp` 改用 `Platform/Shell` 的 `LocalAppDataFolder()`；`Core::TextFile::Save` 改回傳 `std::expected`

## MCP／Lua
- [ ] 更多 app.* 函式：選取範圍讀寫、游標位置插入文字、切換編輯／預覽模式、新增檔案、關閉分頁、取得預覽 HTML
- [ ] Lua `require`：允許工具資料夾下的 `lib/` 共用模組
- [ ] 支援 `notifications/cancelled`（目前取消只在 App 關閉時生效；同一連線的請求依序處理）
- [ ] 開啟的資料夾內的專案工具（例如 `.markdownshell/tools/*.lua`），需先詢問使用者是否信任
- [ ] MCP resources／prompts（例如把目前文件當 resource）
- [ ] 設定頁顯示已載入的工具清單與載入錯誤
- [ ] 在 App 外執行的 claude 也能連（例如寫入專案的 `.mcp.json`）

## 已知限制
- 只監看開啟的資料夾；從預覽連結開啟、位於資料夾外的檔案不會偵測外部修改。
- 分頁共用一個 TextBox：切換分頁後，該文件的復原（Ctrl+Z）紀錄會清掉。
- 非作用中分頁的外部修改，要切回該分頁時才檢查。
- 網頁分頁：所有分頁共用一個 WebView2，切換到另一個網頁分頁會重新載入（同一頁切回來才保留捲動位置）；網頁內的 localStorage 等以 `https://site.example` 為來源，不同網站共用。
- 網頁分頁的原始碼模式跟隨全域的編輯／分割／預覽模式：在預覽模式下看到的是語法上色的原始碼，要 Ctrl+1 才能編輯。
- 焦點在預覽或終端機（WebView2）時，分頁快捷鍵（Ctrl+T／W／Tab、Alt+←→、Ctrl+,）收不到，需先點編輯器或分頁列。
- 右鍵選單（MenuFlyout）在 App 設為與系統不同的深淺色時，可能仍跟隨系統配色（未驗證）。
- MCP：`claude` 函式在終端機啟動時就帶上 `--mcp-config`；設定中關閉 MCP 只會讓工具清單變空，不會移除伺服器。
- MCP：app.set_text 以 TextBox.Text 取代整份內容，編輯器的復原（Ctrl+Z）紀錄會清掉。
- Lua：`sys.exec`／`os.execute` 不受資料夾限制（使用者選擇開放）；`io.lines(檔名)` 讀完不自動關檔（交給 GC）。

## UI（仿 Obsidian）後續點子
- 分頁：拖出成獨立視窗、左右分割兩個分頁、釘選分頁、最近開啟的檔案清單（新分頁頁面）。
- 設定頁：快捷鍵一覽與自訂、開啟設定檔資料夾按鈕。
- Ribbon 加「顯示／隱藏資料夾樹」「顯示／隱藏終端機」切換。
- 深色配色改用 Obsidian 色票（側欄較深、編輯區較淺），目前沿用 Mica＋系統色。
- 檔案總管加排序方式按鈕。

## Agent（系統目標 V2 以後，參考 Orca ADE）
- [ ] 多任務：多個終端機分頁，各跑一個 Agent，並有任務清單（Todo / In progress / Done）
- [ ] 每個任務自動建立 git worktree 與分支
- [ ] 監看 worktree 的檔案變化，即時顯示並排的 git diff
- [ ] 協調者／工作者的多 Agent 編排（用結構化訊息回報，例如 worker_done）
- [ ] 支援 Codex 等其他 Agent CLI
- [ ] 終端機多分頁後，每個分頁各自追蹤一個 claude session（目前只追蹤一個）
- [ ] 尚未信任的資料夾不會執行 hooks：偵測到 claude 在跑卻收不到 hook 時提示使用者
