#include "stdafx.h"
#include "PdhQuery.h"
#include <cmath>

CPdhQuery::CPdhQuery(LPCTSTR _fullCounterPath)
    : fullCounterPath(_fullCounterPath)
{
    Initialize();
}

CPdhQuery::~CPdhQuery()
{
    //关闭查询
    if (query) PdhCloseQuery(query);
}

bool CPdhQuery::Initialize()
{
    if (isInitialized)
        return true;

    PDH_STATUS status;
    //打开查询
    status = PdhOpenQuery(NULL, NULL, &query);
    if (status != ERROR_SUCCESS)
        return false;

    // All paths in this project are English. A localized add can succeed
    // with a counter which never produces data on a non-English system.
    status = PdhAddEnglishCounter(query, fullCounterPath.GetString(), NULL, &counter);
    if (status != ERROR_SUCCESS)
    {
        status = PdhAddCounter(query, fullCounterPath.GetString(), NULL, &counter);
        if (status != ERROR_SUCCESS)
        {
            PdhCloseQuery(query);
            query = nullptr;
            return false;
        }
    }

    //初始化计数器
    PdhCollectQueryData(query);
    isInitialized = true;
    return true;
}

bool CPdhQuery::Collect()
{
    if (!isInitialized || GetTickCount64() < retryAfter) return false;
    if (PdhCollectQueryData(query) == ERROR_SUCCESS)
    {
        failures = 0;
        return true;
    }
    // A disabled or unavailable provider must not be queried every 200 ms.
    if (++failures >= 3)
    {
        retryAfter = GetTickCount64() + 10000;
        failures = 0;
    }
    return false;
}

bool CPdhQuery::QueryValue(double& value)
{
    if (!Collect()) return false;
    PDH_FMT_COUNTERVALUE pdhValue{};
    DWORD dwValue;
    PDH_STATUS status = PdhGetFormattedCounterValue(counter, PDH_FMT_DOUBLE, &dwValue, &pdhValue);
    if (status != ERROR_SUCCESS)
    {
        return false;
    }
    if (pdhValue.CStatus > PDH_CSTATUS_NEW_DATA || !std::isfinite(pdhValue.doubleValue)) return false;
    value = pdhValue.doubleValue;
    return true;
}

std::span<const PDH_FMT_COUNTERVALUE_ITEM> CPdhQuery::QueryArray()
{
    if (!Collect()) return {};
    constexpr DWORD itemSize = sizeof(PDH_FMT_COUNTERVALUE_ITEM);
    for (int attempt = 0; attempt < 3; ++attempt)
    {
        DWORD bytes = static_cast<DWORD>(buffer.size() * itemSize);
        DWORD count{};
        auto status = PdhGetFormattedCounterArray(counter, PDH_FMT_DOUBLE, &bytes, &count,
            buffer.empty() ? nullptr : buffer.data());
        if (status == ERROR_SUCCESS && count <= buffer.size())
            return { buffer.data(), count };
        if (status != PDH_MORE_DATA) return {};
        // PDH does not guarantee the returned size for a nonempty undersized buffer.
        if (!buffer.empty())
        {
            bytes = 0;
            if (PdhGetFormattedCounterArray(counter, PDH_FMT_DOUBLE, &bytes, &count, nullptr) != PDH_MORE_DATA)
                return {};
        }
        if (bytes == 0 || bytes > bufferLimit - itemSize + 1) return {};
        decltype(buffer)((bytes + itemSize - 1) / itemSize).swap(buffer);
    }
    return {};
}

bool CPdhQuery::QueryValues(std::vector<CounterValueItem>& values)
{
    values.clear();
    for (const auto& item : QueryArray())
    {
        if (!item.szName) return false;
        // Preserve instance indices even during PDH warm-up.
        values.push_back({ item.szName, item.FmtValue.CStatus <= PDH_CSTATUS_NEW_DATA
            && std::isfinite(item.FmtValue.doubleValue) ? item.FmtValue.doubleValue : -1.0 });
    }
    return !values.empty();
}
