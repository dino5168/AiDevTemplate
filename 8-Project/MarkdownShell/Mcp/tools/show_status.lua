-- 內建工具：在狀態列顯示訊息
return {
  name = "show_status",
  description = "在 Markdown Shell 視窗底部的狀態列顯示一則簡短訊息給使用者看。",
  params = {
    message = { type = "string", description = "要顯示的訊息", required = true },
  },
  run = function(args)
    app.status(args.message)
    return "已顯示"
  end,
}
