#pragma once
#ifndef WITHOUT_TEMPERATURE

#include <cstdint>
#include <string>
#include <string_view>

// ABI shared with OpenHardwareMonitorApi/supervisor.rs. No managed objects or heap
// pointers cross the boundary. The application owns one snapshot, guarded by a lock.
struct SensorEntry
{
    uint32_t kind;
    float temperature, load;
    wchar_t name[128];
};

struct SensorSnapshot
{
    uint32_t failed{};
    float frequency{ -1 }, gpuTemp{ -1 }, gpuLoad{ -1 }, boardTemp{ -1 };
    uint32_t count{};
    SensorEntry entries[256]{};

    void Clear()
    {
        failed = count = 0;
        frequency = gpuTemp = gpuLoad = boardTemp = -1;
    }

    float CpuTemperature(std::wstring_view selected, bool average) const
    {
        float sum = 0, first = -1;
        unsigned int n = 0;
        for (uint32_t i = 0; i < count; ++i)
        {
            const auto& item = entries[i];
            if (item.kind != 1 || item.temperature < 0) continue;
            if (!average && selected == item.name) return item.temperature;
            if (n == 0) first = item.temperature;
            sum += item.temperature;
            ++n;
        }
        return average && n ? sum / n : first;
    }

    const SensorEntry* Disk(std::wstring_view selected) const
    {
        const SensorEntry* first = nullptr;
        for (uint32_t i = 0; i < count; ++i)
        {
            const auto& item = entries[i];
            if (item.kind != 4) continue;
            if (selected == item.name) return &item;
            if (!first) first = &item;
        }
        return first;
    }
};
static_assert(sizeof(SensorEntry) == 268 && sizeof(SensorSnapshot) == 68632);

class SensorMonitor
{
public:
    SensorSnapshot data;

    DWORD Edit(bool info, const std::wstring& directory, const std::wstring& config,
               const std::wstring& profile)
    {
        if (editing) return ERROR_SUCCESS;
        if (auto error = Load(directory)) return error;
        const auto error = edit(info, config.data(), config.size(), profile.data(), profile.size());
        editing = error == ERROR_SUCCESS;
        return error;
    }

    // Access only under m_monitor_lock. Codes 2/3 notify the UI after the
    // temporary settings host has saved/closed, respectively.
    bool settingsChanged{};

    int Poll(unsigned int mask, const std::wstring& directory, std::wstring_view profile = L"")
    {
        if (!mask && !active && !editing) return 0;
        if (mask != active)
        {
            data.Clear();
            active = mask;
        }
        if (!poll)
        {
            if (GetTickCount64() < retry || !mask) return 0;
            retry = GetTickCount64() + 60000;
            if (Load(directory)) return -1;
        }
        int status = poll(mask, &data, profile.data(), profile.size());
        if (status == 2 || status == 3)
        {
            editing = false;
            if (status == 2) settingsChanged = true;
            // Keep the final visible sample through the hand-off.
        }
        if (!mask) data.Clear();
        if (status < 0 || data.count > 256)
        {
            data.Clear();
            return status < 0 ? status : -3;
        }
        return status;
    }

private:
    using PollFn = int (__cdecl *)(uint32_t, SensorSnapshot*, const wchar_t*, size_t);
    using EditFn = DWORD (__cdecl *)(uint32_t, const wchar_t*, size_t, const wchar_t*, size_t);
    DWORD Load(const std::wstring& directory)
    {
        if (poll) return ERROR_SUCCESS;
        auto dll = LoadLibraryExW((directory + L"tm_sensors.dll").c_str(), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!dll) return GetLastError();
        auto pollProc = reinterpret_cast<PollFn>(GetProcAddress(dll, "tm_poll"));
        auto editProc = reinterpret_cast<EditFn>(GetProcAddress(dll, "tm_edit"));
        if (!pollProc || !editProc)
        {
            FreeLibrary(dll);
            return ERROR_PROC_NOT_FOUND;
        }
        // The supervisor owns a process-wide job. Keep the module loaded until exit.
        poll = pollProc;
        edit = editProc;
        return ERROR_SUCCESS;
    }

    PollFn poll{};
    EditFn edit{};
    bool editing{};
    unsigned int active{};
    ULONGLONG retry{};
};
#endif
