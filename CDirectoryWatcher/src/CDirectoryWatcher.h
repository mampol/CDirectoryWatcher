#pragma once

#include <Windows.h>
#include <chrono>
#include <functional>
#include <string>
#include <vector>

class CDirectoryWatcher final
{
public:
    struct Folder
    {
        std::wstring path;
        DWORD filter = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE;
    };

    enum class Kind { Change, WatchError, RescanRequired };

    struct Notification
    {
        Kind kind;
        std::wstring directory;
        std::wstring relativeName;
        DWORD action = 0;          // FILE_ACTION_* for Change.
        DWORD error = ERROR_SUCCESS;
        std::chrono::system_clock::time_point observedAt;
    };

    using Callback = std::function<void(const Notification&)>;

    // Blocks on the caller's thread. Keep the folders and the manual-reset
    // stop event alive until Run returns. Another thread may signal stopEvent.
    // The callback runs on this thread and should return promptly.
    // Callback exceptions propagate after pending I/O has been drained.
    [[nodiscard]] DWORD Run(const std::vector<Folder>& folders, HANDLE stopEvent,
                            const Callback& onNotification) const;
};
