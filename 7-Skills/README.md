# 7-skills

可重複使用的 Claude Code skills（草稿區）。

## win-ui-test

在 Windows 本機啟動桌面程式、截圖，並用滑鼠鍵盤操作來做 UI 測試。

### 安裝成全域 skill（所有專案都能用）

```powershell
Copy-Item -Recurse -Force "C:\1-MyTools\Markdown-Shell\7-skills\win-ui-test" "$env:USERPROFILE\.claude\skills\"
```

或只給某個專案用：複製到該專案的 `.claude\skills\win-ui-test\`。

### 使用前提

- 在本機、有登入桌面的 Claude Code 裡執行（雲端或遠端 session 碰不到你的螢幕）。
- 測試期間不要鎖定螢幕，也不要搶滑鼠鍵盤。
- 權限用 auto mode，或在 settings 允許 PowerShell 指令。
