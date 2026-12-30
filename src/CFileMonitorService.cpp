#include <ShlObj.h>
#include <toml.hpp>

#include "CFileMonitorService.h"
#include "CFileAudit.h"
#include "EventLogMessage.h"

bool CFileMonitorService::PostInstallService()
{
    return CEventLog::InstallSource(ServiceName);
}

bool CFileMonitorService::PreRunService()
{
    if (!eventLog_.Open(ServiceName)) return false;

    auto fail = [this]()
        {
            eventLog_.Close();
            return false;
        };

    PWSTR pszPath = nullptr;
    HRESULT hr = SHGetKnownFolderPath(
        FOLDERID_ProgramData,
        0,
        nullptr,
        &pszPath
    );
    if (FAILED(hr))
    {
        eventLog_.Error(
            MSG_GENERIC,
            L"ProgramDataのパス取得に失敗しました。HRESULT: " +
            std::to_wstring(static_cast<unsigned long>(hr))
        );

        return fail();
    }

    std::filesystem::path configFile(pszPath);
    configFile /= L"FileMonitorService";
    configFile /= L"config.toml";

    CoTaskMemFree(pszPath);

    if (!Load(configFile))
    {
        eventLog_.Error(
            MSG_GENERIC,
            L"設定ファイルの読み込みに失敗しました: " +
            configFile.wstring()
        );

        return fail();
    }

    if (folders_.empty())
    {
        eventLog_.Error(
            MSG_GENERIC,
            L"監視対象フォルダが設定されていません"
        );

        return fail();
    }

    return true;
}

DWORD CFileMonitorService::ServiceWorker()
{
    eventLog_.Info(
        MSG_GENERIC,
        std::wstring(ServiceName) + L" サービスを開始しました"
    );

    const DWORD result = watcher_.Run(
        folders_,
        StopEventHandle(),
        [this](const CDirectoryWatcher::Notification& n)
        {
            OnFileChanged(n);
        }
    );

    eventLog_.Info(
        MSG_GENERIC,
        std::wstring(ServiceName) + L" サービスを停止します"
    );

    return result;
}

void CFileMonitorService::OnFileChanged(
    const CDirectoryWatcher::Notification& n)
{
    if (n.kind != CDirectoryWatcher::Kind::Change) return;

    std::wstring action;

    switch (n.action)
    {
    case FILE_ACTION_ADDED:
        action = L"file action added (新規作成)";
        break;

    case FILE_ACTION_MODIFIED:
        action = L"file action modified (更新)";
        break;

    case FILE_ACTION_REMOVED:
        action = L"file action removed (削除)";
        break;

    case FILE_ACTION_RENAMED_OLD_NAME:
        action = L"file action renamed old name (名前変更前)";
        break;

    case FILE_ACTION_RENAMED_NEW_NAME:
        action = L"file action renamed new name (名前変更後)";
        break;

    default:
        return;
    }

    const std::filesystem::path fullPath =
        std::filesystem::path(n.directory) / n.relativeName;

    eventLog_.Info(
        MSG_GENERIC,
        action + L"\r\n" + fullPath.wstring()
    );
}

bool CFileMonitorService::PostRunService()
{
    eventLog_.Close();
    return true;
}

bool CFileMonitorService::PostUninstallService()
{
    return CEventLog::UninstallSource(ServiceName);
}

bool CFileMonitorService::Load(
    const std::filesystem::path& file)
{
    try
    {
        if (!std::filesystem::exists(file))
        {
            return false;
        }

        std::ifstream ifs(file, std::ios::binary);
        if (!ifs) return false;

        const std::string sourcePath = file.u8string();

        toml::table config =
            toml::parse(ifs, sourcePath);

        auto* folders = config["folders"].as_array();
        if (!folders) return false;

        std::vector<CDirectoryWatcher::Folder> paths;

        for (const auto& item : *folders)
        {
            auto* table = item.as_table();
            if (!table)
                continue;

            auto path =
                (*table)["path"].value<std::string>();

            if (!path) continue;

            CDirectoryWatcher::Folder watchfoler;
            watchfoler.path = std::filesystem::u8path(*path).wstring();;

            paths.push_back(watchfoler);
        }

        folders_ = std::move(paths);
        configpath_ = file;

        return true;
    }
    catch (const toml::parse_error&)
    {
        return false;
    }
    catch (const std::exception&)
    {
        return false;
    }
}

bool CFileMonitorService::Save() const
{
    return Save(configpath_);
}

bool CFileMonitorService::Save(
    const std::filesystem::path& file) const
{
    try
    {
        toml::table config;
        toml::array folders;

        for (const auto& path : folders_)
        {
            toml::table item;

            std::filesystem::path watchfolder = path.path;
            item.insert("path", watchfolder.u8string());

            folders.push_back(std::move(item));
        }

        config.insert("folders", std::move(folders));

        const auto parent = file.parent_path();

        if (!parent.empty())
            std::filesystem::create_directories(parent);

        std::ofstream ofs(
            file,
            std::ios::binary | std::ios::trunc
        );

        if (!ofs)
            return false;

        ofs << config;

        return ofs.good();
    }
    catch (const std::exception&)
    {
        return false;
    }
}
