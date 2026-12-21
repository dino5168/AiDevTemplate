-- 內建工具：讀取編輯器中目前文件的內容（包含尚未儲存的修改）
return {
  name = "read_active_document",
  description = "讀取 Markdown Shell 編輯器中目前文件的文字（包含使用者尚未儲存的修改）。沒有開啟文字文件時回傳錯誤。",
  run = function()
    local text = app.get_text()
    if text == nil then
      return nil, "目前沒有開啟文字文件（可能是新分頁、設定頁或圖片）"
    end
    return { path = app.active_file(), text = text }
  end,
}
