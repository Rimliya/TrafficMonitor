#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <windows.h>
#include <iphlpapi.h>
#include <cassert>
#include <cstdio>
#include "InterfaceTable.h"
#include "MemoryPressure.h"
#include "SensorMonitor.h"
#include "TaskbarPlacement.h"

static void testTaskbarPlacement()
{
    // A right-docked classic taskbar at 175% scaling. Its task switcher starts
    // two pixels inside the rebar. The notification area begins at y=989.
    const RECT area{ 0, 2, 120, 989 };
    const auto right = TaskbarPlacement::Reserve(area, false, false, 121, 378);
    assert(right.monitor.left == 0 && right.monitor.right == 120);
    assert(right.monitor.top == 611 && right.monitor.bottom == 989);
    assert(right.tasks.top == 2 && right.tasks.bottom == right.monitor.top);
    for (bool horizontal : { false, true })
        for (bool leading : { false, true })
            for (int width : { 1, 40, 69, 118, 120, 121, 2000 })
                for (int height : { 1, 48, 216, 378, 987, 1200 })
                {
                    RECT bounds = horizontal ? RECT{ 5, 2, 1350, 55 } : area;
                    auto placement = TaskbarPlacement::Reserve(bounds, horizontal, leading, width, height, 2);
                    auto tasks = placement.tasks, view = placement.monitor;
                    for (auto rect : { tasks, view })
                    {
                        assert(rect.left >= bounds.left && rect.right <= bounds.right);
                        assert(rect.top >= bounds.top && rect.bottom <= bounds.bottom);
                        assert(rect.left < rect.right && rect.top < rect.bottom);
                    }
                    if (horizontal)
                    {
                        assert(leading ? view.left == bounds.left : view.right == bounds.right);
                        assert(leading ? view.right == tasks.left : view.left == tasks.right);
                    }
                    else
                    {
                        assert(leading ? view.top == bounds.top : view.bottom == bounds.bottom);
                        assert(leading ? view.bottom == tasks.top : view.top == tasks.bottom);
                    }
                }
    const auto empty = TaskbarPlacement::Reserve({ 0, 0, 0, 0 }, false, false, 40, 60);
    assert(empty.monitor.right == 0 && empty.monitor.bottom == 0);
}

static void testPressure()
{
    MemoryPressure pressure;
    constexpr auto M = MemoryPressure::MiB;
    // 16 GiB with adequate headroom, then physical pressure and a brief rebound.
    assert(!pressure.Update(16 * 1024 * M, 2048 * M, 0));
    assert(pressure.Update(512 * M, 4096 * M, 100));
    assert(pressure.Update(1024 * M, 768 * M, 200));
    assert(pressure.Update(1024 * M, 768 * M, 10199));
    assert(pressure.Update(990 * M, 768 * M, 10200));
    assert(pressure.Update(1024 * M, 768 * M, 11000));
    assert(!pressure.Update(1024 * M, 768 * M, 21000));
    assert(pressure.Update(4 * 1024 * M, 384 * M, 21500));
    assert(pressure.Update(0, 0, 22000));
    assert(pressure.Update(4 * 1024 * M, 4096 * M, 23000));
    assert(!pressure.Update(4 * 1024 * M, 4096 * M, 33000));
    pressure.Pause();
    assert(pressure.Update(4096 * M, 4096 * M, 35000));
}

static void testInterfaces()
{
    InterfaceTable table;
    int calls = 0;
    auto grow = [&](MIB_IFTABLE* t, DWORD* bytes, BOOL) -> DWORD {
        if (++calls < 4) { *bytes += sizeof(MIB_IFROW); return ERROR_INSUFFICIENT_BUFFER; }
        ZeroMemory(t, *bytes);
        t->dwNumEntries = 4;
        t->table[3].dwIndex = 42;
        return NO_ERROR;
    };
    assert(table.Refresh(grow) && calls == 4);
    auto old = table.Get();
    assert(!table.Refresh(grow, [](size_t) -> void* { return nullptr; }));
    assert(!table.Refresh([](MIB_IFTABLE*, DWORD* bytes, BOOL) {
        *bytes = MAXDWORD;
        return ERROR_INSUFFICIENT_BUFFER;
    }));
    assert(!table.Refresh([](MIB_IFTABLE* t, DWORD*, BOOL) {
        t->dwNumEntries = MAXDWORD;
        return NO_ERROR;
    }));
    assert(!table.Refresh([](MIB_IFTABLE*, DWORD*, BOOL) { return ERROR_NO_DATA; }));
    assert(old == table.Get() && old->table[3].dwIndex == 42);
    assert(table.Refresh([](MIB_IFTABLE* t, DWORD*, BOOL) {
        t->dwNumEntries = 0;
        return NO_ERROR;
    }));
    assert(table.Get()->dwNumEntries == 0);
    assert(table.Refresh(GetIfTable));
    assert(table.Refresh(GetIfTable));
    for (int i=0; i<100; ++i)
        assert(table.Refresh(GetIfTable, [](size_t) -> void* { return nullptr; }));
}

static void testSelection()
{
    SensorSnapshot s{};
    assert(s.CpuTemperature(L"",true) == -1 && !s.Disk(L""));
    s.count = 4;
    s.entries[0] = {1, 42, -1, L"Core #1"};
    s.entries[1] = {1, 54, -1, L"Core #2"};
    s.entries[2] = {4, 36, 10, L"SSD"};
    s.entries[3] = {4, 37, 20, L"SSD #1"};
    assert(s.CpuTemperature(L"",true) == 48);
    assert(s.CpuTemperature(L"Core #2",false) == 54);
    assert(s.CpuTemperature(L"missing",false) == 42);
    assert(s.Disk(L"SSD #1")->load == 20);
    assert(s.Disk(L"missing")->temperature == 36);
    s.Clear();
    assert(!s.Disk(L"SSD") && s.CpuTemperature(L"",false) == -1);
}

int main()
{
    testTaskbarPlacement();
    puts("PASS taskbar bounds, offsets, both dock directions and reserved space");
    testPressure();
    testInterfaces();
    testSelection();
    puts("PASS memory pressure, allocation failure, interface churn and sensor selection");
}
