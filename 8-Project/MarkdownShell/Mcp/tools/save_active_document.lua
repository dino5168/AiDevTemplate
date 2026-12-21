-- 內建工具：儲存目前文件
return {
  name = "save_active_document",
  description = "把 Markdown Shell 編輯器中目前的文件存檔。",
  run = function()
    if not app.save() then
      return nil, "存檔失敗或沒有開啟文件"
    end
    return "已儲存 " .. app.active_file()
  end,
}
