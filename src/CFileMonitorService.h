#pragma once

#include <filesystem>
#include <thread>
#include <deque>
#include <mutex>
#include <condition_variable>

#include "CWinServ.h"
#include "CDirectoryWatcher.h"
#include "CEventLog.h"

class CFileMonitorService final : public WinServ::CWinServ
{
public:
    static constexpr wchar_t ServiceName[] =
        L"FileMonitorService";

protected:
    bool PostInstallService() override;
    bool PreRunService() override;
    DWORD ServiceWorker() override;
    void OnFileChanged(const CDirectoryWatcher::Notification& n);
    bool PostRunService() override;
    bool PostUninstallService() override;

private:
    CEventLog eventLog_;
    CDirectoryWatcher watcher_;

private:
    std::wstring configpath_;
    std::vector<CDirectoryWatcher::Folder> folders_;

    bool Load(const std::filesystem::path& file);
    bool Save() const;
    bool Save(const std::filesystem::path& file) const;
};
