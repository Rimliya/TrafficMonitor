using System;
using System.IO;
using System.Collections.Generic;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using LibreHardwareMonitor.Hardware;

// No UI, no driver installation, no external listener. Only the parent owns the pipes.
internal static class Program
{
    [DllImport("kernel32.dll")]
    private static extern uint SetErrorMode(uint mode);

    private static int Main()
    {
        SetErrorMode(0x8003); // suppress OS crash and missing-file dialogs
        try
        {
            using (Stream input = Console.OpenStandardInput())
            using (Stream output = Console.OpenStandardOutput())
            {
                int mask = input.ReadByte();
                if (mask < 1 || mask > 31) return 1;
                return Run(input, output, mask);
            }
        }
        catch (Exception) { return 3; } // Rust reports exit and backs off
    }

    [MethodImpl(MethodImplOptions.NoInlining)]
    private static int Run(Stream input, Stream output, int mask)
    {
        if (typeof(Computer).Assembly.GetName().Version != new Version(0, 9, 6, 0)) return 2;
        var computer = new Computer();
        try
        {
            computer.Open();
            int failed = 0;
            var sample = new Sample();
            bool discreteFirst = GpuPlan.PreferNvidia(mask, sample.Requested);
            // Initialize groups independently so a missing driver does not suppress GPU/disk data.
            // LHM 0.9.6 enumerates Intel GPUs (and initializes IGCL) only if
            // CPU monitoring is already active when the GPU group is opened.
            if (discreteFirst)
            {
                try { computer.IsGpuEnabled = true; }
                catch (Exception ex) when (!(ex is OutOfMemoryException))
                {
                    // A failed setter can leave partial groups before it sets
                    // IsGpuEnabled. No other groups have been opened yet.
                    computer.Reset();
                    discreteFirst = false;
                }
            }
            try { computer.IsCpuEnabled = (mask & 1) != 0; } catch (Exception) { failed |= 1; }
            if (!discreteFirst)
            {
                try { computer.IsGpuEnabled = (mask & 2) != 0; } catch (Exception) { failed |= 2; }
            }
            try { computer.IsStorageEnabled = (mask & 4) != 0; } catch (Exception) { failed |= 4; }
            try { computer.IsMotherboardEnabled = (mask & 8) != 0; } catch (Exception) { failed |= 8; }
            try { computer.IsBatteryEnabled = sample.Extra(1); } catch (Exception) { failed |= 16; }
            try { computer.IsNetworkEnabled = sample.Extra(2); } catch (Exception) { failed |= 16; }
            try { computer.IsMemoryEnabled = sample.Extra(4); } catch (Exception) { failed |= 16; }
            try { computer.IsControllerEnabled = sample.Extra(8); } catch (Exception) { failed |= 16; }
            try { computer.IsPsuEnabled = sample.Extra(16); } catch (Exception) { failed |= 16; }
            do
            {
                if (!sample.Send(computer, failed, output, discreteFirst))
                {
                    // The preferred device is missing or lost a reading. Reopen
                    // once in the original order to preserve Intel fallback.
                    discreteFirst = false;
                    try
                    {
                        computer.IsGpuEnabled = false;
                        computer.IsGpuEnabled = true;
                    }
                    catch (Exception ex) when (!(ex is OutOfMemoryException)) { failed |= 2; }
                    sample.Send(computer, failed, output);
                }
            } while (input.ReadByte() == mask);
            return 0;
        }
        finally { computer.Close(); }
    }
}

internal sealed class Sample
{
    // Little-endian frame. See supervisor.rs for bounds and field order.
    private readonly byte[] buffer = new byte[65536];
    private readonly BinaryWriter writer;
    private readonly HashSet<string> diskNames = new HashSet<string>(StringComparer.Ordinal);
    private int count, failures, gpuTempRank, gpuLoadRank;
    private float frequency, gpuTemp, gpuLoad, boardTemp;

    // Keep the identifiers used by the original HardwareMonitor settings editor.
    private readonly Dictionary<string, int> requested = new Dictionary<string, int>(StringComparer.Ordinal);
    internal IEnumerable<string> Requested => requested.Keys;
    private readonly Dictionary<ISensor, int> channels = new Dictionary<ISensor, int>();
    private readonly int extraGroups;
    internal bool Extra(int flag) => (extraGroups & flag) != 0;

    private readonly bool editing;
    private NvidiaCoreReader coreReader;
    private bool checkedCoreReader;
    internal Sample(bool editing = false)
    {
        this.editing = editing;
        string[] profile = (Environment.GetEnvironmentVariable("TM_SENSOR_ITEMS") ?? "").Split('\n');
        int.TryParse(profile[0], out extraGroups);
        for (int i = 1; i < profile.Length && i <= 128; ++i)
            if (profile[i].Length != 0) requested[profile[i]] = i - 1;
        writer = new BinaryWriter(new MemoryStream(buffer, true));
    }

    internal bool Send(Computer computer, int failed, Stream output, bool discreteFirst = false)
    {
        int length = Capture(computer, failed);
        if (discreteFirst && GpuPlan.NeedsFullGroup(failures, gpuTempRank, gpuLoadRank))
        {
            coreReader = null;
            channels.Clear(); // release references to the departing devices
            return false;
        }
        if (!editing && discreteFirst && !checkedCoreReader)
        {
            checkedCoreReader = true;
            coreReader = NvidiaCoreReader.TryCreate(computer.Hardware, Requested);
        }
        if (editing)
        {
            // The dialog must stay responsive even if a frame exceeds the pipe buffer.
            // No new frame can be requested until the parent consumed this one.
            output.BeginWrite(buffer, 0, length, result => {
                try { output.EndWrite(result); } catch (IOException) { }
            }, null);
        }
        else
        {
            output.Write(buffer, 0, length);
            output.Flush();
        }
        return true;
    }

    private int Capture(Computer computer, int failed)
    {
        failures = failed;
        count = 0;
        diskNames.Clear();
        gpuTempRank = gpuLoadRank = 3;
        frequency = gpuTemp = gpuLoad = boardTemp = -1;
        writer.BaseStream.Position = 28;
        foreach (IHardware device in computer.Hardware)
        {
            switch (device.HardwareType)
            {
                case HardwareType.Cpu: Read(device, 1); break;
                case HardwareType.GpuNvidia: Read(device, 2, 0); break;
                case HardwareType.GpuAmd: Read(device, 2, 1); break;
                case HardwareType.GpuIntel: Read(device, 2, 2); break;
                case HardwareType.Storage: Read(device, 4); break;
                case HardwareType.Motherboard: Read(device, 8); break;
                default: if (editing || requested.Count != 0) Read(device, 16); break;
            }
        }
        int length = (int)writer.BaseStream.Position;
        writer.BaseStream.Position = 0;
        writer.Write(length);
        writer.Write(0x31534D54); // TMS1
        writer.Write(failures);
        writer.Write(frequency);
        writer.Write(gpuTemp);
        writer.Write(gpuLoad);
        writer.Write(boardTemp);
        return length;
    }

    private void Add(int kind, string name, float temperature, float load)
    {
        if (string.IsNullOrEmpty(name)) return;
        int n = Math.Min(127, name.Length);
        if (char.IsHighSurrogate(name[n - 1])) n--;
        if (n == 0) return;
        if (count >= 256 || writer.BaseStream.Position + 10 + 2 * n > buffer.Length)
        {
            failures |= kind;
            return;
        }
        count++;
        writer.Write((byte)kind);
        writer.Write((byte)n);
        writer.Write(temperature);
        writer.Write(load);
        for (int i = 0; i < n; ++i) writer.Write((ushort)name[i]);
    }

    private void AddChannel(ISensor sensor, float value)
    {
        if (requested.Count == 0) return;
        if (!channels.TryGetValue(sensor, out int index))
        {
            string key = sensor.SensorType + "/" + sensor.Name;
            for (var hardware = sensor.Hardware; hardware != null; hardware = hardware.Parent)
                key = hardware.Identifier + "/" + key;
            if (!requested.TryGetValue(key, out index)) index = -1;
            if (channels.Count >= 4096) channels.Clear();
            channels[sensor] = index;
        }
        if (index >= 0) Add(16, sensor.Hardware.Name, value, index);
    }

    private void Read(IHardware device, int kind, int rank = 0, int depth = 0)
    {
        try
        {
            NvidiaCoreReader reader = coreReader?.Device == device ? coreReader : null;
            if (reader != null && !reader.TryRead())
                coreReader = reader = null; // use full discovery from this frame onward
            if (reader == null) device.Update();
            float total = 0, core = -1, load = -1, maxLoad = -1, clocks = 0;
            int temperatures = 0, clockCount = 0;
            // Sensors is a snapshot. Fetching it per index allocates an array each time.
            foreach (ISensor sensor in reader?.Sensors ?? device.Sensors)
            {
                if (sensor.ValuesTimeWindow != TimeSpan.Zero) sensor.ValuesTimeWindow = TimeSpan.Zero;
                float value = reader?.Value(sensor) ?? sensor.Value ?? float.NaN;
                if (float.IsNaN(value) || float.IsInfinity(value)) continue;
                AddChannel(sensor, value);
                if (value < 0) continue;
                switch (sensor.SensorType)
                {
                    case SensorType.Temperature when value <= 300:
                        total += value;
                        temperatures++;
                        if (kind == 1) Add(1, sensor.Name, value, -1);
                        if (kind == 2 && sensor.Name == "GPU Core") core = value;
                        break;
                    case SensorType.Clock when kind == 1 && sensor.Name != "Bus Speed" && value > 0 && value <= 20000:
                        clocks += value;
                        clockCount++;
                        break;
                    case SensorType.Load when value <= 100:
                        if ((kind == 2 && sensor.Name == "GPU Core") ||
                            (kind == 4 && sensor.Name == "Total Activity")) load = value;
                        maxLoad = Math.Max(maxLoad, value);
                        break;
                }
            }
            float temp = core >= 0 ? core : temperatures > 0 ? total / temperatures : -1;
            if (kind == 1 && frequency < 0 && clockCount > 0) frequency = clocks / clockCount / 1000;
            if (kind == 2)
            {
                if (temp >= 0 && rank < gpuTempRank) { gpuTemp = temp; gpuTempRank = rank; }
                if (load < 0) load = maxLoad;
                if (load >= 0 && rank < gpuLoadRank) { gpuLoad = load; gpuLoadRank = rank; }
            }
            if (kind == 4)
            {
                string name = device.Name;
                if (name.Length > 120) name = name.Substring(0, char.IsHighSurrogate(name[119]) ? 119 : 120);
                string unique = name;
                for (int i = 1; !diskNames.Add(unique); i++) unique = name + " #" + i;
                Add(4, unique, temp, load);
            }
            if (kind == 8 && boardTemp < 0) boardTemp = temp;
            if ((editing || kind == 8 || requested.Count != 0) && depth < 8)
                foreach (IHardware child in device.SubHardware) Read(child, kind == 8 ? 8 : 16, rank, depth + 1);
        }
        catch (Exception ex) when (!(ex.GetBaseException() is OutOfMemoryException)) { failures |= kind; }
    }
}
