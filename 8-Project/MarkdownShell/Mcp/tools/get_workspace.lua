-- 內建工具：目前的工作區（開啟的資料夾、目前文件、分頁）
return {
  name = "get_workspace",
  description = "取得 Markdown Shell 目前開啟的資料夾、作用中的檔案與所有分頁的檔案路徑。",
  run = function()
    return {
      folder = app.folder(),
      active_file = app.active_file(),
      tabs = app.tabs(),
    }
  end,
}
