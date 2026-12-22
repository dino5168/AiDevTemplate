#pragma once
// 職責：settings.ini 讀寫。新增設定：加欄位，並在 Load／Save 各加一行。
// 依賴：Core/TextFile、Platform/Shell

#include <string>

namespace Platform
{
    // 免安裝程式沒有 ApplicationData，設定存在 %LOCALAPPDATA%\__APP__\settings.ini
    struct Settings
    {
        std::wstring sampleText;   // 示範 Feature 的文字（單行）

        static Settings Load();    // 沒有檔案或讀取失敗時回傳預設值
        void Save() const;
    };
}
