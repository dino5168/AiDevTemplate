-- 內建工具：取代編輯器中目前文件的全部文字（不寫入磁碟，使用者可以選擇不存檔）
return {
  name = "replace_active_document",
  description = "以新的文字取代 Markdown Shell 編輯器中目前文件的全部內容。只改編輯器（標成未儲存），"
    .. "要寫入磁碟請再呼叫 save_active_document。",
  params = {
    text = { type = "string", description = "新的完整文件內容", required = true },
  },
  run = function(args)
    app.set_text(args.text)
    return "已取代 " .. (app.active_file() or "目前文件") .. " 的內容（尚未儲存）"
  end,
}
