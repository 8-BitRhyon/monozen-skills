using System.Diagnostics;
using MaximizeToVirtualDesktop;
using MaximizeToVirtualDesktop.Interop;

using var owner = new Form();
var popup = new NativeWindow();
var child = new NativeWindow();
try
{
    popup.CreateHandle(new CreateParams { Parent = owner.Handle, Style = unchecked((int)0x80000000) }); // WS_POPUP
    child.CreateHandle(new CreateParams { Parent = popup.Handle, Style = 0x40000000 }); // WS_CHILD
    if (NativeMethods.GetWindow(popup.Handle, NativeMethods.GW_OWNER) != owner.Handle
        || NativeMethods.RootWindow(child.Handle) != popup.Handle
        || NativeMethods.RootWindow(popup.Handle) != popup.Handle)
        throw new InvalidOperationException("Owned popup clicks must not target the owner.");
    Console.WriteLine("PASS: native child and owned popup resolve to the popup.");
}
finally
{
    child.DestroyHandle();
    popup.DestroyHandle();
}

// Never shown, so the sizes are read without anything appearing on the screen.
using (var frame = new Form { FormBorderStyle = FormBorderStyle.None, StartPosition = FormStartPosition.Manual })
{
    var screen = Screen.PrimaryScreen!;
    foreach (var (bounds, expected, name) in new[]
    {
        (screen.Bounds, true, "the whole monitor"),
        (Rectangle.Inflate(screen.Bounds, 8, 8), true, "more than the monitor"),
        (Rectangle.FromLTRB(screen.Bounds.Left, screen.Bounds.Top, screen.Bounds.Right, screen.Bounds.Bottom - 1), false, "all but one row"),
        (new Rectangle(screen.Bounds.Location, new Size(400, 300)), false, "a small area"),
    })
    {
        frame.Bounds = bounds;
        _ = frame.Handle;
        if (NativeMethods.IsMinimizedOrFullScreen(frame.Handle) != expected)
            throw new InvalidOperationException($"Wrong full-screen answer for a window covering {name}: {frame.Bounds} on {screen.Bounds}.");
    }
    using var titled = new Form { StartPosition = FormStartPosition.Manual, Bounds = screen.Bounds };
    _ = titled.Handle;
    if (titled.Width < screen.Bounds.Width || titled.Height < screen.Bounds.Height)
        throw new InvalidOperationException($"The titled test window is too small to prove anything: {titled.Bounds}.");
    if (NativeMethods.IsMinimizedOrFullScreen(titled.Handle))
        throw new InvalidOperationException("A restored window as large as the monitor is not full screen.");
    Console.WriteLine("PASS: full screen is recognized from the real window and monitor sizes.");
}
// ShellExecute gives cmd its own hidden console. Some terminal hosts don't expose one.
using var cmd = Process.Start(new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "cmd.exe"))
{
    Arguments = @"/d /c %SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe -NoProfile -NonInteractive -Command Start-Sleep -Seconds 2",
    UseShellExecute = true,
    WindowStyle = ProcessWindowStyle.Hidden,
}) ?? throw new InvalidOperationException("Unable to start the console probe.");
WindowIdentity console = default;
while (!cmd.WaitForExit(50) && !console.IsValid)
{
    NativeMethods.EnumWindows((hwnd, _) =>
    {
        var window = NativeMethods.ReadWindowIdentity(hwnd);
        if (window.ProcessId != cmd.Id || !NativeMethods.IsClassicConsole(hwnd)) return true;
        console = window;
        return false;
    }, IntPtr.Zero);
}
if (console.IsValid)
{
    if (!NativeMethods.MatchesWindow(console) || NativeMethods.IsMoveSizeActive(console))
        throw new InvalidOperationException("An idle console client blocked desktop operations.");
    Console.WriteLine("PASS: idle native console does not block desktop operations.");
}
else Console.WriteLine("SKIP: no classic console window was exposed by this terminal host.");
cmd.WaitForExit();
