#pragma once
#include <cstdint>

// A low commit limit (e.g. a small page file) is independent of installed RAM.
class MemoryPressure
{
public:
    static constexpr uint64_t MiB = 1024 * 1024;
    bool Update(uint64_t available, uint64_t commit, uint64_t now)
    {
        if (available <= 512 * MiB || commit <= 384 * MiB)
            Pause();
        else if (paused)
        {
            if (available < 1024 * MiB || commit < 768 * MiB)
                recovering = false;
            else if (!recovering)
            {
                recovering = true;
                since = now;
            }
            else if (now - since >= 10000)
                paused = recovering = false;
        }
        return paused;
    }

    void Pause() { paused = true; recovering = false; }

private:
    bool paused{}, recovering{};
    uint64_t since{};
};
