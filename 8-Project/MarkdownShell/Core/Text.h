#pragma once
// 職責：字串小工具（大小寫、去空白、換行正規化、UTF-8 轉換）。
// 依賴：無

#include <string>
#include <string_view>

namespace Core
{
    std::wstring Lower(std::wstring s);
    std::wstring Trim(std::wstring const& s);                  // 去掉前後的空白與 Tab
    std::wstring NormalizeNewlines(std::wstring_view text);    // CRLF／CR → LF，用來比較編輯器與磁碟內容
    std::wstring CrToLf(std::wstring text);                    // WinUI TextBox 的 '\r' 換行 → '\n'
    std::string ToUtf8(std::wstring_view text);
    std::wstring FromUtf8(std::string_view bytes);             // 不合法的位元組變成 U+FFFD
}
