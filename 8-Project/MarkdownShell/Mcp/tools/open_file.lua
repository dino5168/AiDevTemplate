-- 內建工具：在 Markdown Shell 的分頁中開啟檔案
return {
  name = "open_file",
  description = "在 Markdown Shell 開啟檔案（文字檔或圖片），讓使用者看到。相對路徑以開啟的資料夾為準；"
    .. "已經開著就切換到該分頁。",
  params = {
    path = { type = "string", description = "檔案路徑（相對於開啟的資料夾，或絕對路徑）", required = true },
    new_tab = { type = "boolean", description = "是否開在新分頁（預設 true）" },
  },
  run = function(args)
    local full = app.open_file(args.path, args.new_tab ~= false)
    return "已開啟 " .. full
  end,
}
