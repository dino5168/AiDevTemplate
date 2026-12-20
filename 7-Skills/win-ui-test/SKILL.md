---
name: win-ui-test
description: 在 Windows 本機實際啟動桌面程式（WinUI 3 / WPF / WinForms / Win32），截圖看畫面，並用滑鼠、鍵盤操作它來做 UI 測試或驗證修改。使用者說「實際跑起來測」「操作畫面測試」「截圖看看」「點點看」「幫我驗證這個 UI 改動」，或專案是 Windows 桌面程式、需要確認改動在真實畫面上有效時使用。
---

# Windows 桌面程式 UI 測試

用 PowerShell 7 加上 Win32 API 來驅動受測程式，輔助函式都在 `scripts/ui.ps1`。
**PowerShell 工具每次呼叫都是全新狀態**，所以每次呼叫開頭都要重新載入並指定目標：

```powershell
. "<本 skill 目錄>\scripts\ui.ps1"; Set-UiTarget -Name MyApp
```

## 安全規則（一定要遵守）

1. **只在 scratchpad 的 sandbox 資料夾測試。** 先在 scratchpad 建立測試資料夾和假檔案，讓受測程式開啟這個資料夾。絕對不要在專案目錄或使用者的檔案上測試編輯、存檔、刪除或改名。
2. **送出輸入前一定先確認前景視窗。** `ui.ps1` 裡所有會送滑鼠或鍵盤的函式，都會先呼叫 `Assert-UiForeground`：如果前景視窗不屬於目標程式，就丟出 `ABORT` 例外，而且什麼都不送。看到 `ABORT` 就停下來，先截圖了解狀況。**不要**繞過這個檢查，自己直接呼叫 `keybd_event` 或 `mouse_event`。
3. **只關閉自己啟動的程式**（`Stop-UiApp` 只會停掉目標程式的 PID）。重建前若需要停掉舊的程式，只停受測程式本身。
4. **注意焦點在哪裡。** 例如點選檔案後焦點會跑到編輯器，這時按 Delete 會刪到編輯器裡的文字，不會刪除檔案。按鍵前先想清楚焦點在哪個控制項，不確定就先截圖。
5. 不要觸發會刪除或覆寫真實資料的動作；測試結束後確認 sandbox 以外的檔案都沒有變動。

## 標準流程

```powershell
# 1. 準備 sandbox
$sb = "<scratchpad>\sandbox"; New-Item -ItemType Directory -Force $sb | Out-Null
Set-Content "$sb\a.md" "# test" -Encoding utf8

# 2. 啟動並截圖（加格線方便讀座標）
. "<skill>\scripts\ui.ps1"
Start-UiApp -Path "<exe>" -ArgumentList $sb
Save-UiScreenshot "<scratchpad>\shot1.png" -Grid 100
```
3. 用 **Read 工具讀 PNG** 查看畫面，從格線估算目標座標。座標以**視窗左上角**為原點，和截圖的像素座標一致。
4. 操作後再截一次圖，確認結果。細節看不清楚時，用 `-Region x,y,w,h` 裁切放大。
5. 結束時呼叫 `Stop-UiApp`，並向使用者如實回報：哪些項目實測通過、哪些失敗、哪些沒有測。

## 函式一覽

| 函式 | 用途 |
|---|---|
| `Start-UiApp -Path exe [-ArgumentList ..] [-WorkingDirectory ..]` | 啟動程式、等待主視窗出現，並設為目標 |
| `Set-UiTarget -Name 程序名` / `-Id PID` | 指定已在執行的程式為目標（每次呼叫都要做） |
| `Get-UiRect` | 視窗在螢幕上的位置與大小 |
| `Save-UiScreenshot path [-Grid 100] [-Region x,y,w,h] [-Full] [-NoActivate]` | 截圖；`-Full` 會截整個虛擬桌面（彈出視窗跑到外面時用） |
| `Invoke-UiClick X Y [-Right] [-Double]` | 點擊、右鍵或雙擊 |
| `Invoke-UiDrag X1 Y1 X2 Y2 [-Steps 25]` | 拖曳（分段送真實的 move 事件） |
| `Invoke-UiScroll X Y -Notches n` | 滾輪；正數往上、負數往下 |
| `Send-UiKeys 'Ctrl+S','F2','Enter'` | 送組合鍵或功能鍵 |
| `Send-UiText '中文 text'` | 透過剪貼簿貼上文字（避開輸入法），之後會還原原本的剪貼簿 |
| `Test-UiForeground` / `Assert-UiForeground` | 檢查目標是否在前景，或把目標切到前景 |
| `Stop-UiApp` | 關閉目標程式 |

## 踩過的雷

- **切換前景**：背景程式不能直接 `SetForegroundWindow`，要先按下 Alt、呼叫 `SetForegroundWindow`、再放開 Alt（已內建在函式裡）。
- **滑鼠**：要用 `mouse_event` 送絕對座標。`SetCursorPos` 不會觸發 WinUI 的拖曳和 hover。拖曳需要分多段移動，不能一次跳到終點。
- **DPI**：腳本把自己設為 Per-Monitor DPI Aware，所有座標都是實體像素。
- **輸入法**：使用者用注音，直接送英文字母會被輸入法攔截。打字一律用 `Send-UiText`；必須逐鍵送時，先送 `Ctrl+Space` 切成英數。組合鍵（Ctrl+X 之類）不受影響。
- **終端機類程式**：如果環境變數有 `NO_COLOR`，啟動前先 `Remove-Item Env:NO_COLOR`，否則 PowerShell 輸出不會有顏色。每次工具呼叫的環境都會重設，所以這行要和 `Start-UiApp` 寫在**同一次呼叫**裡。
- **拖曳細目標**（分隔線之類）：按下前要先讓滑鼠在目標上停留，WinUI 才會收到 PointerEntered；`Invoke-UiDrag` 已內建這個動作。拖不動時，先用 `-Region` 放大，確認目標的確切 y（或 x）座標。
- **截圖會縮小**：視窗很大時，看到的圖可能被縮小。估座標要靠格線上的數字，不要用肉眼量；細節用 `-Region` 放大。`-Grid` 至少設 50，太密的話數字會疊在一起看不清。
- **程式從設定檔讀取開啟的資料夾**（沒有命令列參數）時：先備份設定檔，把路徑改成 sandbox，把測試包在 `try { … } finally { Stop-UiApp; 還原設定檔 }` 裡，最後比對 hash，確認和原本一致。
- **時機**：動畫、Flyout、ContentDialog 出現需要時間。操作後如果截圖結果不對，先等 300～500 ms 再截一次，不要馬上判定失敗。
- 每個專案把自己特有的雷（例如焦點陷阱、特定控制項的行為）記在該專案的 `CLAUDE.md`。
