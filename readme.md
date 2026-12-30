
# CFileMonitorService

A Windows service for monitoring file changes in multiple directories using C++17 and the Win32 `ReadDirectoryChangesW` API.

## Features

- Detect file creation, modification, deletion, and renaming
- Monitor multiple local directories and UNC network shares
- Asynchronous I/O using `OVERLAPPED`
- Configure monitored directories using TOML
- Log file changes to the Windows Event Log
- Automatic retry for unavailable directories
- Graceful service shutdown

## Requirements

- Windows
- Visual Studio 2022
- C++17

## Configuration

Example `config.toml`:

```toml
[[folders]]
path = 'C:\Data'

[[folders]]
path = '\\Server\Share'
```

## Notes

- Up to 63 directories can be monitored per instance.
- File change notifications are not guaranteed to be complete.
- Does not identify the user or process responsible for changes.
- Subdirectory monitoring is not recursive.
