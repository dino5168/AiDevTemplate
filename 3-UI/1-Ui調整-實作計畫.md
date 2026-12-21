# 1-Ui調整 實作計畫

## 與使用者確認的決定（2026-12-21）
- 終端機：保留在右下（分頁只套用在上方 Content 區）。
- 分頁：完整多分頁。點樹上檔案＝在目前分頁開啟；Ctrl+點選／右鍵「在新分頁開啟」＝新分頁；＋開「新分頁」（空白頁＋捷徑）；每個分頁各有 ← → 歷史；重開 App 還原分頁。
- 設定分頁項目：一般、編輯器、終端機、Claude Code 監控。改了立即套用、立即存檔（不需按儲存）。
- 左側：保留 Ribbon；狀態列那一列的左段（寬度跟資料夾樹同步）放資料夾名稱＋設定齒輪。

## 版面
```
標題列
Ribbon │ 資料夾樹            │ [分頁1][分頁2 ✕][＋]          ← TabView 只當分頁列
       │                     │ ← →   檔名 ●        [編輯|分割|預覽]
       │                     │ 內容：編輯器＋預覽 / 新分頁 / 設定
       │                     │──────────────────────────────
       │                     │ PowerShell
       ├─────────────────────┼──────────────────────────────
       │ 資料夾名稱     ⚙    │ Claude 狀態…          狀態文字
```

## 架構
- `Features/Editor`：改成多文件。仍只有一個 TextBox，切換分頁時把目前內容存回該文件、載入另一份（文字、已存內容、格式、修改時間、捲動位置、← → 歷史）。新檔 `EditorDocuments.cpp`。
- `Features/Tabs`（新）：分頁列（TabView）、← → 按鈕、三種內容面板切換（檔案／新分頁／設定）、快捷鍵。只管 UI 與分頁 id，文件內容由 Editor 管，App 接線。
- `Features/SettingsPage`（新）：在 Content 區用程式碼建立設定畫面；變更時透過 Hook 通知 App 存檔與套用。
- `Features/Layout`：多一個狀態列左段欄寬（跟資料夾樹同步）。
- `Platform/Settings`：新增 restoreLastFolder、appTheme、editorFontFamily/Size/Wrap、startupViewMode、agentNotify/agentFlash/agentShowUsage、openTabs/activeTab。
- 外觀（深／淺／跟隨系統）：RootGrid.RequestedTheme ＋兩個 WebView2 的 PreferredColorScheme。

## 快捷鍵
Ctrl+T 新分頁、Ctrl+W 關閉分頁、Ctrl+Tab／Ctrl+Shift+Tab 切換、Alt+← / Alt+→ 上一頁／下一頁、Ctrl+, 設定。

## 已知限制（記到 Backlog）
- 切換分頁後 TextBox 的復原（Ctrl+Z）紀錄會清掉。
- 非作用中分頁的外部修改在切回該分頁時才檢查。
