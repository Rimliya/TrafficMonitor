#include "stdafx.h"
#include "GpuUsage.h"
#include <cmath>
#include <string_view>

///////////////////////////////////////////////////////////////////////////////////////////
// CPdhGPUUsage 实现
///////////////////////////////////////////////////////////////////////////////////////////
CPdhGPUUsage::CPdhGPUUsage()
: CPdhQuery(_T("\\GPU Engine(*)\\Utilization Percentage"))
{
}

CPdhGPUUsage::~CPdhGPUUsage()
{
}

bool CPdhGPUUsage::GetGpuUsage(int& usage)
{
    // Accumulate directly from PDH. A view is valid until the next query.
    std::map<std::wstring_view, double> totals;
    double peak = -1;
    for (const auto& item : QueryArray())
    {
        const auto& value = item.FmtValue;
        if (!item.szName || value.CStatus > PDH_CSTATUS_NEW_DATA ||
            !std::isfinite(value.doubleValue) || value.doubleValue < 0) continue;
        if (peak < 0) peak = 0;
        if (value.doubleValue == 0) continue;
        std::wstring_view name(item.szName);
        auto index = name.rfind(L'_');
        if (index != std::wstring_view::npos) name.remove_prefix(index + 1);
        double& sum = totals[name];
        sum += value.doubleValue;
        peak = (std::max)(peak, sum);
    }
    if (peak < 0) return false;
    usage = static_cast<int>((std::min)(peak, 100.0) + 0.5);
    return true;
}
