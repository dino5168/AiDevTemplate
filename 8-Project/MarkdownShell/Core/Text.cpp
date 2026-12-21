#include "pch.h"
#include "Core/Text.h"

#include <cwctype>

namespace Core
{
    std::wstring Lower(std::wstring s)
    {
        std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        return s;
    }

    std::wstring Trim(std::wstring const& s)
    {
        auto b = s.find_first_not_of(L" \t");
        if (b == std::wstring::npos) return {};
        auto e = s.find_last_not_of(L" \t");
        return s.substr(b, e - b + 1);
    }

    std::wstring NormalizeNewlines(std::wstring_view text)
    {
        std::wstring out;
        out.reserve(text.size());
        for (size_t i = 0; i < text.size(); ++i)
        {
            if (text[i] == L'\r')
            {
                out += L'\n';
                if (i + 1 < text.size() && text[i + 1] == L'\n') ++i;
            }
            else
            {
                out += text[i];
            }
        }
        return out;
    }

    std::wstring CrToLf(std::wstring text)
    {
        std::replace(text.begin(), text.end(), L'\r', L'\n');
        return text;
    }
}
