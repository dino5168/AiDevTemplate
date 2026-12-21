#pragma once
// 職責：監看資料夾變更（ReadDirectoryChangesW）。
// 依賴：無
// 執行緒：回呼在背景執行緒呼叫

#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include <vector>

namespace Platform
{
    // 以 ReadDirectoryChangesW 監看資料夾（含子資料夾）的新增、刪除、改名與內容變更。
    // 回呼在背景執行緒上呼叫；changed 為相對於監看資料夾的路徑，空集合代表「變更太多，請全部重新檢查」。
    class FolderWatcher
    {
    public:
        using Callback = std::function<void(std::vector<std::wstring> const& changed)>;

        FolderWatcher() = default;
        ~FolderWatcher() { Stop(); }
        FolderWatcher(FolderWatcher const&) = delete;
        FolderWatcher& operator=(FolderWatcher const&) = delete;

        bool Start(std::filesystem::path const& folder, Callback callback);
        void Stop();

    private:
        void Run(HANDLE directory, Callback callback);

        std::thread m_thread;
        HANDLE m_stopEvent{ nullptr };
    };
}
