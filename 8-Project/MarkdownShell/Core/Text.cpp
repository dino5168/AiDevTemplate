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

    std::string ToUtf8(std::wstring_view text)
    {
        if (text.empty()) return {};
        int len = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
        std::string out(static_cast<size_t>(len), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), len, nullptr, nullptr);
        return out;
    }

    std::wstring FromUtf8(std::string_view bytes)
    {
        if (bytes.empty()) return {};
        int len = MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), nullptr, 0);
        std::wstring out(static_cast<size_t>(len), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, bytes.data(), static_cast<int>(bytes.size()), out.data(), len);
        return out;
    }
}
