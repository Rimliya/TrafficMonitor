#pragma once
#include <span>
#include <Pdh.h>
#include <PdhMsg.h>

class CPdhQuery
{
public:
    CPdhQuery(LPCTSTR _fullCounterPath);
    virtual ~CPdhQuery();
    void SetLowMemory(bool low)
    {
        bufferLimit = low ? 512 * 1024 : 8 * 1024 * 1024;
        if (buffer.capacity() * sizeof(PDH_FMT_COUNTERVALUE_ITEM) > bufferLimit)
            decltype(buffer){}.swap(buffer);
    }

protected:
    bool Initialize();
    bool Collect();
    bool QueryValue(double& value);
    struct CounterValueItem
    {
        std::wstring name;
        double value{};
    };
    // Borrowed until the next QueryArray/SetLowMemory on this query.
    std::span<const PDH_FMT_COUNTERVALUE_ITEM> QueryArray();
    DWORD bufferLimit{ 8 * 1024 * 1024 };
    std::vector<PDH_FMT_COUNTERVALUE_ITEM> buffer;
    bool QueryValues(std::vector<CounterValueItem>& values);

protected:
    unsigned failures{};
    ULONGLONG retryAfter{};
    HQUERY query = nullptr;
    HCOUNTER counter = nullptr;
    bool isInitialized = false;
    CString fullCounterPath;
};
