using System.Runtime.InteropServices;

namespace MaximizeToVirtualDesktop.Interop;

internal static partial class NativeMethods
{
    internal const int VK_LBUTTON = 0x01;
    internal const uint EVENT_SYSTEM_MOVESIZESTART = 0x000A;
    private const uint GA_ROOT = 2;
    private const uint GUI_INMOVESIZE = 0x0002;

    [DllImport("user32.dll")]
    private static extern IntPtr GetAncestor(IntPtr hwnd, uint flags);

    [DllImport("user32.dll", SetLastError = true)]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetGUIThreadInfo(uint threadId, ref GUITHREADINFO info);

    [StructLayout(LayoutKind.Sequential)]
    private struct GUITHREADINFO
    {
        public uint cbSize, flags;
        public IntPtr hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret;
        public RECT rcCaret;
    }

    internal static WindowIdentity ReadWindowIdentity(IntPtr hwnd)
    {
        uint threadId = GetWindowThreadProcessId(hwnd, out int processId);
        return new(hwnd, processId, threadId);
    }

    internal static bool MatchesWindow(WindowIdentity window)
        => window.IsValid && IsWindow(window.Hwnd) && ReadWindowIdentity(window.Hwnd) == window;

    internal static IntPtr RootWindow(IntPtr hwnd) => GetAncestor(hwnd, GA_ROOT);

    internal static bool IsTopLevelWindow(IntPtr hwnd)
        => hwnd != IntPtr.Zero && RootWindow(hwnd) == hwnd;

    /// <summary>Same foreground test automatic admission uses, without the rest of the snapshot.</summary>
    internal static bool IsForegroundRoot(IntPtr hwnd)
    {
        IntPtr foreground = GetForegroundWindow();
        return foreground != IntPtr.Zero && RootWindow(foreground) == hwnd;
    }

    internal static unsafe bool IsClassicConsole(IntPtr hwnd)
    {
        char* name = stackalloc char[32];
        int length = GetClassName(hwnd, name, 32);
        return new ReadOnlySpan<char>(name, length) is "ConsoleWindowClass";
    }

    internal static bool IsMoveSizeActive(WindowIdentity window)
    {
        if (!MatchesWindow(window)) return false;
        var info = new GUITHREADINFO { cbSize = (uint)Marshal.SizeOf<GUITHREADINFO>() };
        if (!GetGUIThreadInfo(window.ThreadId, ref info))
        {
            // Classic consoles can report the non-GUI client thread instead of conhost.
            // Only for that case, query the real foreground input queue if active.
            const int ErrorInvalidParameter = 87;
            if (Marshal.GetLastPInvokeError() != ErrorInvalidParameter || !IsClassicConsole(window.Hwnd)) return true;
            if (!IsForegroundRoot(window.Hwnd)) return false;
            if (!GetGUIThreadInfo(0, ref info)) return true;
        }
        return (info.flags & GUI_INMOVESIZE) != 0 || info.hwndMoveSize != IntPtr.Zero;
    }

    internal const uint EVENT_OBJECT_SHOW = 0x8002;
    internal const uint EVENT_OBJECT_HIDE = 0x8003;
    private const uint DWMWA_CLOAKED = 14;

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    internal static extern bool IsIconic(IntPtr hwnd);

    [DllImport("dwmapi.dll")]
    private static extern int DwmGetWindowAttribute(IntPtr hwnd, uint attribute,
        out uint value, uint size);

    internal static bool TryGetCloakFlags(IntPtr hwnd, out uint flags)
        => DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, out flags, sizeof(uint)) >= 0;

    private const uint MONITOR_DEFAULTTONEAREST = 2;

    [StructLayout(LayoutKind.Sequential)]
    private struct MONITORINFO
    {
        public uint cbSize;
        public RECT rcMonitor, rcWork;
        public uint dwFlags;
    }

    [DllImport("user32.dll")]
    private static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);

    [DllImport("user32.dll", EntryPoint = "GetMonitorInfoW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetMonitorInfo(IntPtr monitor, ref MONITORINFO info);

    [DllImport("user32.dll")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);

    private const int GWL_STYLE = -16, WS_CAPTION = 0x00C00000;

    [DllImport("user32.dll", EntryPoint = "GetWindowLongW")]
    private static extern int GetWindowStyle(IntPtr hwnd, int index = GWL_STYLE);

    /// <summary>
    /// True while a window has left the maximized state without being restored: it is minimized,
    /// or it covers its whole monitor without a title bar (full-screen video, F11). Neither ends
    /// its own desktop. A restored window can be as large as the monitor, but keeps its title bar.
    /// </summary>
    internal static bool IsMinimizedOrFullScreen(IntPtr hwnd)
    {
        if (IsIconic(hwnd)) return true;
        if ((GetWindowStyle(hwnd) & WS_CAPTION) == WS_CAPTION) return false;
        var info = new MONITORINFO { cbSize = (uint)Marshal.SizeOf<MONITORINFO>() };
        if (!GetWindowRect(hwnd, out var window)
            || !GetMonitorInfo(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), ref info)) return false;
        var screen = info.rcMonitor;
        return window.Left <= screen.Left && window.Top <= screen.Top
            && window.Right >= screen.Right && window.Bottom >= screen.Bottom;
    }
}
