#pragma once
// 職責：讀取剪貼簿的圖片（螢幕截圖等），一律轉成 PNG。
// 依賴：無
// 執行緒：UI 執行緒

namespace Platform
{
    bool ClipboardHasImage();   // 有圖片而且沒有文字：Word、Excel 複製時兩者都有，以文字為準

    winrt::Windows::Foundation::IAsyncOperation<winrt::Windows::Storage::Streams::IBuffer> ReadClipboardPngAsync();   // 沒有圖片或讀取失敗時回傳 nullptr
}
