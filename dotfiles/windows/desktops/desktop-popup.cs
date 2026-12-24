// Desktop pop-up
// Shows a small picture in the bottom-left corner whenever you move to another desktop:
// a desktop sliding by, with the arrow for the direction lit up. No words.
// It sits level with the dock and uses the same height, spacing and corners.
// Alt + Q closes the current window, like Cmd + Q on a Mac.
// Alt + C, V, X, Z, A, S, F, T, W and N do what Ctrl does with those letters, so your thumb can do the work.
// Alt + Shift + N opens a new window on its own desktop.
//
// To rebuild after a change:
//   C:\Windows\Microsoft.NET\Framework64\v4.0.30319\csc.exe /target:winexe /out:"Desktop pop-up.exe" desktop-popup.cs

using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Windows.Forms;
using Microsoft.Win32;

public static class Look
{
    // Measured from the dock, in pixels at 100% scale.
    public const float SideGap = 7, TopGap = 4, BottomGap = 8, Radius = 20, Width = 132, Height = 56;
    static readonly Color Fill = Color.FromArgb(224, 14, 16, 18), Edge = Color.FromArgb(56, 255, 255, 255);

    // direction: 1 = moved right, -1 = moved left. t: 0 to 1 through the slide.
    public static void Draw(Graphics g, float scale, int direction, float t, Color accent)
    {
        g.SmoothingMode = SmoothingMode.AntiAlias;
        g.PixelOffsetMode = PixelOffsetMode.HighQuality;
        g.ScaleTransform(scale, scale);
        using (var pill = Rounded(0.5f, 0.5f, Width - 1, Height - 1, Radius))
        using (var fill = new SolidBrush(Fill))
        using (var edge = new Pen(Edge, 1))
        {
            g.FillPath(fill, pill);
            g.DrawPath(edge, pill);
        }
        float slide = 1 - (float)Math.Pow(1 - t, 3);
        const float step = 50;
        g.SetClip(new RectangleF(27, 0, Width - 54, Height));   // keeps the desktops clear of the arrows
        Desktop(g, -direction * step * slide);          // the one you left
        Desktop(g, direction * step * (1 - slide));     // the one you are on
        g.ResetClip();
        float nudge = 3 * (float)Math.Sin(Math.PI * t);
        Arrow(g, -1, direction < 0 ? nudge : 0, direction < 0 ? accent : Color.FromArgb(64, 255, 255, 255));
        Arrow(g, 1, direction > 0 ? nudge : 0, direction > 0 ? accent : Color.FromArgb(64, 255, 255, 255));
    }

    static void Desktop(Graphics g, float offset)
    {
        float visible = 1 - Math.Abs(offset) / 44;
        if (visible <= 0) return;
        const float w = 36, h = 24;
        float x = Width / 2 + offset - w / 2, y = Height / 2 - h / 2;
        using (var screen = Rounded(x, y, w, h, 5))
        using (var glass = new SolidBrush(Color.FromArgb((int)(34 * visible), 255, 255, 255)))
        using (var line = new Pen(Color.FromArgb((int)(240 * visible), 255, 255, 255), 1.8f))
        using (var dock = Rounded(x + w / 2 - 6, y + h - 6.5f, 12, 2.5f, 1.25f))
        using (var dockFill = new SolidBrush(Color.FromArgb((int)(240 * visible), 255, 255, 255)))
        {
            g.FillPath(glass, screen);
            g.DrawPath(line, screen);
            g.FillPath(dockFill, dock);
        }
    }

    static void Arrow(Graphics g, int side, float nudge, Color color)
    {
        float x = Width / 2 + side * (48 + nudge), y = Height / 2;
        using (var pen = new Pen(color, 2.4f) { StartCap = LineCap.Round, EndCap = LineCap.Round, LineJoin = LineJoin.Round })
            g.DrawLines(pen, new[] { new PointF(x - side * 2.5f, y - 5), new PointF(x + side * 2.5f, y), new PointF(x - side * 2.5f, y + 5) });
    }

    static GraphicsPath Rounded(float x, float y, float w, float h, float r)
    {
        var p = new GraphicsPath();
        float d = r * 2;
        p.AddArc(x, y, d, d, 180, 90);
        p.AddArc(x + w - d, y, d, d, 270, 90);
        p.AddArc(x + w - d, y + h - d, d, d, 0, 90);
        p.AddArc(x, y + h - d, d, d, 90, 90);
        p.CloseFigure();
        return p;
    }
}

// Tells the pop-up which way you went. Windows records the current desktop in the registry as you switch.
public sealed class DesktopWatcher
{
    const string Key = @"Software\Microsoft\Windows\CurrentVersion\Explorer\VirtualDesktops";
    [DllImport("advapi32.dll")] static extern int RegNotifyChangeKeyValue(SafeHandle key, bool subtree, uint filter, IntPtr signal, bool async);

    readonly Action<int> _moved;
    List<Guid> _order = new List<Guid>();
    Guid _current;

    public DesktopWatcher(Action<int> moved) { _moved = moved; }

    public void Start()
    {
        new Thread(Watch) { IsBackground = true, Name = "Desktop watcher" }.Start();
    }

    void Watch()
    {
        while (true)
        {
            try
            {
                using (var key = Registry.CurrentUser.OpenSubKey(Key))
                {
                    if (key == null) { Thread.Sleep(5000); continue; }
                    Read(key);
                    while (RegNotifyChangeKeyValue(key.Handle, false, 4 /* a value changed */, IntPtr.Zero, false) == 0) Read(key);
                }
            }
            catch (Exception e) { Trace.WriteLine(e); }
            Thread.Sleep(1000);
        }
    }

    void Read(RegistryKey key)
    {
        var now = key.GetValue("CurrentVirtualDesktop") as byte[];
        var ids = key.GetValue("VirtualDesktopIDs") as byte[];
        if (now == null || now.Length != 16 || ids == null) return;
        var order = new List<Guid>();
        for (int i = 0; i + 16 <= ids.Length; i += 16)
        {
            var one = new byte[16];
            Array.Copy(ids, i, one, 0, 16);
            order.Add(new Guid(one));
        }
        var current = new Guid(now);
        int direction = Direction(_order, order, _current, current);
        _order = order;
        _current = current;
        if (direction != 0) _moved(direction);
    }

    // The old order is used when it knows both desktops, because the one you left may be gone already.
    public static int Direction(List<Guid> before, List<Guid> after, Guid from, Guid to)
    {
        if (from == Guid.Empty || from == to) return 0;
        foreach (var order in new[] { before, after })
        {
            int a = order.IndexOf(from), b = order.IndexOf(to);
            if (a >= 0 && b >= 0) return b > a ? 1 : -1;
        }
        return 1;
    }
}

// Alt + Q asks the current window to close, the same way Alt + F4 does, so apps can still offer to save.
public static class QuitKey
{
    public const int Pressed = 0x0312;   // WM_HOTKEY
    const uint Alt = 0x0001, NoRepeat = 0x4000, Q = 0x51;
    [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr h, int id, uint modifiers, uint key);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern int GetClassName(IntPtr h, StringBuilder name, int length);
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint message, IntPtr w, IntPtr l);

    // The desktop, the dock and Task View. Closing the desktop would open the shut down window.
    static readonly string[] Keep = { "Progman", "WorkerW", "Shell_TrayWnd", "Shell_SecondaryTrayWnd", "XamlExplorerHostIslandWindow" };

    public const int Id = 1;
    public static bool Register(IntPtr window) { return RegisterHotKey(window, Id, Alt | NoRepeat, Q); }

    public static bool CanClose(string windowClass) { return Array.IndexOf(Keep, windowClass) < 0; }

    public static string ClassOf(IntPtr h)
    {
        var name = new StringBuilder(256);
        GetClassName(h, name, name.Capacity);
        return name.ToString();
    }

    public static void CloseCurrentWindow()
    {
        IntPtr h = GetForegroundWindow();
        if (h != IntPtr.Zero && CanClose(ClassOf(h))) PostMessage(h, 0x0112 /* WM_SYSCOMMAND */, new IntPtr(0xF060) /* SC_CLOSE */, IntPtr.Zero);
    }
}

// Puts the everyday Cmd shortcuts from a Mac on Alt: Alt + C sends Ctrl + C, and so on.
// Alt + Shift + N opens a new window and gives it its own desktop.
// The keys belong to this program only while an app that wants them is in front.
public static class AltKeys
{
    public enum Rule { Everything, CopyAndPaste, Nothing }

    const string Letters = "CVXZASFTWN";   // the first two also work in a terminal
    const int First = 10, OwnDesktop = 20;
    const uint Alt = 0x0001, Shift = 0x0004, NoRepeat = 0x4000;
    const ushort LShift = 0xA0, LCtrl = 0xA2, LAlt = 0xA4, Insert = 0x2D;
    static readonly ushort[] Modifiers = { LShift, 0xA1, LCtrl, 0xA3, LAlt, 0xA5, 0x5B, 0x5C };
    static readonly ushort[] Extended = { 0xA3, 0xA5, 0x5B, 0x5C, Insert };

    static readonly string[] Terminals = { "CASCADIA_HOSTING_WINDOW_CLASS", "ConsoleWindowClass" };
    static readonly string[] LeftAlone = { "blender" };   // uses Alt + letters for its own tools

    [StructLayout(LayoutKind.Sequential)] struct KEY { public ushort Vk, Scan; public uint Flags, Time; public IntPtr Extra; }
    [StructLayout(LayoutKind.Sequential)] struct INPUT { public uint Type; public KEY Key; public long Rest; }
    delegate void WinEvent(IntPtr hook, uint what, IntPtr h, int item, int child, uint thread, uint time);
    delegate bool EnumProc(IntPtr h, IntPtr l);
    [DllImport("user32.dll")] static extern bool RegisterHotKey(IntPtr h, int id, uint modifiers, uint key);
    [DllImport("user32.dll")] static extern bool UnregisterHotKey(IntPtr h, int id);
    [DllImport("user32.dll")] static extern IntPtr SetWinEventHook(uint min, uint max, IntPtr module, WinEvent f, uint process, uint thread, uint flags);
    [DllImport("user32.dll")] static extern uint SendInput(uint count, INPUT[] inputs, int size);
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int key);
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc f, IntPtr l);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h, uint which);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr h, int index);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint process);
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access, bool inherit, uint process);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode)] static extern bool QueryFullProcessImageName(IntPtr process, uint flags, StringBuilder name, ref uint length);

    static readonly WinEvent Changed = delegate (IntPtr hook, uint what, IntPtr h, int item, int child, uint thread, uint time) { Follow(h); };   // kept here so it is never cleaned up
    static IntPtr _window;
    static Rule _rule = Rule.Nothing;
    static ushort _down;                    // the letter your finger is still on
    static readonly System.Windows.Forms.Timer _finger = new System.Windows.Forms.Timer { Interval = 10 };

    public static void Start(IntPtr window)
    {
        _window = window;
        _wait.Tick += delegate { LookForNewWindow(); };
        _finger.Tick += delegate { if (GetAsyncKeyState(_down) >= 0) { _down = 0; _finger.Stop(); } };
        SetWinEventHook(3 /* another window came to the front */, 3, IntPtr.Zero, Changed, 0, 0, 0);
        Follow(GetForegroundWindow());
    }

    public static Rule RuleFor(string windowClass, string program)
    {
        if (Array.IndexOf(LeftAlone, program.ToLowerInvariant()) >= 0) return Rule.Nothing;
        return Array.IndexOf(Terminals, windowClass) >= 0 ? Rule.CopyAndPaste : Rule.Everything;
    }

    static int Count(Rule rule) { return rule == Rule.Everything ? Letters.Length : rule == Rule.CopyAndPaste ? 2 : 0; }

    static void Follow(IntPtr h)
    {
        if (h == IntPtr.Zero) return;
        Rule rule = RuleFor(QuitKey.ClassOf(h), ProgramOf(h));
        if (rule == _rule) return;
        for (int i = Count(rule); i < Count(_rule); i++) UnregisterHotKey(_window, First + i);
        for (int i = Count(_rule); i < Count(rule); i++)
            if (!RegisterHotKey(_window, First + i, Alt | NoRepeat, Letters[i])) Trace.WriteLine("Alt + " + Letters[i] + " is already used by another app");
        if (rule == Rule.Everything) RegisterHotKey(_window, OwnDesktop, Alt | Shift | NoRepeat, 'N');
        else UnregisterHotKey(_window, OwnDesktop);
        _rule = rule;
    }

    public static void Pressed(int id)
    {
        Follow(GetForegroundWindow());
        int i = id - First;
        if (id != OwnDesktop && (i < 0 || i >= Letters.Length)) return;
        ushort key = id == OwnDesktop ? 'N' : Letters[i];
        if (key == _down) return;                                // holding Alt + W must close one tab, not all of them
        _down = key;
        _finger.Start();
        if (id == OwnDesktop) { if (_rule == Rule.Everything) OpenOnItsOwnDesktop(); }
        else if (i >= Count(_rule)) Send(key, LAlt);             // the app changed a moment ago and wants this key itself
        else if (_rule == Rule.Everything) Send(key, LCtrl);
        else if (key == 'C') Send(Insert, LCtrl);    // copies too, but can never stop a running command
        else Send(Insert, LShift);
    }

    // Lets go of the keys you are holding, presses the shortcut, then puts them back, all in one go.
    static void Send(ushort key, params ushort[] with)
    {
        var held = new List<ushort>();
        foreach (ushort m in Modifiers) if (GetAsyncKeyState(m) < 0) held.Add(m);
        bool stillDown = GetAsyncKeyState(key) < 0;
        var list = new List<INPUT>();
        if (held.Count > 0) Tap(list, LCtrl);                    // so letting go of Alt does not open a menu
        foreach (ushort m in held) list.Add(Make(m, true));
        if (stillDown) list.Add(Make(key, true));                // so apps do not take it for a key held down
        foreach (ushort m in with) list.Add(Make(m, false));
        list.Add(Make(key, false));
        if (!stillDown) list.Add(Make(key, true));               // otherwise your own finger lets go of it
        for (int i = with.Length - 1; i >= 0; i--) list.Add(Make(with[i], true));
        foreach (ushort m in held) list.Add(Make(m, false));
        if (held.Count > 0) Tap(list, LCtrl);
        SendInput((uint)list.Count, list.ToArray(), Marshal.SizeOf(typeof(INPUT)));
    }

    static void Tap(List<INPUT> list, ushort key) { list.Add(Make(key, false)); list.Add(Make(key, true)); }

    static INPUT Make(ushort key, bool up)
    {
        uint flags = (up ? 2u : 0u) | (Array.IndexOf(Extended, key) >= 0 ? 1u : 0u);
        return new INPUT { Type = 1, Key = new KEY { Vk = key, Scan = (ushort)MapVirtualKey(key, 0), Flags = flags } };
    }

    static string ProgramOf(IntPtr h)
    {
        uint id;
        GetWindowThreadProcessId(h, out id);
        IntPtr process = OpenProcess(0x1000 /* only its name */, false, id);
        if (process == IntPtr.Zero) return "";
        var name = new StringBuilder(1024);
        uint length = (uint)name.Capacity;
        bool found = QueryFullProcessImageName(process, 0, name, ref length);
        CloseHandle(process);
        return found ? System.IO.Path.GetFileNameWithoutExtension(name.ToString()) : "";
    }

    // Presses Ctrl + N, waits for the new window, then presses MaximizeToVirtualDesktop's own shortcut.
    // Apps that open a tab or nothing at all are left as they are.
    const int SettleMs = 250, GiveUpMs = 4000;
    static readonly System.Windows.Forms.Timer _wait = new System.Windows.Forms.Timer { Interval = 50 };
    static readonly Stopwatch _clock = new Stopwatch();
    static HashSet<IntPtr> _before;
    static string _program;
    static IntPtr _found;
    static long _since;

    static void OpenOnItsOwnDesktop()
    {
        _before = new HashSet<IntPtr>();
        EnumWindows(delegate (IntPtr h, IntPtr l) { if (IsWindowVisible(h)) _before.Add(h); return true; }, IntPtr.Zero);
        _program = ProgramOf(GetForegroundWindow());
        _found = IntPtr.Zero;
        Send('N', LCtrl);
        _clock.Restart();
        _wait.Start();
    }

    static void LookForNewWindow()
    {
        IntPtr h = GetForegroundWindow();
        long now = _clock.ElapsedMilliseconds;
        bool ready = h != IntPtr.Zero && !_before.Contains(h) && GetWindow(h, 4 /* owner */) == IntPtr.Zero
            && (GetWindowLong(h, -16) & 0x00010000 /* can be maximized */) != 0 && ProgramOf(h) == _program;
        if (!ready) _found = IntPtr.Zero;
        else if (h != _found) { _found = h; _since = now; }
        else if (now - _since >= SettleMs)
        {
            _wait.Stop();
            Send('X', LCtrl, LAlt, LShift);
            return;
        }
        if (now > GiveUpMs) _wait.Stop();
    }
}

public sealed class PopUp : Form
{
    const int SlideMs = 200, HoldMs = 800, FadeMs = 150;
    // Windows covers the whole screen, dock included, with its own slide. Start once that is gone.
    const int WaitAtLeastMs = 60, WaitAtMostMs = 1500;
    static readonly string[] WindowsSlide = { "VirtualDesktopGestureSwitcher", "VirtualDesktopHotkeySwitcher" };

    [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential, Pack = 1)] struct BLEND { public byte Op, Flags, Alpha, Format; }
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindow(string cls, string title);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] static extern IntPtr FindWindowEx(IntPtr parent, IntPtr after, string cls, string title);
    [DllImport("dwmapi.dll")] static extern int DwmGetWindowAttribute(IntPtr h, int attribute, out int value, int size);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr h);
    [DllImport("user32.dll")] static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int w, int hh, uint flags);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int command);
    [DllImport("user32.dll")] static extern bool UpdateLayeredWindow(IntPtr h, IntPtr screen, ref POINT at, ref SIZE size, IntPtr source, ref POINT from, uint key, ref BLEND blend, uint flags);
    [DllImport("user32.dll")] static extern IntPtr GetDC(IntPtr h);
    [DllImport("user32.dll")] static extern int ReleaseDC(IntPtr h, IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr CreateCompatibleDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(IntPtr dc);
    [DllImport("gdi32.dll")] static extern IntPtr SelectObject(IntPtr dc, IntPtr o);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(IntPtr o);
    [StructLayout(LayoutKind.Sequential)] struct SIZE { public int W, H; }

    readonly System.Windows.Forms.Timer _timer = new System.Windows.Forms.Timer { Interval = 15 };
    readonly Stopwatch _clock = new Stopwatch();
    int _direction = 1;
    float _scale = 1;
    Point _at;
    Color _accent = Color.White;
    bool _waiting, _settled;

    public PopUp()
    {
        FormBorderStyle = FormBorderStyle.None;
        ShowInTaskbar = false;
        StartPosition = FormStartPosition.Manual;
        _timer.Tick += delegate { Step(); };
        CreateHandle();
        if (!QuitKey.Register(Handle)) Trace.WriteLine("Alt + Q is already used by another app");
        AltKeys.Start(Handle);
        new DesktopWatcher(delegate (int d) { try { BeginInvoke((Action)delegate { Moved(d); }); } catch (InvalidOperationException) { } }).Start();
    }

    protected override CreateParams CreateParams
    {
        get
        {
            var p = base.CreateParams;
            // Layered, click-through, never active, on top, and out of Alt+Tab and Task View.
            p.ExStyle |= 0x00080000 | 0x00000020 | 0x08000000 | 0x00000008 | 0x00000080;
            return p;
        }
    }

    protected override void SetVisibleCore(bool value) { base.SetVisibleCore(false); }

    protected override void WndProc(ref Message m)
    {
        if (m.Msg != QuitKey.Pressed) base.WndProc(ref m);
        else if (m.WParam.ToInt32() == QuitKey.Id) QuitKey.CloseCurrentWindow();
        else AltKeys.Pressed(m.WParam.ToInt32());
    }

    void Moved(int direction)
    {
        _direction = direction;
        _waiting = true;
        _clock.Restart();
        _timer.Start();
    }

    void Begin()
    {
        _waiting = _settled = false;
        Place();
        _clock.Restart();
        Render(0, 255);
        ShowWindow(Handle, 4);
        SetWindowPos(Handle, new IntPtr(-1), 0, 0, 0, 0, 0x0013);
    }

    static bool WindowsIsSliding()
    {
        foreach (string name in WindowsSlide)
        {
            // The Faster Virtual Desktop Switching mod keeps spare slide windows that are cloaked. Those do not count.
            IntPtr h = IntPtr.Zero;
            while ((h = FindWindowEx(IntPtr.Zero, h, name, null)) != IntPtr.Zero)
            {
                int cloaked;
                if (IsWindowVisible(h) && (DwmGetWindowAttribute(h, 14, out cloaked, 4) != 0 || cloaked == 0)) return true;
            }
        }
        return false;
    }

    // Level with the dock, as far from the left edge as the dock's right end is from the right edge.
    void Place()
    {
        IntPtr bar = FindWindow("Shell_TrayWnd", null);
        RECT r;
        if (bar != IntPtr.Zero && GetWindowRect(bar, out r))
        {
            _scale = GetDpiForWindow(bar) / 96f;
            _at = new Point(r.L + (int)Math.Round(Look.SideGap * _scale), r.T + (int)Math.Round(Look.TopGap * _scale));
        }
        var screen = Screen.PrimaryScreen.Bounds;
        int height = (int)Math.Round(Look.Height * _scale), bottom = screen.Bottom - (int)Math.Round(Look.BottomGap * _scale);
        if (_at.Y < screen.Top || _at.Y + height > bottom) _at = new Point(screen.Left + (int)Math.Round(Look.SideGap * _scale), bottom - height);
        using (var key = Registry.CurrentUser.OpenSubKey(@"Software\Microsoft\Windows\DWM"))
        {
            object v = key == null ? null : key.GetValue("AccentColor");
            if (v is int) { int c = (int)v; _accent = Color.FromArgb(255, c & 255, (c >> 8) & 255, (c >> 16) & 255); }
        }
    }

    void Step()
    {
        long ms = _clock.ElapsedMilliseconds;
        if (_waiting)
        {
            if (ms >= WaitAtMostMs || (ms >= WaitAtLeastMs && !WindowsIsSliding())) Begin();
            return;
        }
        if (ms >= HoldMs + FadeMs)
        {
            _timer.Stop();
            ShowWindow(Handle, 0);
            return;
        }
        if (_settled && ms < HoldMs) return;            // nothing moves while it rests
        _settled = ms >= SlideMs;
        float fade = ms <= HoldMs ? 1 : 1 - (ms - HoldMs) / (float)FadeMs;
        Render(Math.Min(1, ms / (float)SlideMs), (byte)(255 * fade));
    }

    void Render(float t, byte alpha)
    {
        int w = (int)Math.Round(Look.Width * _scale), h = (int)Math.Round(Look.Height * _scale);
        using (var picture = new Bitmap(w, h, PixelFormat.Format32bppPArgb))
        {
            using (var g = Graphics.FromImage(picture)) Look.Draw(g, _scale, _direction, t, _accent);
            IntPtr screen = GetDC(IntPtr.Zero), dc = CreateCompatibleDC(screen), bits = picture.GetHbitmap(Color.FromArgb(0)), old = SelectObject(dc, bits);
            try
            {
                var at = new POINT { X = _at.X, Y = _at.Y };
                var from = new POINT();
                var size = new SIZE { W = w, H = h };
                var blend = new BLEND { Alpha = alpha, Format = 1 };
                UpdateLayeredWindow(Handle, screen, ref at, ref size, dc, ref from, 0, ref blend, 2);
            }
            finally { SelectObject(dc, old); DeleteObject(bits); DeleteDC(dc); ReleaseDC(IntPtr.Zero, screen); }
        }
    }
}

static class Program
{
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(IntPtr value);

    [STAThread]
    static void Main()
    {
        bool first;
        using (new Mutex(true, @"Local\DesktopPopUp", out first))
        {
            if (!first) return;
            SetProcessDpiAwarenessContext(new IntPtr(-4));
            using (new PopUp()) Application.Run();
        }
    }
}
