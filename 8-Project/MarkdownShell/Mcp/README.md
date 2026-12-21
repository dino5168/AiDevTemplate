# Markdown Shell 的 MCP 工具（Lua）

在 App 終端機裡執行 `claude` 時，Claude Code 會自動連上 Markdown Shell 的 MCP 伺服器（`markdown-shell`），
工具名稱是 `mcp__markdown-shell__<工具名稱>`。每個工具都是一個 Lua 5.4 腳本。

## 工具放哪裡

| 位置 | 說明 |
|---|---|
| `<exe 資料夾>\Mcp\tools\*.lua` | 內建工具（更新 App 時會被覆蓋，不要改這裡） |
| `%LOCALAPPDATA%\MarkdownShell\mcp-tools\*.lua` | 自己的工具；同名時覆蓋內建工具。設定 → Claude Code →「開啟資料夾」 |

- 每次 Claude 取得工具清單或呼叫工具時都會重新讀取腳本，**存檔就生效**（使用者資料夾有變動時會通知 claude 重新取得清單）。
- 腳本載入失敗時，原因會顯示在狀態列；也可以在 claude 中執行 `/mcp` 查看。
- 設定 → Claude Code →「提供 MCP 工具」關閉時，工具清單是空的。

## 工具的寫法

```lua
return {
  name = "word_count",                 -- 可省略（預設是檔名）；只能用英數字、_、-
  description = "計算目前文件的字數",   -- 給模型看的說明，寫清楚何時該用
  params = {                           -- 參數（會轉成 JSON Schema）
    include_spaces = { type = "boolean", description = "是否計入空白" },
    -- name = { type = "string", description = "...", required = true, enum = { "a", "b" } },
    -- 簡寫：name = "string"
  },
  -- inputSchema = { ... },            -- 或直接給完整的 JSON Schema（取代 params）
  timeout = 30,                        -- 秒，預設 120
  run = function(args)
    local text = app.get_text() or ""
    if not args.include_spaces then text = text:gsub("%s", "") end
    return utf8.len(text)
  end,
}
```

`run` 的回傳值：

| 回傳 | 結果 |
|---|---|
| 字串／數字／布林 | 轉成文字 |
| 表格 | 轉成 JSON 文字 |
| `nil, "訊息"` 或 `error("訊息")` | 工具錯誤（Claude 會看到訊息與 traceback） |
| `nil` | 「完成」 |

`print(...)`、`io.write(...)` 的輸出會附加在結果後面（`--- print ---` 之後），方便除錯。

## 可用的函式

### app.*（操作 App，在 UI 執行緒執行，最多等 10 秒）

| 函式 | 說明 |
|---|---|
| `app.folder()` | 開啟的資料夾；沒有則 `nil` |
| `app.active_file()` | 目前分頁的檔案；沒有則 `nil` |
| `app.get_text()` | 目前文件的文字（含未儲存的修改，換行 `\n`）；不是文字文件則 `nil` |
| `app.set_text(text)` | 取代目前文件的全部文字（標成未儲存，不寫入磁碟） |
| `app.save()` | 儲存目前文件，回傳 `true`／`false` |
| `app.open_file(path [, new_tab=true])` | 在分頁開啟資料夾內的文字檔或圖片，回傳絕對路徑 |
| `app.tabs()` | 分頁中的檔案路徑陣列 |
| `app.status(text)` | 在狀態列顯示訊息 |

### fs.*（檔案，只限開啟的資料夾內）

路徑是 UTF-8 字串，相對路徑以開啟的資料夾為準；超出資料夾（含 `..`、連結）會丟出錯誤。失敗時丟出錯誤。

| 函式 | 說明 |
|---|---|
| `fs.read(path)` | 讀整個檔案（位元組字串） |
| `fs.write(path, data)` / `fs.append(path, data)` | 寫入／附加（會自動建立上層資料夾） |
| `fs.exists(path)` / `fs.isdir(path)` | 是否存在／是否為資料夾 |
| `fs.list([path="." [, recursive=false]])` | `{ name, path（相對、/ 分隔）, dir, size }` 陣列；遞迴時略過 `.` 開頭、node_modules、bin、obj；最多 20000 筆 |
| `fs.mkdir(path)` | 建立資料夾（含上層） |
| `fs.remove(path)` | 刪除檔案或空資料夾（永久刪除，不進資源回收筒） |
| `fs.rename(from, to)` | 改名／搬移 |
| `fs.root()` / `fs.abs(path)` | 開啟的資料夾／解析後的絕對路徑 |

標準函式中 `io.open`、`io.lines(檔名)`、`os.remove`、`os.rename` 也可用，同樣只限資料夾內，且支援中文路徑。

### 外部指令

| 函式 | 說明 |
|---|---|
| `sys.exec(command [, opts])` | 回傳 `{ code, output, timed_out }`（stdout＋stderr 合併，UTF-8）。`opts.shell`＝`"pwsh"`（預設）／`"cmd"`／`"none"`（直接執行）；`opts.timeout` 秒（預設 60）；`opts.cwd` 工作資料夾（只限資料夾內，預設開啟的資料夾） |
| `os.execute(command)` | 以 cmd.exe 執行，回傳 `true｜nil, "exit", 結束代碼`；輸出附加在結果後面 |
| `sys.sleep(ms)` | 等待（可被取消） |

外部指令**不受**資料夾限制（它能做任何事），請只放自己信任的腳本。逾時或取消時整個行程樹會被結束。

### 其他

- `json.encode(value)`、`json.decode(text)`、`json.null`、`json.array([t])`（標成陣列，空表格會編成 `[]`；由 JSON 陣列轉來的表格已經標好）
- 標準函式庫：`string`、`table`、`math`、`utf8`、`coroutine`、`os.time`／`os.clock`／`os.date`／`os.getenv`
- 已移除：`require`、`dofile`、`loadfile`、`io.popen`、`os.exit`、`os.setlocale`、`os.tmpname`、`debug`

## 執行環境

- 每次呼叫都是全新的 Lua 環境（全域變數不會保留到下一次）。
- 同一個 claude 連線的呼叫依序執行；逾時（`timeout`）或 App 關閉時會中斷腳本。
- 記憶體上限 256 MB。
