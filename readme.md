
# CDirectoryWatcher

A lightweight asynchronous directory watcher for Windows, written in C++17 using the Win32 API.

`ReadDirectoryChangesW` and `OVERLAPPED` I/O allow multiple directories to be monitored on a single thread.

## Features

- Detect file creation, modification, deletion, and renaming
- Monitor multiple directories asynchronously
- Support local directories and UNC network shares
- Automatically retry failed directory connections
- Support graceful shutdown via a Windows event handle
- No external dependencies (Win32 API / C++17)

## Usage

```cpp
CDirectoryWatcher watcher;

std::vector<CDirectoryWatcher::Folder> folders = {
    { L"C:\\Data" },
    { L"D:\\Import" }
};

watcher.Run(folders, stopEvent,
    [](const CDirectoryWatcher::Notification& n) {
        if (n.kind == CDirectoryWatcher::Kind::Change) {
            // Handle file change notification
        }
    });
```

`Run()` blocks until the stop event is signaled or a fatal error occurs.

## Notes

- Supports up to 63 directories per `Run()` instance.
- File notifications may be duplicated or lost under heavy activity.
- `RescanRequired` indicates that a directory rescan may be necessary.
- Does not identify the user or process responsible for a change.
- Subdirectories are not monitored recursively.

## Requirements

- Windows
- C++17 or later

## License

MIT License
