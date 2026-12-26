#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdint>

// Fault fixture only. Never ship it with the application.
int wmain(int argc, wchar_t** argv)
{
    auto input = GetStdHandle(STD_INPUT_HANDLE);
    auto output = GetStdHandle(STD_OUTPUT_HANDLE);
    BYTE mask;
    DWORD n{};
    const bool editor = argc > 1;
    if (editor && (argc != 3 || !ReadFile(input, &mask, 1, &n, nullptr) || n != 1 || mask != 0))
        return 19;
    bool published = false;
    while (ReadFile(input, &mask, 1, &n, nullptr) && n == 1)
    {
        if (editor && published) return wcscmp(argv[1], L"settings") == 0 ? 10 : 0;
        if (mask == 2) return 12;
        if (mask == 5)
        {
            // Check the actual inner job limit before testing a rejected allocation.
            JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits{};
            if (!QueryInformationJobObject(nullptr, JobObjectExtendedLimitInformation, &limits, sizeof(limits), nullptr)
                || !(limits.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_PROCESS_MEMORY)
                || !(limits.BasicLimitInformation.LimitFlags & JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE)
                || limits.ProcessMemoryLimit != 256 * 1024 * 1024)
                return 16;
            if (VirtualAlloc(nullptr, limits.ProcessMemoryLimit + 4096, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE))
                return 17;
        }
        if (mask == 7)
        {
            DWORD frame = 100;
            WriteFile(output, &frame, 4, &n, nullptr);
            return 18;
        }
        if (mask == 4) { Sleep(30000); return 13; }
        if (mask == 8)
        {
            DWORD invalid = 65537;
            WriteFile(output, &invalid, 4, &n, nullptr);
            continue;
        }
        BOOL inside = FALSE;
        if (!IsProcessInJob(GetCurrentProcess(), nullptr, &inside) || !inside) return 14;
        std::vector<BYTE> message;
        auto put = [&](auto value) {
            const auto p = reinterpret_cast<const BYTE*>(&value);
            message.insert(message.end(), p, p + sizeof(value));
        };
        put(0u); put(0x31534D54u); put(0u);
        put(4.5f); put(58.f); put(67.f); put(-1.f);
        int entries = mask == 3 ? 200 : 1;
        for (int i = 0; i < entries; i++)
        {
            put(BYTE(1)); put(BYTE(80)); put(42.f); put(-1.f);
            for (int j = 0; j < 80; ++j) put(wchar_t(L'A' + i % 26));
        }
        if (mask == 19)
        {
            float readings[] = {55.f, 23.f, 58.f, 67.f, 75.f};
            for (int i = 0; i < 5; ++i)
            {
                put(BYTE(16)); put(BYTE(3)); put(readings[i]); put(float(i));
                put(wchar_t(i < 2 ? L'C' : L'G')); put(L'P'); put(L'U');
            }
        }
        DWORD size = static_cast<DWORD>(message.size());
        memcpy(message.data(), &size, sizeof(size));
        if (mask == 6) message[4] = 0;
        published = true;
        if (!WriteFile(output, message.data(), size, &n, nullptr) || n != size) return 15;
    }
}
