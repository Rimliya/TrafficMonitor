using System;
using System.Threading;
using LibreHardwareMonitor.Hardware;

// Use the WinForms timer's real pipe and async writer, with no forms, drivers
// or selected hardware. Only run in the isolated test folder.
internal static class EditorProbe
{
    private static int Main()
    {
        if (Console.OpenStandardInput().ReadByte() != 0) return 1;
        var feed = new EditorFeed();
        var computer = new Computer();
        int replies = 0;
        int start = Environment.TickCount;
        while (unchecked(Environment.TickCount - start) < 8000)
        {
            // Request 33 confirms the parent received frame 32.
            if (feed.Refresh(computer, null, false) && ++replies == 33) return 10;
            Thread.Sleep(2);
        }
        return 2;
    }
}
