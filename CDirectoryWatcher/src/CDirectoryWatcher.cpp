#include "CDirectoryWatcher.h"

#include <array>
#include <cstddef>
#include <cstring>
#include <memory>
#include <utility>

namespace {

using Watcher = CDirectoryWatcher;
constexpr DWORD retryDelayMs = 5000;
constexpr std::size_t bufferSize = 64 * 1024;

struct DirectoryRead
{
    HANDLE directory = INVALID_HANDLE_VALUE;
    HANDLE completed = nullptr;
    OVERLAPPED operation{};
    alignas(DWORD) std::array<std::byte, bufferSize> buffer{};
    ULONGLONG retryAt = 0;
    bool pending = false;
    bool needsRescan = false;

    DirectoryRead() = default;
    DirectoryRead(const DirectoryRead&) = delete;
    DirectoryRead& operator=(const DirectoryRead&) = delete;

    ~DirectoryRead()
    {
        if (pending) {
            CancelIoEx(directory, &operation);
            // Cancellation can race with a successful completion.
            // Keep the buffer and OVERLAPPED alive until either outcome.
            DWORD ignored = 0;
            GetOverlappedResult(directory, &operation, &ignored, TRUE);
        }
        if (directory != INVALID_HANDLE_VALUE)
            CloseHandle(directory);
        if (completed)
            CloseHandle(completed);
    }

    DWORD Arm(DWORD filter)
    {
        if (!ResetEvent(completed))
            return GetLastError();

        operation = {};
        operation.hEvent = completed;
        if (!ReadDirectoryChangesW(directory, buffer.data(),
                                   static_cast<DWORD>(buffer.size()), FALSE,
                                   filter, nullptr, &operation, nullptr))
            return GetLastError();

        pending = true;
        return ERROR_SUCCESS;
    }

    void ScheduleRetry()
    {
        // Called after the request has completed or after submission failed.
        if (directory != INVALID_HANDLE_VALUE) {
            CloseHandle(directory);
            directory = INVALID_HANDLE_VALUE;
        }
        retryAt = GetTickCount64() + retryDelayMs;
        needsRescan = true;
    }
};

bool ReadNotifications(const DirectoryRead& read, DWORD bytes, const std::wstring& path,
                       std::vector<Watcher::Notification>& notifications)
{
    constexpr auto headerSize = offsetof(FILE_NOTIFY_INFORMATION, FileName);
    static_assert(headerSize == 3 * sizeof(DWORD));
    const auto observedAt = std::chrono::system_clock::now();

    if (bytes == 0 || bytes > read.buffer.size())
        return false;

    std::size_t offset = 0;
    while (bytes - offset >= headerSize) {
        DWORD header[3];
        std::memcpy(header, read.buffer.data() + offset, headerSize);
        const auto next = header[0];
        const auto action = header[1];
        const auto nameBytes = header[2];
        const auto available = bytes - offset;
        if (nameBytes == 0 || nameBytes % sizeof(wchar_t) != 0 ||
            nameBytes > available - headerSize)
            return false;
        if (next != 0 && (next < headerSize + nameBytes ||
                          next % alignof(DWORD) != 0 || next > available - headerSize))
            return false;

        std::wstring name(nameBytes / sizeof(wchar_t), L'\0');
        std::memcpy(name.data(), read.buffer.data() + offset + headerSize, nameBytes);
        notifications.push_back({Watcher::Kind::Change, path, std::move(name),
                                 action, ERROR_SUCCESS, observedAt});
        if (next == 0)
            return true;
        offset += next;
    }
    return false;
}

void Notify(const Watcher::Callback& callback, Watcher::Kind kind,
            const std::wstring& path, DWORD error)
{
    callback({kind, path, {}, 0, error, std::chrono::system_clock::now()});
}

} // namespace

DWORD CDirectoryWatcher::Run(const std::vector<Folder>& folders, HANDLE stopEvent,
                             const Callback& onNotification) const
{
    if (!stopEvent || stopEvent == INVALID_HANDLE_VALUE || !onNotification ||
        folders.empty() || folders.size() >= MAXIMUM_WAIT_OBJECTS)
        return ERROR_INVALID_PARAMETER;

    for (const auto& folder : folders) {
        if (folder.path.empty() || folder.path.find(L'\0') != std::wstring::npos ||
            folder.filter == 0)
            return ERROR_INVALID_PARAMETER;
    }

    auto reads = std::make_unique<DirectoryRead[]>(folders.size());
    for (std::size_t i = 0; i < folders.size(); ++i) {
        reads[i].completed = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!reads[i].completed)
            return GetLastError();
    }

    std::size_t first = 0;
    for (;;) {
        std::array<HANDLE, MAXIMUM_WAIT_OBJECTS> handles{};
        std::array<std::size_t, MAXIMUM_WAIT_OBJECTS> indices{};
        handles[0] = stopEvent;
        DWORD count = 1;
        DWORD timeout = INFINITE;

        for (std::size_t n = 0; n < folders.size(); ++n) {
            const DWORD stop = WaitForSingleObject(stopEvent, 0);
            if (stop == WAIT_OBJECT_0)
                return ERROR_SUCCESS;
            if (stop == WAIT_FAILED)
                return GetLastError();

            const auto i = (first + n) % folders.size();
            const auto& folder = folders[i];
            auto& read = reads[i];

            if (read.directory == INVALID_HANDLE_VALUE && read.retryAt <= GetTickCount64()) {
                read.directory = CreateFileW(
                    folder.path.c_str(), FILE_LIST_DIRECTORY,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);

                const DWORD error = read.directory == INVALID_HANDLE_VALUE
                    ? GetLastError() : read.Arm(folder.filter);
                if (error != ERROR_SUCCESS) {
                    read.ScheduleRetry();
                    Notify(onNotification, Kind::WatchError, folder.path, error);
                } else if (read.needsRescan) {
                    read.needsRescan = false;
                    Notify(onNotification, Kind::RescanRequired, folder.path, ERROR_SUCCESS);
                }
            }

            if (read.pending) {
                indices[count] = i;
                handles[count++] = read.completed;
            }
        }

        // Recompute deadlines after opens, which can take time on UNC paths.
        const auto now = GetTickCount64();
        for (std::size_t i = 0; i < folders.size(); ++i) {
            if (!reads[i].pending) {
                const auto retryAt = reads[i].retryAt;
                const auto remaining = retryAt > now ? static_cast<DWORD>(retryAt - now) : 0;
                if (remaining < timeout)
                    timeout = remaining;
            }
        }

        const DWORD wait = WaitForMultipleObjects(count, handles.data(), FALSE, timeout);
        if (wait == WAIT_OBJECT_0)
            return ERROR_SUCCESS;
        if (wait == WAIT_TIMEOUT)
            continue;
        if (wait == WAIT_FAILED)
            return GetLastError();
        if (wait >= WAIT_OBJECT_0 + count)
            return ERROR_GEN_FAILURE;

        const auto i = indices[wait - WAIT_OBJECT_0];
        first = (i + 1) % folders.size();
        const auto& folder = folders[i];
        auto& read = reads[i];

        DWORD bytes = 0;
        const BOOL completed = GetOverlappedResult(read.directory, &read.operation, &bytes, FALSE);
        const DWORD error = completed ? ERROR_SUCCESS : GetLastError();
        if (error == ERROR_IO_INCOMPLETE)
            return error; // Leave pending set so the destructor drains the request.
        read.pending = false;

        if (error != ERROR_SUCCESS && error != ERROR_NOTIFY_ENUM_DIR) {
            read.ScheduleRetry();
            Notify(onNotification, Kind::WatchError, folder.path, error);
            continue;
        }

        std::vector<Notification> notifications;
        const bool needsRescan = error == ERROR_NOTIFY_ENUM_DIR ||
            !ReadNotifications(read, bytes, folder.path, notifications);

        // Reuse the input buffer only after copying out its records.
        const DWORD armError = read.Arm(folder.filter);
        if (armError != ERROR_SUCCESS)
            read.ScheduleRetry();

        if (needsRescan) {
            Notify(onNotification, Kind::RescanRequired, folder.path, ERROR_NOTIFY_ENUM_DIR);
        } else {
            for (const auto& notice : notifications)
                onNotification(notice);
        }
        if (armError != ERROR_SUCCESS)
            Notify(onNotification, Kind::WatchError, folder.path, armError);
    }
}
