using System;
using System.Collections.Generic;
using System.Reflection;
using LibreHardwareMonitor.Hardware;

// LHM 0.9.6 exposes only a whole-device Update(), including D3D engine
// statistics, fans, PCIe counters, clocks and voltages. Reuse its existing
// adapter and readers for the three channels in a core-only profile. This
// optional binding is specific to the pinned library. Any mismatch, missing
// value or driver error falls back to Update() in the same sampling cycle.
internal sealed class NvidiaCoreReader
{
    internal readonly IHardware Device;
    internal readonly ISensor[] Sensors;
    private readonly MethodInfo thermal, utilization, power;
    private readonly object[] status = new object[1];
    private readonly object[] powerArgs;
    private float temperature, load, watts;

    internal static NvidiaCoreReader TryCreate(IEnumerable<IHardware> devices, IEnumerable<string> identifiers)
    {
        try
        {
            IHardware gpu = null;
            foreach (IHardware device in devices)
            {
                if (device.HardwareType == HardwareType.GpuAmd || device.HardwareType == HardwareType.GpuIntel)
                    return null;
                if (device.HardwareType != HardwareType.GpuNvidia) continue;
                if (gpu != null) return null;
                gpu = device;
            }
            if (gpu == null || gpu.SubHardware.Length != 0 ||
                !GpuPlan.CoreChannelsOnly(gpu.Identifier.ToString(), gpu.Name, identifiers)) return null;

            // Preserve LHM's IDs, names, units and enumeration order. Bind only
            // after the first full sample has supplied all three readings.
            var matched = new List<ISensor>(3);
            int found = 0;
            foreach (ISensor sensor in gpu.Sensors)
            {
                if (sensor.SensorType == SensorType.Temperature && sensor.Name == "GPU Core") found |= 1;
                else if (sensor.SensorType == SensorType.Load && sensor.Name == "GPU Core") found |= 2;
                else if (sensor.SensorType == SensorType.Power && sensor.Name == "GPU Package") found |= 4;
                else continue;
                if (sensor.Index != 0 || !sensor.Value.HasValue) return null;
                matched.Add(sensor);
            }
            if (found != 7 || matched.Count != 3) return null;
            var reader = new NvidiaCoreReader(gpu, matched.ToArray());
            return reader.thermal != null && reader.utilization != null && reader.power != null &&
                reader.powerArgs[0] != null ? reader : null;
        }
        catch (Exception ex) when (!(ex.GetBaseException() is OutOfMemoryException)) { return null; }
    }

    private NvidiaCoreReader(IHardware gpu, ISensor[] sensors)
    {
        Device = gpu;
        Sensors = sensors;
        const BindingFlags instance = BindingFlags.Instance | BindingFlags.NonPublic;
        Type type = gpu.GetType();
        thermal = type.GetMethod("GetThermalSettings", instance);
        utilization = type.GetMethod("GetDynamicPstatesInfoEx", instance);
        power = type.Assembly.GetType("LibreHardwareMonitor.Interop.NvidiaML")?
            .GetMethod("NvmlDeviceGetPowerUsage", BindingFlags.Public | BindingFlags.Static);
        powerArgs = new[] { type.GetField("_nvmlDevice", instance)?.GetValue(gpu) };
    }

    private static object Field(object value, string name) => value.GetType().GetField(name).GetValue(value);

    internal bool TryRead()
    {
        try
        {
            object settings = thermal.Invoke(Device, status);
            if (Convert.ToInt32(status[0]) != 0 || (uint)Field(settings, "Count") == 0) return false;
            object core = ((Array)Field(settings, "Sensor")).GetValue(0);
            if (Convert.ToInt32(Field(core, "Target")) != 1) return false; // NvThermalTarget.Gpu
            uint degrees = (uint)Field(core, "CurrentTemp");
            object states = utilization.Invoke(Device, status);
            if (Convert.ToInt32(status[0]) != 0) return false;
            object engine = ((Array)Field(states, "Utilizations")).GetValue(0); // NvUtilizationDomain.Gpu
            if (!(bool)Field(engine, "IsPresent")) return false;
            int percent = (int)Field(engine, "Percentage");
            if (degrees > 300 || percent < 0 || percent > 100 ||
                !(power.Invoke(null, powerArgs) is int milliwatts) || milliwatts < 0) return false;

            temperature = degrees;
            load = percent;
            watts = milliwatts / 1000f;
            return true;
        }
        catch (Exception ex) when (!(ex.GetBaseException() is OutOfMemoryException)) { return false; }
    }

    internal float Value(ISensor sensor) => sensor.SensorType == SensorType.Temperature
        ? temperature : sensor.SensorType == SensorType.Load ? load : watts;
}
