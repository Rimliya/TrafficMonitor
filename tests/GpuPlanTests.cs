using System;

internal static class GpuPlanTests
{
    private static void Check(bool condition)
    {
        if (!condition) throw new InvalidOperationException("Incorrect GPU discovery plan");
    }

    private static void Main()
    {
        const string cpu = "/intelcpu/0/Temperature/Core Average";
        const string nv = "/gpu-nvidia/0/Temperature/GPU Core";
        const string intel = "/gpu-intel/0/Temperature/GPU Core";
        const string integrated = "/gpu-intel-integrated/0/Load/GPU Core";
        const string amd = "/gpu-amd/0/Load/GPU Core";
        for (int mask = 0; mask <= 31; mask++)
        {
            Check(!GpuPlan.PreferNvidia(mask, new string[0]));
            Check(!GpuPlan.PreferNvidia(mask, new[] { cpu }));
            Check(!GpuPlan.PreferNvidia(mask, new[] { cpu, intel }));
            Check(!GpuPlan.PreferNvidia(mask, new[] { nv, integrated }));
            Check(!GpuPlan.PreferNvidia(mask, new[] { intel, nv }));
            Check(!GpuPlan.PreferNvidia(mask, new[] { nv, amd }));
            Check(!GpuPlan.PreferNvidia(mask, new[] { "/gpu-nvidia-other/0/Load/GPU Core" }));
            Check(GpuPlan.PreferNvidia(mask, new[] { cpu, nv, "/gpu-nvidia/0/Power/GPU Package" })
                  == (mask == 19 || mask == 23 || mask == 27 || mask == 31));
        }
        Check(!GpuPlan.NeedsFullGroup(0, 0, 0));
        Check(!GpuPlan.NeedsFullGroup(1 | 4 | 8 | 16, 0, 0));
        Check(GpuPlan.NeedsFullGroup(2, 0, 0));
        Check(GpuPlan.NeedsFullGroup(0, 3, 0));
        Check(GpuPlan.NeedsFullGroup(0, 0, 3));
        Check(GpuPlan.NeedsFullGroup(0, 1, 1));
        Console.WriteLine("PASS GPU selection and fallback for all 32 hardware masks");
    }
}
