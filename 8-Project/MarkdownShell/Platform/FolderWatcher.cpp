#include "pch.h"
#include "Platform/FolderWatcher.h"

namespace Platform
{
    bool FolderWatcher::Start(std::filesystem::path const& folder, Callback callback)
    {
        Stop();

        HANDLE directory = CreateFileW(folder.c_str(), FILE_LIST_DIRECTORY,
            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
        if (directory == INVALID_HANDLE_VALUE) return false;

        m_stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!m_stopEvent)
        {
            CloseHandle(directory);
            return false;
        }
        m_thread = std::thread(&FolderWatcher::Run, this, directory, std::move(callback));
        return true;
    }

    void FolderWatcher::Stop()
    {
        if (m_stopEvent) SetEvent(m_stopEvent);
        if (m_thread.joinable()) m_thread.join();
        if (m_stopEvent)
        {
            CloseHandle(m_stopEvent);
            m_stopEvent = nullptr;
        }
    }

    void FolderWatcher::Run(HANDLE directory, Callback callback)
    {
        constexpr DWORD Filter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME |
            FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE;

        std::vector<BYTE> buffer(64 * 1024);   // 對齊 DWORD：vector 配置的記憶體已足夠對齊
        OVERLAPPED overlapped{};
        overlapped.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        HANDLE waits[] = { m_stopEvent, overlapped.hEvent };

        for (;;)
        {
            ResetEvent(overlapped.hEvent);
            if (!ReadDirectoryChangesW(directory, buffer.data(), static_cast<DWORD>(buffer.size()), TRUE, Filter, nullptr, &overlapped, nullptr))
            {
                break;   // 資料夾被刪除或無法監看
            }

            DWORD which = WaitForMultipleObjects(2, waits, FALSE, INFINITE);
            if (which != WAIT_OBJECT_0 + 1)
            {
                CancelIoEx(directory, &overlapped);
                DWORD ignored = 0;
                GetOverlappedResult(directory, &overlapped, &ignored, TRUE);
                break;
            }

            DWORD bytes = 0;
            if (!GetOverlappedResult(directory, &overlapped, &bytes, FALSE)) break;

            std::vector<std::wstring> changed;
            if (bytes > 0)
            {
                auto* p = buffer.data();
                for (;;)
                {
                    auto* info = reinterpret_cast<FILE_NOTIFY_INFORMATION*>(p);
                    changed.emplace_back(info->FileName, info->FileNameLength / sizeof(wchar_t));
                    if (info->NextEntryOffset == 0) break;
                    p += info->NextEntryOffset;
                }
            }
            // bytes == 0：緩衝區溢位，changed 為空，代表要全部重新檢查
            callback(changed);
        }

        CloseHandle(overlapped.hEvent);
        CloseHandle(directory);
    }
}
