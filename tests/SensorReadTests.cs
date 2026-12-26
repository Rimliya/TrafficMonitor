// Stand-in for the pinned library. Compiled with the actual frame producer
// in the test process only. No hardware access or driver is required.
using System;
using System.IO;
using System.Linq;
using LibreHardwareMonitor.Hardware;
using LibreHardwareMonitor.Interop;

namespace LibreHardwareMonitor.Hardware
{
    enum HardwareType { GpuNvidia, GpuAmd, GpuIntel, Cpu, Storage, Motherboard }
    enum SensorType { Temperature, Load, Power, Clock }

    class Computer
    {
        public IHardware[] Hardware = Array.Empty<IHardware>();
        public bool IsGpuEnabled, IsCpuEnabled, IsStorageEnabled, IsMotherboardEnabled,
            IsBatteryEnabled, IsNetworkEnabled, IsMemoryEnabled, IsControllerEnabled, IsPsuEnabled;
        public void Open() { }
        public void Close() { }
        public void Reset() { }
    }

    class ISensor
    {
        public IHardware Hardware;
        public string Name;
        public SensorType SensorType;
        public float? Value;
        public TimeSpan ValuesTimeWindow;
        public int Index { get; set; }
    }

    class IHardware
    {
        public IHardware Parent => null;
        public IHardware[] SubHardware => Array.Empty<IHardware>();
        public string Identifier => "/gpu-nvidia/0";
        public string Name => "test";
        public HardwareType HardwareType => HardwareType.GpuNvidia;
        public ISensor[] Sensors { get; }
        public int Updates { get; private set; }

        public IHardware()
        {
            Sensors = new[] {
                new ISensor { Hardware = this, Name = "GPU Package", SensorType = SensorType.Power },
                new ISensor { Hardware = this, Name = "GPU Core", SensorType = SensorType.Temperature },
                new ISensor { Hardware = this, Name = "GPU Core", SensorType = SensorType.Load }
            };
        }

        public void Update()
        {
            ++Updates;
            for (int i = 0; i < 3; ++i) Sensors[i].Value = Updates * 10 + i;
        }
    }

    sealed class Adapter : IHardware
    {
        private readonly object _nvmlDevice = new object();
        public string Fault = "";
        public int Reads;
        public object Binding => _nvmlDevice;
        class Thermal { public uint Count = 1; public Thermal[] Sensor; public uint CurrentTemp = 59; public int Target = 1; }
        class State { public State[] Utilizations; public bool IsPresent = true; public int Percentage = 93; }

        private Thermal GetThermalSettings(out int status)
        {
            ++Reads;
            if (Fault == "throw") throw new InvalidOperationException();
            if (Fault == "oom") throw new OutOfMemoryException();
            status = Fault == "error" ? -1 : 0;
            var v = new Thermal { Target = Fault == "target" ? 2 : 1 };
            v.Sensor = new[] { v };
            return v;
        }
        private State GetDynamicPstatesInfoEx(out int status)
        {
            status = 0;
            var v = new State { IsPresent = Fault != "missing", Percentage = Fault == "invalid" ? 101 : 93 };
            v.Utilizations = new[] { v };
            return v;
        }
    }
}

namespace LibreHardwareMonitor.Interop
{
    static class NvidiaML
    {
        internal static int? Power;
        public static int? NvmlDeviceGetPowerUsage(object device) => Power;
    }
}

public static class SensorReadTests
{
    private static void Require(bool condition)
    {
        if (!condition) throw new Exception("Unexpected GPU sample");
    }

    private static void Frame(Sample sample, Computer computer, float watts, float temp, float load)
    {
        using (var output = new MemoryStream())
        {
            Require(sample.Send(computer, 0, output, true));
            var bytes = output.ToArray();
            Require(BitConverter.ToInt32(bytes, 0) == bytes.Length && BitConverter.ToInt32(bytes, 8) == 0);
            Require(BitConverter.ToSingle(bytes, 16) == temp && BitConverter.ToSingle(bytes, 20) == load);
            int offset = 28;
            float[] values = { watts, temp, load };
            int[] channels = { 2, 0, 1 };
            for (int i = 0; i < 3; ++i)
            {
                Require(bytes[offset] == 16 && BitConverter.ToSingle(bytes, offset + 2) == values[i]);
                Require(BitConverter.ToSingle(bytes, offset + 6) == channels[i]);
                offset += 10 + bytes[offset + 1] * 2;
            }
            Require(offset == bytes.Length);
        }
    }

    public static void Run()
    {
        string previous = Environment.GetEnvironmentVariable("TM_SENSOR_ITEMS");
        try
        {
            const string key = "\n/gpu-nvidia/0/";
            string profile = "0" + key + "Temperature/GPU Core" + key + "Load/GPU Core" + key + "Power/GPU Package";
            Environment.SetEnvironmentVariable("TM_SENSOR_ITEMS", profile);
            foreach (string fault in new[] { "throw", "error", "target", "missing", "invalid", "power" })
            {
                var gpu = new Adapter();
                var computer = new Computer { Hardware = new IHardware[] { gpu } };
                var sample = new Sample();
                NvidiaML.Power = 12345;
                Frame(sample, computer, 10, 11, 12);
                Frame(sample, computer, 12.345f, 59, 93);
                gpu.Fault = fault;
                if (fault == "power") NvidiaML.Power = null;
                Frame(sample, computer, 20, 21, 22); // no partial or stale frame
                Frame(sample, computer, 30, 31, 32);
                Require(gpu.Reads == 2 && gpu.Updates == 3);
            }
            var missing = new Computer { Hardware = new[] { new IHardware() } };
            var fallback = new Sample();
            Frame(fallback, missing, 10, 11, 12);
            Frame(fallback, missing, 20, 21, 22);
            var adapter = new Adapter();
            adapter.Update();
            string[] ids = profile.Split('\n').Skip(1).ToArray();
            Require(NvidiaCoreReader.TryCreate(new[] { adapter, new Adapter() }, ids) == null);
            adapter.Sensors[1].Index = 1;
            Require(NvidiaCoreReader.TryCreate(new[] { adapter }, ids) == null);

            // A wrapped allocation failure must reach the supervisor. Retrying
            // a more expensive full update here can exhaust the worker's cap.
            var exhausted = new Adapter { Fault = "oom" };
            var limited = new Computer { Hardware = new IHardware[] { exhausted } };
            var session = new Sample();
            Frame(session, limited, 10, 11, 12);
            using (var pipe = new MemoryStream())
            {
                bool failed = false;
                try { session.Send(limited, 0, pipe, true); }
                catch (Exception ex) when (ex.GetBaseException() is OutOfMemoryException) { failed = true; }
                Require(failed && pipe.Length == 0 && exhausted.Updates == 1);
            }
        }
        finally { Environment.SetEnvironmentVariable("TM_SENSOR_ITEMS", previous); }
    }
}
