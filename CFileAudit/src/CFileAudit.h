#pragma once
#include <Windows.h>
#include <string>
#include <vector>
#include <chrono>
#include <ctime>

static SYSTEMTIME ToUtcSystemTime(
    std::chrono::system_clock::time_point tp)
{
    const std::time_t t =
        std::chrono::system_clock::to_time_t(tp);

    std::tm utc{};
    gmtime_s(&utc, &t);

    SYSTEMTIME st{};
    st.wYear = static_cast<WORD>(utc.tm_year + 1900);
    st.wMonth = static_cast<WORD>(utc.tm_mon + 1);
    st.wDay = static_cast<WORD>(utc.tm_mday);
    st.wHour = static_cast<WORD>(utc.tm_hour);
    st.wMinute = static_cast<WORD>(utc.tm_min);
    st.wSecond = static_cast<WORD>(utc.tm_sec);

    st.wMilliseconds = static_cast<WORD>(
        std::chrono::duration_cast<std::chrono::milliseconds>(
            tp.time_since_epoch()).count() % 1000
        );

    return st;
}

struct FileAuditRecord
{
    std::wstring filePath;
    std::wstring domain;
    std::wstring userName;
    std::wstring processName;
};

class CFileAudit
{
public:
    std::vector<FileAuditRecord> ReadRecentAudits(
        DWORD id,
        std::wstring objName,
        SYSTEMTIME& timCreate,
        DWORD maxEvents = 100) const;
};
