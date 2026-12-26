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
}
