#include "CFileAudit.h"
#include <winevt.h>
#include <filesystem>

#pragma comment(lib, "wevtapi.lib")

std::vector<FileAuditRecord> CFileAudit::ReadRecentAudits(DWORD id, std::wstring objName, SYSTEMTIME &timCreate, DWORD maxEvents) const
{
    std::vector<FileAuditRecord> records;

    wchar_t timestamp[40]{};

    swprintf_s(
        timestamp,
        L"%04u-%02u-%02uT%02u:%02u:%02u.%03uZ",
        timCreate.wYear,
        timCreate.wMonth,
        timCreate.wDay,
        timCreate.wHour,
        timCreate.wMinute,
        timCreate.wSecond,
        timCreate.wMilliseconds
    );

    std::wstring query =
        L"*[System[EventID=" +
        std::to_wstring(id) +
        L" and TimeCreated[@SystemTime >= '" +
        timestamp +
        L"']]]";

    EVT_HANDLE hQuery = EvtQuery(
        nullptr,
        L"Security",
        query.c_str(),
        EvtQueryChannelPath | EvtQueryReverseDirection
    );

    if (!hQuery) return records;

    LPCWSTR fields[] =
    {
        L"Event/EventData/Data[@Name='ObjectName']",
        L"Event/EventData/Data[@Name='SubjectDomainName']",
        L"Event/EventData/Data[@Name='SubjectUserName']",
        L"Event/EventData/Data[@Name='ProcessName']"
    };

    EVT_HANDLE context = EvtCreateRenderContext(
        4,
        fields,
        EvtRenderContextValues
    );

    if (!context)
    {
        EvtClose(hQuery);
        return records;
    }

    for (DWORD i = 0; i < maxEvents; ++i)
    {
        EVT_HANDLE event = nullptr;
        DWORD returned = 0;

        if (!EvtNext(hQuery, 1, &event, 0, 0, &returned))
            break;

        DWORD bytes = 0;
        DWORD count = 0;

        EvtRender(context, event, EvtRenderEventValues,
            0, nullptr, &bytes, &count);

        if (GetLastError() == ERROR_INSUFFICIENT_BUFFER)
        {
            // バッファをアラインメントに配慮して確保
            std::vector<EVT_VARIANT> buffer(
                (bytes + sizeof(EVT_VARIANT) - 1)
                / sizeof(EVT_VARIANT));

            if (EvtRender(
                context, event, EvtRenderEventValues,
                bytes, buffer.data(), &bytes, &count))
            {
                auto getString = [&](DWORD index) -> std::wstring
                    {
                        if (index >= count ||
                            buffer[index].Type != EvtVarTypeString ||
                            !buffer[index].StringVal)
                            return {};

                        return buffer[index].StringVal;
                    };

                FileAuditRecord record;
                record.filePath = getString(0);
                record.domain = getString(1);
                record.userName = getString(2);
                record.processName = getString(3);

                // パスを比較して、一致した場合だけ保存
                if (CompareStringOrdinal(
                    record.filePath.c_str(), -1,
                    objName.c_str(), -1,
                    TRUE) == CSTR_EQUAL)
                {
                    records.push_back(std::move(record));
                }
            }
        }

        EvtClose(event);
    }

    EvtClose(context);
    EvtClose(hQuery);

    return records;
}
