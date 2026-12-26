#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstring>
#include <cassert>
#include <filesystem>
#include "SensorMonitor.h"

int main(int argc, char** argv)
{
    const std::wstring dir = std::filesystem::current_path().wstring() + L"\\";
    SensorMonitor monitor;
    auto wait = [&](unsigned mask, int timeout, const wchar_t* profile = L"") {
        const auto start = GetTickCount64();
        do {
            int status = monitor.Poll(mask, dir, profile);
            if (status != 0) return status;
            Sleep(20);
        } while (GetTickCount64() - start < timeout);
        return -100;
    };
    if (argc == 2 && std::strcmp(argv[1], "--feed") == 0)
    {
        assert(monitor.Edit(false, dir, dir, L"0") == ERROR_SUCCESS);
        for (int i=0; i<32; ++i)
        {
            assert(wait(16,5000) == 1);
            assert(monitor.data.count == 0 && monitor.data.gpuLoad == -1);
        }
        int result = wait(16,5000);
        if (result == 1) result = wait(16,5000);
        assert(result == 2 && monitor.settingsChanged);
        assert(monitor.Poll(0,dir) == 0);
        puts("PASS settings feed with the real .NET serializer and async pipe");
        return 0;
    }
    if (argc > 1)
    {
        const auto profile = L"0\n/intelcpu/0/Temperature/Core Average\n/intelcpu/0/Power/CPU Package\n/gpu-nvidia/0/Temperature/GPU Core\n/gpu-nvidia/0/Load/GPU Core\n/gpu-nvidia/0/Power/GPU Package";
        for (int i = 0; i < atoi(argv[1]); ++i)
        {
            assert(wait(19, 18000, profile) == 1);
            const auto& data = monitor.data;
            printf("frame %d gpu=%.1f load=%.1f channels:", i, data.gpuTemp, data.gpuLoad);
            for (unsigned j=0; j<data.count; ++j)
                if (data.entries[j].kind == 16) printf(" %.0f=%.2f", data.entries[j].load, data.entries[j].temperature);
            puts("");
            fflush(stdout);
            Sleep(980);
        }
        monitor.Poll(0,dir);
        return 0;
    }
    assert(monitor.Poll(0,dir) == 0 && !GetModuleHandleW(L"tm_sensors.dll"));
    assert(wait(1,5000) == 1 && monitor.data.count == 1);
    assert(wait(3,5000) == 1 && monitor.data.count == 200);
    assert(wait(5,5000) == 1);
    assert(monitor.Edit(false, dir, dir, L"0") == ERROR_SUCCESS);
    assert(wait(1,5000) == 1);
    assert(wait(1,5000) == 2 && monitor.settingsChanged);
    monitor.settingsChanged = false;
    assert(wait(1,5000) == 1);
    assert(monitor.Edit(true, dir, dir, L"0") == ERROR_SUCCESS);
    assert(wait(1,5000) == 1);
    assert(wait(1,5000) == 3 && !monitor.settingsChanged);
    assert(wait(6,5000) == -3 && monitor.data.count == 0);
    monitor.Poll(0,dir);
    assert(wait(7,5000) == -2 && monitor.data.count == 0);
    monitor.Poll(0,dir);
    assert(wait(2,5000) == -2 && monitor.data.count == 0);
    for (int i=0;i<500;++i) assert(monitor.Poll(2,dir) == 0);
    monitor.Poll(0,dir);
    assert(wait(8,5000) == -3 && monitor.data.count == 0);
    monitor.Poll(0,dir);
    assert(wait(4,18000) == -4);
    monitor.Poll(0,dir);
    assert(wait(1,5000) == 1);
    assert(monitor.Poll(0,dir) == 0 && monitor.data.count == 0);
    puts("PASS framing, job cap, editor handoff, crash, backoff, oversize, timeout, restart, stop");
}
