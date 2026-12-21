#pragma once
// 職責：Obsidian 的 ![[檔名]] 嵌入：從文字找出名稱，並解析成 Core/FileUrl 的網址（含快取）。
// 依賴：Core/Text、Core/FileUrl

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace Core
{
    // 取出所有 ![[名稱|...]] 的名稱（與 preview.js 的解析方式一致）
    std::vector<std::wstring> FindEmbeds(std::wstring const& text);

    // 依序找：目前檔案的資料夾 → 開啟的資料夾 → 目前資料夾底下 → 開啟的資料夾底下
    class EmbedResolver
    {
    public:
        void SetFolders(std::filesystem::path const& root, std::filesystem::path const& docFolder);   // 有變動時清除快取
        void Clear();
        std::wstring Resolve(std::wstring const& name);   // 找不到回傳空字串

    private:
        std::filesystem::path m_root;
        std::filesystem::path m_docFolder;
        std::unordered_map<std::wstring, std::wstring> m_cache;
    };
}
