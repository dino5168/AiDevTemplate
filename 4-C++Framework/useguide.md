# createWinUI3.ps1 使用說明

產生一個可直接建置的 WinUI 3（C++/WinRT）專案骨架，內含分層架構、一個示範 Feature 與 AI 開發流程文件。
產生後的專案是獨立的，不會隨本 repo 更新。

## 快速開始

在 PowerShell 7（`pwsh`）執行：

```powershell
cd D:\1-MyTools\AiDevTemplate\4-C++Framework
./createWinUI3.ps1 D:\Projects\MyApp
```

完成後用 Visual Studio 開啟 `D:\Projects\MyApp\8-Project\MyApp.sln`，平台選 **x64**，按 F5。

## 事前需求

| 需求 | 說明 |
|---|---|
| PowerShell 7 | 腳本用到 7 的語法，不能用 Windows PowerShell 5.1（`powershell.exe`） |
| Visual Studio | 需有 C++ 桌面開發工具與 Windows SDK。VS 18 用 v145 工具組，較舊版本用 v143 |
| nuget | `winget install Microsoft.NuGet`。沒有也能產生專案，但建置前要自己還原套件 |
| 完整的本 repo | 腳本會讀 `template/`、`../8-Project/`、`../.gitignore`，不能單獨複製 `.ps1` 到別處執行 |

## 參數

```powershell
./createWinUI3.ps1 [-Path] <目標目錄> [-Name <專案名稱>]
```

| 參數 | 必填 | 說明 |
|---|---|---|
| `-Path` | 是 | 目標目錄，必須不存在或是空的。可用相對路徑；含空白時加引號 |
| `-Name` | 否 | 專案名稱，也是 C++ namespace。預設取目錄名稱 |

專案名稱的限制：
- 只能用英文字母與數字，且以字母開頭（不可有 `-`、`_`、空白、中文）。
- 不可用（不分大小寫）：`Core`、`Platform`、`Ui`、`Features`、`App`、`MainWindow`、`Microsoft`、`Windows`、`winrt`、`std`、`wil`、`MarkdownShell`。

### 範例

```powershell
# 目錄名稱就是專案名稱
./createWinUI3.ps1 D:\Projects\MyApp

# 目錄名稱不能當 namespace 時，用 -Name 指定
./createWinUI3.ps1 D:\Projects\my-app -Name MyApp
./createWinUI3.ps1 "D:\My Projects\筆記工具" -Name NoteTool
```

## 產生的內容

```
MyApp/
├─ CLAUDE.md              AI 開發流程、建置指令、注意事項
├─ CPlusPlus.md           C++ 規範與模組地圖
├─ progress.md            現況與下一步
├─ Backlog.md             候選功能與已知限制
├─ .gitignore
├─ 1-Plan/                需求檔（從「1-第一個需求.md」開始寫）
├─ History/               每輪的細節記錄
└─ 8-Project/
   ├─ MyApp.sln
   ├─ packages/           NuGet 套件（還原後才有）
   ├─ tools/Check-CppRules.ps1   每次建置前自動檢查分層規則，違規會讓建置失敗
   └─ MyApp/
      ├─ App.xaml、MainWindow.xaml …   組裝與接線
      ├─ Features/Sample/  示範 Feature
      ├─ Ui/               對話框、圖示、WebView2 初始化
      ├─ Platform/         設定檔、Shell API、執行外部程式、監看資料夾
      ├─ Core/             字串、路徑、檔案讀寫
      └─ Assets/Fonts/     Lucide 圖示字型
```

## 用命令列建置

在產生的專案根目錄執行。套件已由腳本還原時，可略過第一行：

```powershell
cd D:\Projects\MyApp
nuget restore 8-Project\MyApp\packages.config -PackagesDirectory 8-Project\packages
& "C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe" 8-Project\MyApp.sln /p:Configuration=Debug /p:Platform=x64 /m /v:minimal /nologo
& .\8-Project\x64\Debug\MyApp\MyApp.exe
```

- MSBuild 路徑以 VS 18 Community 為例，其他版本請自行調整。
- 重建前先關閉程式，否則 exe 會被鎖住。
- x64 的 Debug／Release 已驗證可建置；ARM64 有設定但尚未測試。

## 產生之後

1. 在 `CLAUDE.md` 開頭用一句話寫明程式用途。
2. 在 `1-Plan/1-第一個需求.md` 寫第一個需求，再請 AI 依 `CLAUDE.md` 的流程開發。
3. 新功能照 `Features/Sample` 的寫法，開新的 `Features/<功能>/`；新增的 `.h`／`.cpp` 要加進 `MyApp.vcxproj`。
4. 有自己的功能後可刪除 Sample。要一併移除 `MainWindow.xaml(.h/.cpp)` 的接線、`Settings` 的 `sampleText`，以及 `.vcxproj` 的項目。
5. 換成自己的圖示：取代 `8-Project/MyApp/AppIcon.ico`（預設是 Markdown Shell 的圖示）。

程式設定存在 `%LOCALAPPDATA%\MyApp\settings.ini`。

## 常見問題

| 訊息或狀況 | 處理方式 |
|---|---|
| 出現語法錯誤（例如 `?` 附近） | 用到 PowerShell 5.1 了，改用 `pwsh` |
| 因執行原則無法執行腳本 | `pwsh -ExecutionPolicy Bypass -File .\createWinUI3.ps1 D:\Projects\MyApp` |
| 專案名稱「…」不能當 C++ namespace | 用 `-Name` 指定只含英文字母與數字的名稱 |
| 專案名稱「…」會與現有的 namespace 或型別衝突 | 換一個名稱 |
| 目標目錄不是空的 | 換目錄，或自行確認內容後清空；腳本不會覆蓋既有檔案 |
| 找不到 nuget（警告） | 專案已產生。安裝 nuget 後，執行警告中附的還原指令 |
| NuGet 還原失敗 | 專案已產生，**不必重跑腳本**。排除問題後，執行訊息中附的還原指令 |
| 來源缺少檔案／vcxproj 裁剪不完整 | 本 repo 的 `8-Project` 結構改了，需更新腳本（見下節） |
| 建置警告 MSB8027／LNK4042 | 來自 WindowsAppSDK 套件，可忽略 |

## 維護這個腳本

| 要改什麼 | 改哪裡 |
|---|---|
| 共用層程式碼、NuGet 版本、編譯選項 | 直接改 `8-Project/MarkdownShell`，下次產生時自動帶入 |
| 多帶入一個共用模組 | 加到腳本的 `$sharedModules`；它 include 的模組也要一起列 |
| MainWindow、Settings、示範 Feature、流程文件 | 改 `template/` |
| C++ 規範 | `template/CPlusPlus.md` 是副本，根目錄的 `CPlusPlus.md` 有改時要手動同步 |

`template/` 的檔名與內容中，`__APP__` 會換成專案名稱，`__GUID__` 會換成新的專案 GUID。
