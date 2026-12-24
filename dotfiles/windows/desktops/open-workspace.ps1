# Open workspace
# Puts each app below full screen on its own desktop, so a three-finger swipe moves between them.
# Safe to run again: apps that are already set up are left alone.
# Needs MaximizeToVirtualDesktop, using its default shortcut (Ctrl+Alt+Shift+X).

# Left to right. Add, remove or reorder lines here. To find an Id, run Get-StartApps.
$Apps = @(
    @{ Name = 'Dia';         Process = 'Dia';         Id = 'TheBrowserCompany.Dia_ttt1ap7aakyb4!Dia' }
    @{ Name = 'Antigravity'; Process = 'Antigravity'; Id = 'com.google.antigravity' }
    @{ Name = 'Claude';      Process = 'claude';      Id = 'AnthropicPBC.Claude_fnn82j28hfe8t!Claude' }
)

# The app you end up looking at.
$FinishOn = 'Dia'

# How long to wait for a closed app to open, in seconds.
$OpenTimeout = 45

# ---------------------------------------------------------------------------

$ErrorActionPreference = 'Stop'

Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Threading;

[ComImport, Guid("a5cd92ff-29be-454c-8d04-d82879fb3f1b"), InterfaceType(ComInterfaceType.InterfaceIsIUnknown)]
public interface IVirtualDesktopManager
{
    [PreserveSig] int IsWindowOnCurrentVirtualDesktop(IntPtr hwnd, out bool onCurrent);
    [PreserveSig] int GetWindowDesktopId(IntPtr hwnd, out Guid id);
    [PreserveSig] int MoveWindowToDesktop(IntPtr hwnd, ref Guid id);
}

[ComImport, Guid("aa509086-5ca9-4c25-8f95-589d3c07b48a")]
public class VirtualDesktopManager { }

public static class Win
{
    delegate bool EnumProc(IntPtr h, IntPtr l);

    [StructLayout(LayoutKind.Sequential)] struct RECT { public int L, T, R, B; }
    [StructLayout(LayoutKind.Sequential)] struct PLACEMENT { public int Length, Flags, ShowCmd, MinX, MinY, MaxX, MaxY; public RECT Normal; }

    // Layout of the 64-bit INPUT struct, keyboard fields only.
    [StructLayout(LayoutKind.Explicit, Size = 40)]
    struct INPUT
    {
        [FieldOffset(0)] public uint Type;
        [FieldOffset(8)] public ushort Vk;
        [FieldOffset(10)] public ushort Scan;
        [FieldOffset(12)] public uint Flags;
    }

    [StructLayout(LayoutKind.Sequential)] struct MONITORINFO { public int Size; public RECT Monitor, Work; public uint Flags; }

    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern IntPtr MonitorFromWindow(IntPtr h, uint flags);
    [DllImport("user32.dll")] static extern bool GetMonitorInfo(IntPtr m, ref MONITORINFO info);
    [DllImport("user32.dll")] static extern bool EnumWindows(EnumProc p, IntPtr l);
    [DllImport("user32.dll")] static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] static extern int GetWindowTextLength(IntPtr h);
    [DllImport("user32.dll")] static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll")] static extern IntPtr GetWindow(IntPtr h, uint cmd);
    [DllImport("user32.dll")] static extern int GetWindowLong(IntPtr h, int index);
    [DllImport("user32.dll")] static extern bool GetWindowPlacement(IntPtr h, ref PLACEMENT p);
    [DllImport("user32.dll")] static extern bool ShowWindow(IntPtr h, int cmd);
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] static extern bool BringWindowToTop(IntPtr h);
    [DllImport("user32.dll")] static extern bool AttachThreadInput(uint a, uint b, bool attach);
    [DllImport("kernel32.dll")] static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] static extern short GetAsyncKeyState(int vk);
    [DllImport("user32.dll")] static extern uint MapVirtualKey(uint code, uint type);
    [DllImport("user32.dll", SetLastError = true)] static extern uint SendInput(uint n, INPUT[] inputs, int size);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool IsZoomed(IntPtr h);
    [DllImport("user32.dll")] public static extern bool IsIconic(IntPtr h);

    static readonly IVirtualDesktopManager Desktops = (IVirtualDesktopManager)new VirtualDesktopManager();

    public static Guid DesktopOf(IntPtr h)
    {
        Guid id;
        return Desktops.GetWindowDesktopId(h, out id) == 0 ? id : Guid.Empty;
    }

    // True if the window fills its screen, maximized or in the app's own full-screen mode.
    public static bool FillsScreen(IntPtr h)
    {
        if (IsZoomed(h)) return true;
        RECT r;
        var m = new MONITORINFO();
        m.Size = Marshal.SizeOf(typeof(MONITORINFO));
        if (!GetWindowRect(h, out r) || !GetMonitorInfo(MonitorFromWindow(h, 2), ref m)) return false;
        return r.L <= m.Monitor.L && r.T <= m.Monitor.T && r.R >= m.Monitor.R && r.B >= m.Monitor.B;
    }

    // The app's main window: the largest window that can be maximized. An app in its own
    // full-screen mode has no maximize button, so fall back to the largest other window.
    public static IntPtr FindMain(int[] pids)
    {
        IntPtr h = FindLargest(pids, true);
        return h != IntPtr.Zero ? h : FindLargest(pids, false);
    }

    static IntPtr FindLargest(int[] pids, bool needMaximize)
    {
        var wanted = new HashSet<uint>();
        foreach (int p in pids) wanted.Add((uint)p);
        IntPtr best = IntPtr.Zero;
        long bestArea = 0;
        EnumWindows(delegate (IntPtr h, IntPtr l)
        {
            uint pid;
            GetWindowThreadProcessId(h, out pid);
            if (!wanted.Contains(pid) || !IsWindowVisible(h) || GetWindowTextLength(h) == 0) return true;
            if (GetWindow(h, 4) != IntPtr.Zero) return true;            // belongs to another window
            if ((GetWindowLong(h, -20) & 0x080000A0) != 0) return true; // tool window, click-through or overlay
            if (needMaximize && (GetWindowLong(h, -16) & 0x10000) == 0) return true;
            if (!needMaximize && !IsIconic(h) && !FillsScreen(h)) return true;
            var p = new PLACEMENT();
            p.Length = Marshal.SizeOf(typeof(PLACEMENT));
            if (!GetWindowPlacement(h, ref p)) return true;
            long area = (long)(p.Normal.R - p.Normal.L) * (p.Normal.B - p.Normal.T);
            if (area > bestArea) { bestArea = area; best = h; }
            return true;
        }, IntPtr.Zero);
        return best;
    }

    public static void Maximize(IntPtr h) { ShowWindow(h, 3); }

    static void Send(ushort[] keys)
    {
        var list = new List<INPUT>();
        foreach (ushort k in keys) list.Add(Key(k, false));
        for (int i = keys.Length - 1; i >= 0; i--) list.Add(Key(keys[i], true));
        SendInput((uint)list.Count, list.ToArray(), Marshal.SizeOf(typeof(INPUT)));
    }

    static INPUT Key(ushort vk, bool up)
    {
        var i = new INPUT();
        i.Type = 1;
        i.Vk = vk;
        i.Scan = (ushort)MapVirtualKey(vk, 0);
        i.Flags = up ? 2u : 0u;
        return i;
    }

    // Wait until Shift, Ctrl, Alt and the Windows key are all released.
    public static bool KeysReleased(int ms)
    {
        int[] mods = { 0x10, 0x11, 0x12, 0x5B, 0x5C };
        for (int t = 0; t < ms; t += 50)
        {
            bool held = false;
            foreach (int m in mods) if ((GetAsyncKeyState(m) & 0x8000) != 0) held = true;
            if (!held) return true;
            Thread.Sleep(50);
        }
        return false;
    }

    public static bool Activate(IntPtr h)
    {
        if (IsIconic(h)) { ShowWindow(h, 9); Thread.Sleep(400); }
        for (int attempt = 0; attempt < 6; attempt++)
        {
            if (GetForegroundWindow() == h) return true;
            Send(new ushort[] { 0xE8 });    // unassigned key: lets this script change the active window
            uint ignored;
            uint me = GetCurrentThreadId();
            uint other = GetWindowThreadProcessId(GetForegroundWindow(), out ignored);
            bool attached = attempt > 1 && other != 0 && other != me && AttachThreadInput(me, other, true);
            BringWindowToTop(h);
            SetForegroundWindow(h);
            if (attached) AttachThreadInput(me, other, false);
            Thread.Sleep(350);
        }
        return GetForegroundWindow() == h;
    }

    // False while an app is in its own F11 full-screen mode.
    public static bool HasFrame(IntPtr h) { return (GetWindowLong(h, -16) & 0x10000) != 0; }

    public static void PressF11(IntPtr h) { if (GetForegroundWindow() == h) Send(new ushort[] { 0x7A }); }

    // Ctrl+Alt+Shift+X, only if the right window is in front.
    public static bool SendFullScreenKey(IntPtr h)
    {
        if (GetForegroundWindow() != h) return false;
        Send(new ushort[] { 0xA2, 0xA4, 0xA0, 0x58 });
        return true;
    }
}
'@

function Find-AppWindow($App) {
    $ids = @(Get-Process -Name $App.Process -ErrorAction SilentlyContinue | ForEach-Object { $_.Id })
    if ($ids.Count -eq 0) { return [IntPtr]::Zero }
    return [Win]::FindMain([int[]]$ids)
}

# Remembers which desktop was made for which window, for telling apart two apps on one desktop.
$StateFile = Join-Path $env:TEMP 'open-workspace-state.json'
$State = @{}
if (Test-Path $StateFile) {
    try { (Get-Content -Raw $StateFile | ConvertFrom-Json).PSObject.Properties | ForEach-Object { $State[$_.Name] = $_.Value } } catch { $State = @{} }
}

# The desktops MaximizeToVirtualDesktop is looking after right now. Their "[MVD] ..." names can outlive that.
$TrackerFile = Join-Path $env:LOCALAPPDATA 'MaximizeToVirtualDesktop\tracker.json'
function Get-TrackedDesktops {
    try { $list = Get-Content -Raw -LiteralPath $TrackerFile -ErrorAction Stop | ConvertFrom-Json } catch { return @() }
    return @($list | ForEach-Object { [string]$_.TempDesktopId })
}

# True if this window is on a desktop made for it.
function Test-OwnDesktop($App, [IntPtr]$Window) {
    $id = [Win]::DesktopOf($Window)
    if ($id -eq [Guid]::Empty) { return $false }
    if (@(Get-TrackedDesktops) -notcontains $id.ToString()) { return $false }
    foreach ($other in $Apps) {
        if ($other.Name -eq $App.Name) { continue }
        $w = Find-AppWindow $other
        if ($w -ne [IntPtr]::Zero -and [Win]::DesktopOf($w) -eq $id) {
            return ($State[$App.Name] -eq "$Window|$id")    # shared: only the app it was made for owns it
        }
    }
    return $true
}

function Wait-Until([scriptblock]$Check, [double]$Seconds) {
    $end = (Get-Date).AddSeconds($Seconds)
    while ((Get-Date) -lt $end) {
        if (& $Check) { return $true }
        Start-Sleep -Milliseconds 200
    }
    return $false
}

$problems = @()

# Only one run at a time.
$mutex = New-Object System.Threading.Mutex($false, 'Local\OpenWorkspaceScript')
if (-not $mutex.WaitOne(0)) { exit }

try {
    if (-not (Get-Process -Name MaximizeToVirtualDesktop -ErrorAction SilentlyContinue)) {
        $tool = Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages\Hanselman.MaximizeToVirtualDesktop*\MaximizeToVirtualDesktop.exe" -ErrorAction SilentlyContinue | Select-Object -First 1
        if (-not $tool) { throw 'MaximizeToVirtualDesktop is not installed.' }
        Start-Process $tool.FullName
        Start-Sleep -Seconds 3
    }

    # Start everything that is closed first, so the apps load at the same time.
    $opened = @{}
    foreach ($app in $Apps) {
        if ((Find-AppWindow $app) -eq [IntPtr]::Zero) {
            Start-Process explorer.exe "shell:AppsFolder\$($app.Id)"
            $opened[$app.Name] = $true
        }
    }

    [void][Win]::KeysReleased(5000)

    # Wait for all of them before moving any, or a late one opens on another app's new desktop.
    if ($opened.Count -gt 0) {
        [void](Wait-Until { -not ($Apps | Where-Object { (Find-AppWindow $_) -eq [IntPtr]::Zero }) } $OpenTimeout)
        Start-Sleep -Seconds 2    # a new app can swap its first window for the real one
    }

    foreach ($app in $Apps) {
        $window = Find-AppWindow $app
        if ($window -eq [IntPtr]::Zero) { $problems += "$($app.Name) did not open."; continue }

        if (Test-OwnDesktop $app $window) {
            # Still on its own desktop, but no longer filling it.
            if (-not [Win]::FillsScreen($window)) { [Win]::Maximize($window) }
            if (Wait-Until { [Win]::FillsScreen($window) } 3) { "$($app.Name): already on its own desktop" }
            else { $problems += "$($app.Name) could not be maximized." }
            continue
        }

        if (-not [Win]::Activate($window)) { $problems += "$($app.Name) could not be brought to the front."; continue }
        [void][Win]::KeysReleased(5000)
        # Leave the app's own F11 mode first. Leaving it later would send the window back to the first desktop.
        if (-not [Win]::HasFrame($window)) {
            [Win]::PressF11($window)
            [void](Wait-Until { [Win]::HasFrame($window) } 3)
            Start-Sleep -Milliseconds 400
        }
        $before = [Win]::DesktopOf($window)
        if (-not [Win]::SendFullScreenKey($window)) { $problems += "$($app.Name) lost focus, so it was skipped."; continue }

        if (Wait-Until { [Win]::DesktopOf($window) -ne $before -and [Win]::FillsScreen($window) } 8) {
            $State[$app.Name] = "$window|$([Win]::DesktopOf($window))"
            "$($app.Name): full screen on its own desktop"
            Start-Sleep -Milliseconds 700
        } else {
            $problems += "$($app.Name) did not go full screen."
        }
    }

    $State | ConvertTo-Json | Set-Content -Path $StateFile -Encoding UTF8

    $last = $Apps | Where-Object { $_.Name -eq $FinishOn } | Select-Object -First 1
    if ($last) {
        $window = Find-AppWindow $last
        if ($window -ne [IntPtr]::Zero) { [void][Win]::Activate($window) }
    }
}
catch { $problems += $_.Exception.Message }
finally { $mutex.ReleaseMutex() }

if ($problems.Count -gt 0) {
    $problems
    [void](New-Object -ComObject WScript.Shell).Popup(($problems -join "`n"), 15, 'Open workspace', 48)
    exit 1
}
