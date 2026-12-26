using System;
using System.Collections.Generic;

internal static class GpuPlan
{
    // Only optimize profiles explicitly selecting NVIDIA. Keep the original
    // discovery order for generic monitoring, mixed profiles and the editor.
    internal static bool PreferNvidia(int mask, IEnumerable<string> identifiers)
    {
        const int cpuGpuAndCustom = 1 | 2 | 16;
        if ((mask & cpuGpuAndCustom) != cpuGpuAndCustom) return false;
        bool nvidia = false;
        foreach (string id in identifiers)
        {
            if (id.StartsWith("/gpu-nvidia/", StringComparison.Ordinal)) nvidia = true;
            else if (id.StartsWith("/gpu-", StringComparison.Ordinal)) return false;
        }
        return nvidia;
    }

    // Rank zero is the preferred vendor in Sample.Read. A missing temperature
    // or load can otherwise silently remove the built-in Intel fallback.
    internal static bool NeedsFullGroup(int failures, int temperatureRank, int loadRank)
    {
        return (failures & 2) != 0 || temperatureRank != 0 || loadRank != 0;
    }

    // One exact profile only. Additional channels need the regular Update().
    internal static bool CoreChannelsOnly(string adapter, string name, IEnumerable<string> identifiers)
    {
        // LHM 0.9.6 overrides the core temperature with a different sensor on RTX 50.
        if (!adapter.StartsWith("/gpu-nvidia/", StringComparison.Ordinal) ||
            name.StartsWith("NVIDIA GeForce RTX 50", StringComparison.OrdinalIgnoreCase)) return false;
        int channels = 0;
        foreach (string id in identifiers)
        {
            if (!id.StartsWith("/gpu-", StringComparison.Ordinal)) continue;
            if (id == adapter + "/Temperature/GPU Core") channels |= 1;
            else if (id == adapter + "/Load/GPU Core") channels |= 2;
            else if (id == adapter + "/Power/GPU Package") channels |= 4;
            else return false;
        }
        return channels == 7;
    }
}
