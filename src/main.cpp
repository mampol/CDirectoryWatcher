#include "CFileMonitorService.h"

#include <Windows.h>
#include <iostream>
#include <string_view>

int wmain(int argc, wchar_t** argv)
{
    CFileMonitorService service;

    service.Setup(
        CFileMonitorService::ServiceName,
        CFileMonitorService::ServiceName,
        L"指定された複数のフォルダーを監視し、"
        L"ファイルの作成、変更、削除、名前変更を検出して、"
        L"Windowsイベントログに記録します。"
    );

    if (argc == 2)
    {
        const std::wstring_view option = argv[1];

        if (option == L"/install")
        {
            if (service.InstallService())
                return 0;
        }
        else if (option == L"/uninstall")
        {
            if (service.UninstallService())
                return 0;
        }
        else
        {
            std::wcerr << L"Unknown option\n";
            return ERROR_INVALID_PARAMETER;
        }

        const DWORD error = service.LastErrorCode();

        std::wcerr << L"Service operation failed: "
            << error << L'\n';

        return static_cast<int>(error);
    }

    return service.RunService()
        ? 0
        : static_cast<int>(service.LastErrorCode());
}