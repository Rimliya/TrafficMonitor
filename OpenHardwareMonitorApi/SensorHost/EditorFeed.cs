using System;
using System.IO;
using System.Runtime.InteropServices;
using LibreHardwareMonitor.Hardware;

// The original WinForms dialogs own a Computer. While one is open, reuse it
// for the main window so there is still only one process accessing sensors.
public sealed class EditorFeed
{
    [DllImport("kernel32.dll")]
    private static extern IntPtr GetStdHandle(int handle);
    [DllImport("kernel32.dll")]
    private static extern bool PeekNamedPipe(IntPtr pipe, IntPtr buffer, uint size,
        IntPtr read, out uint available, IntPtr remaining);

    private readonly Sample sample = new Sample(editing: true);
    private readonly Stream input = Console.OpenStandardInput();
    private readonly Stream output = Console.OpenStandardOutput();
    private readonly IntPtr handle = GetStdHandle(-10);
    private int last = Environment.TickCount;

    public bool Refresh(Computer computer, IVisitor visitor, bool refreshDialog)
    {
        if (!PeekNamedPipe(handle, IntPtr.Zero, 0, IntPtr.Zero, out uint bytes, IntPtr.Zero))
            return false;
        if (bytes != 0)
        {
            if (input.ReadByte() < 1) return false;
            sample.Send(computer, 0, output);
        }
        else if (refreshDialog && unchecked(Environment.TickCount - last) >= 1000)
        {
            // There may be no subscribers while choosing sensors for the first time.
            computer.Accept(visitor);
        }
        else return false;
        last = Environment.TickCount;
        return true;
    }
}
