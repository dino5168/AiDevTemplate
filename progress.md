# 進度

## 已完成
- [x] 1-系統初始畫面（2026-12-19）→ `History/2026-12-19-系統初始畫面.md`
- [x] 2-Markdown預覽（2026-12-19）→ `History/2026-12-19-Markdown預覽.md`
- [x] 3-檔案管理（2026-12-19）→ `History/2026-12-19-檔案管理.md`
- [x] 4-完整終端機（2026-12-19）→ `History/2026-12-19-完整終端機.md`
- [x] 2-Tasks/1-UI調整01（2026-12-20）→ `History/2026-12-20-UI調整01.md`

## 現況
- 三區版面、分隔條可拖曳、資料夾樹、編輯／儲存都可使用；Debug／Release x64 都能建置。
- Markdown 預覽：編輯／分割／預覽三種模式（Ctrl+1/2/3），使用 markdown-it、highlight.js、Mermaid、KaTeX，GitHub 風格並跟隨系統深淺色，不需網路。
- 檔案管理：右鍵選單（新增、重新命名 F2、刪除 Delete 到資源回收筒、檔案總管、複製路徑、在終端機開啟）、拖曳搬移、`ReadDirectoryChangesW` 監看。
- 終端機：ConPTY（`PseudoTerminal`）＋ xterm.js 6（WebView2，`Terminal/`），支援 ANSI 色彩、vim 等互動程式、PSReadLine、中文寬字元；複製／貼上（Ctrl+C 有選取時複製、Ctrl+V、右鍵）；shell 結束後按 Enter 重新啟動。
- UI（仿 Obsidian，第一版待使用者看畫面調整）：啟動最大化；自訂標題列（隱藏原生標題列）；左側 Ribbon、檔案總管圖示列、編輯器模式圖示、底部狀態列；按鈕只用圖示＋ToolTip；新增／重新命名在樹上就地編輯；圖示庫 Lucide（`Assets/Fonts/lucide.ttf`）。
- 設定檔：`%LOCALAPPDATA%\MarkdownShell\settings.ini`（上次開啟的資料夾、面板大小、預覽模式與比例、終端機字型／字級／主題／自訂顏色）

## 下一步
等待使用者看過 UI 第一版後的調整意見（`2-Tasks/`），或 `1-Plan/5-*.md` 需求（候選項目見 `Backlog.md`）。
