# Markdown Shell

WinUI 3 (C++/WinRT) 桌面程式：左資料夾樹｜右上 Markdown 編輯器｜右下 PowerShell。

## 滾動式開發流程
1. 需求在 `1-Plan/N-標題.md`（依編號遞增），先讀 `progress.md` 再讀最新的需求檔。
2. 需求不清楚先問使用者，再動手。
3. 完成一輪後：更新 `progress.md`（只留現況與下一步）、在 `History/` 新增 `YYYY-MM-DD-標題.md`（細節記錄放這裡，不放 progress）。
4. 平時不必讀 `History/`，需要查過去決策時才讀。
5. 候選功能與已知限制記在 `Backlog.md`（不放 progress），只在規劃下一輪時才讀；完成一輪時把新發現的限制或點子加進去，已排入需求的項目從中刪除。
6. 工作告一段落（progress.md / History 已更新）時，主動提醒使用者執行 `/clear` 以節省 token。

## 路徑
- 原始碼：`8-Project/MarkdownShell/`，方案 `8-Project/MarkdownShell.sln`
- 說明：`8-Project/README.md`
- **寫或改 C++ 前先讀 `CPlusPlus.md`**（分層規則、Feature 寫法、模組地圖）；建置前會自動跑 `8-Project/tools/Check-CppRules.ps1`，違規就建置失敗。

## 建置
```powershell
cd C:\1-MyTools\Markdown-Shell\8-Project
nuget restore MarkdownShell\packages.config -PackagesDirectory packages   # 首次
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" MarkdownShell.sln /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo
```
重建前先 `Stop-Process -Name MarkdownShell -Force`。

## 規則（踩過的雷）
- **測試只能在 scratchpad 的 sandbox 資料夾**，絕不可在專案內或使用者檔案上測編輯／存檔。
- `.idl` 只能用 ASCII（中文註解會被 MIDL 以 CP950 讀壞）。
- `using namespace` 要寫 `winrt::Microsoft::...`（全域有 `::Microsoft` 會衝突）；pch 已定義 `NOMINMAX`。
- 套件用 packages.config，WinAppSDK 1.7 需同時列 `Microsoft.Web.WebView2`；新增套件要手動加 vcxproj 的 Import。
- UI 自動化測試：**每次送滑鼠／鍵盤前先確認前景視窗是 MarkdownShell**（SetForegroundWindow 後檢查 GetForegroundWindow 的 PID，不是就中止），否則會誤操作使用者的其他程式。滑鼠移動要用 `mouse_event` 絕對座標（SetCursorPos 不會觸發 WinUI 拖曳），中文輸入用剪貼簿貼上（避開 IME）。
- 測終端機：先 `Remove-Item Env:NO_COLOR` 再啟動程式（否則 PowerShell 輸出沒有顏色）；英文按鍵會被注音攔截，先送 Ctrl+Space 切英數，或用剪貼簿＋Ctrl+V。
