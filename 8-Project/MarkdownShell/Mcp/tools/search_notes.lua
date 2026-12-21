-- 內建工具：在開啟的資料夾中搜尋 Markdown 筆記（示範 fs.list／fs.read）
local function lower(s) return string.lower(s) end

return {
  name = "search_notes",
  description = "在 Markdown Shell 開啟的資料夾中搜尋 .md 檔（不分大小寫，略過 . 開頭與 node_modules 等隱藏資料夾），"
    .. "回傳符合的檔案、行號與該行內容。",
  params = {
    query = { type = "string", description = "要找的文字", required = true },
    max_results = { type = "integer", description = "最多回傳幾筆（預設 50）" },
  },
  timeout = 60,
  run = function(args)
    local query = lower(args.query)
    if query == "" then return nil, "query 不可為空" end
    local limit = args.max_results or 50
    local results = {}
    for _, entry in ipairs(fs.list(".", true)) do
      if not entry.dir and lower(entry.name):match("%.md$") then
        local ok, content = pcall(fs.read, entry.path)
        local number = 0
        for line in ((ok and content or "") .. "\n"):gmatch("([^\n]*)\n") do
          number = number + 1
          if lower(line):find(query, 1, true) then
            results[#results + 1] = { file = entry.path, line = number, text = line:sub(1, 200) }
            if #results >= limit then return results end
          end
        end
      end
    end
    if #results == 0 then return "找不到「" .. args.query .. "」" end
    return results
  end,
}
