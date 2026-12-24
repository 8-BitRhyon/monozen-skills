// ==WindhawkMod==
// @id              desktop-slide-blur
// @name            Desktop Slide Blur
// @description     Motion blur for the desktop slide of Ctrl + Win + Left / Right
// @version         1.0
// @author          Claude, for this laptop
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -ladvapi32 -ldwmapi -lole32 -loleaut32 -lruntimeobject -luser32 -luuid
// @license         MIT
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Desktop Slide Blur

On a 60 Hz screen, a quick desktop slide moves hundreds of pixels in one frame.
The eye sees separate pictures. This mod fills the gaps with motion blur.

Windows draws the slide as usual, so the slide does not start later. The mod
makes one live picture of the two desktops, and puts copies of that picture on
top of the slide. The distance between the copies follows the speed of the
slide, and is zero when it stops.
Finger swipes do not change. The slide has no blur if:

- you press the shortcut again before the slide stops
- more than one screen is connected
- the copies are not ready in time
- a part of Windows that the mod needs is missing*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- strength: 60
  $name: Blur strength (%)
  $description: 10 to 150. 100 fills the full distance between two frames.
- durationMs: 280
  $name: Length of the slide (ms)
  $description: 150 to 5000. Use the same value as the mod that sets the length of the slide.
- copies: 8
  $name: Number of copies
  $description: 4 to 32. More copies look smoother and use more of the graphics chip.
*/
// ==/WindhawkModSettings==

#include <windhawk_utils.h>

#include <windows.h>
#include <dcomp.h>
#include <dwmapi.h>
#include <inspectable.h>
#include <roapi.h>
#include <shobjidl.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.Numerics.h>
#include <winrt/Windows.UI.Composition.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace wuc = winrt::Windows::UI::Composition;
using winrt::com_ptr;

static std::atomic<LONGLONG> g_begin{0};  // When Windows started the slide
static std::atomic<int> g_strength{60}, g_duration{280}, g_copies{8};

namespace blur {

constexpr wchar_t kClass[] = L"DesktopSlideBlur";
constexpr UINT kStart = WM_APP + 1, kQuit = WM_APP + 2;

using CreateSharedThumbnail_t = HRESULT(WINAPI*)(HWND, HWND, DWORD, DWM_THUMBNAIL_PROPERTIES*, void*, void**, HTHUMBNAIL*);
using QuerySourceSize_t = HRESULT(WINAPI*)(HWND, BOOL, SIZE*);
// A compositor that also accepts the live copies of dwmapi.dll. Windows has no public header for it.
struct IInteropCompositorFactory : ::IInspectable {
    virtual HRESULT STDMETHODCALLTYPE CreateInteropCompositor(::IUnknown* device, ::IUnknown* callback, REFIID id, void** compositor) = 0;
};
constexpr GUID kInteropCompositorFactory{0x22118adf, 0x23f1, 0x4801, {0xbc, 0xfa, 0x66, 0xcb, 0xf4, 0x8c, 0xc5, 0x1b}};
using CreateWindowInBand_t = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, LPVOID, DWORD);
using GetWindowBand_t = BOOL(WINAPI*)(HWND, DWORD*);

// One app window (or the wallpaper), with its position on its desktop.
struct Piece {
    HWND window;
    int x, y, width, height;
};

// Everything below is used only on the blur thread.
static CreateSharedThumbnail_t s_createThumbnail;
static QuerySourceSize_t s_sourceSize;
static com_ptr<IVirtualDesktopManager> s_desktops;
static HWND s_window;
static DWORD s_band;
static wuc::Compositor s_compositor{nullptr};
static wuc::ContainerVisual s_root{nullptr};
static com_ptr<IDCompositionDesktopDevice> s_device;  // The same object as the compositor
static com_ptr<IDCompositionTarget> s_target;
static std::vector<HTHUMBNAIL> s_shown;
static LONGLONG s_busyUntil;

// The curve of the slide: cubic Bezier (0.22, 1, 0.36, 1), an ease-out.
static double Ease(double t) {
    if (t <= 0) return 0;
    if (t >= 1) return 1;
    double low = 0, high = 1, u = t;
    for (int i = 0; i < 24; i++) {
        u = (low + high) / 2;
        const double x = 3 * .22 * u * (1 - u) * (1 - u) + 3 * .36 * u * u * (1 - u) + u * u * u;
        (x < t ? low : high) = u;
    }
    return 1 - (1 - u) * (1 - u) * (1 - u);
}

// The position of one copy: the position of the slide, plus its share of the distance that the slide moves in one 60 Hz frame.
static wuc::ScalarKeyFrameAnimation MakeOffset(double start, double distance, double share, double seconds, double elapsed) {
    const auto animation = s_compositor.CreateScalarKeyFrameAnimation();
    const auto linear = s_compositor.CreateLinearEasingFunction();
    const int steps = 60;
    for (int i = 0; i <= steps; i++) {
        const double t = elapsed + (seconds - elapsed) * i / steps, now = Ease(t / seconds);
        const double blur = i == steps ? 0 : share * (now - Ease((t - 1 / 60.0) / seconds));
        animation.InsertKeyFrame(static_cast<float>(i) / steps, static_cast<float>(start + distance * (now - blur)), linear);
    }
    animation.Duration(std::chrono::milliseconds(static_cast<int>((seconds - elapsed) * 1000)));
    return animation;
}

static void Clear() {
    if (s_root) s_root.Children().RemoveAll();
    for (HTHUMBNAIL thumbnail : s_shown) DwmUnregisterThumbnail(thumbnail);
    s_shown.clear();
    if (s_device) s_device->Commit();
}
// An error must never leave this mod: it would stop Explorer.
static void Hide() noexcept {
    KillTimer(s_window, 1);
    ShowWindow(s_window, SW_HIDE);
    try {
        Clear();
    } catch (...) {
        Wh_Log(L"error while hiding");
    }
}

static bool MakeWindow(DWORD band) {
    static const auto createInBand = reinterpret_cast<CreateWindowInBand_t>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "CreateWindowInBand"));
    const DWORD ex = WS_EX_NOREDIRECTIONBITMAP | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED;
    const HINSTANCE instance = reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(s_window, GWLP_HINSTANCE));
    HWND window = nullptr;
    if (band && createInBand) window = createInBand(ex, kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr, band);
    if (!window) window = CreateWindowExW(ex, kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!window) return false;
    SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
    com_ptr<IDCompositionTarget> target;
    if (FAILED(s_device->CreateTargetForHwnd(window, TRUE, target.put()))) {
        DestroyWindow(window);
        return false;
    }
    if (s_target) s_target.as<wuc::CompositionTarget>().Root(nullptr);  // The layers can belong to one window only.
    target.as<wuc::CompositionTarget>().Root(s_root);
    s_target = target;
    if (s_window) DestroyWindow(s_window);
    s_window = window;
    s_band = band;
    return true;
}

struct Search {
    GUID desktop[2];  // The one that leaves, the one that arrives
    RECT view;
    std::vector<Piece> pieces[2];  // From the top window to the bottom window
    bool covered[2];
};

static BOOL CALLBACK AddWindow(HWND window, LPARAM param) {
    auto& search = *reinterpret_cast<Search*>(param);
    if (search.covered[0] && search.covered[1]) return FALSE;
    GUID id{};
    int cloaked = 0;
    if (!IsWindowVisible(window) || IsIconic(window) || FAILED(s_desktops->GetWindowDesktopId(window, &id))) return TRUE;
    const int which = id == search.desktop[0] ? 0 : id == search.desktop[1] ? 1 : -1;
    if (which < 0 || search.covered[which]) return TRUE;
    DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    RECT frame{}, visible;
    SIZE size{};
    if ((cloaked & DWM_CLOAKED_APP) || FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) || FAILED(s_sourceSize(window, FALSE, &size)) || size.cx < 2 || size.cy < 2 ||
        !IntersectRect(&visible, &frame, &search.view)) return TRUE;
    search.pieces[which].push_back({window, static_cast<int>(frame.left - search.view.left), static_cast<int>(frame.top - search.view.top), static_cast<int>(size.cx), static_cast<int>(size.cy)});
    search.covered[which] = EqualRect(&visible, &search.view) && !(GetWindowLongW(window, GWL_EXSTYLE) & WS_EX_LAYERED);
    return TRUE;
}

// Finds the desktop on the screen now, and the one that it replaces.
static bool FindDesktops(int step, GUID (&desktop)[2]) {
    constexpr wchar_t key[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\VirtualDesktops";
    GUID all[64]{}, now{};
    DWORD size = sizeof(all), one = sizeof(now);
    if (RegGetValueW(HKEY_CURRENT_USER, key, L"VirtualDesktopIDs", RRF_RT_REG_BINARY, nullptr, all, &size) || RegGetValueW(HKEY_CURRENT_USER, key, L"CurrentVirtualDesktop", RRF_RT_REG_BINARY, nullptr, &now, &one)) return false;
    const int count = size / sizeof(GUID);
    const int to = static_cast<int>(std::find(all, all + count, now) - all), from = to - step;
    if (to >= count || from < 0 || from >= count) return false;
    desktop[0] = all[from];
    desktop[1] = all[to];
    return true;
}

// Makes the live picture of one desktop.
static wuc::ContainerVisual Draw(const std::vector<Piece>& pieces, int width, int height) {
    const auto desktop = s_compositor.CreateContainerVisual();
    desktop.Size({static_cast<float>(width), static_cast<float>(height)});
    desktop.Clip(s_compositor.CreateInsetClip());
    for (auto piece = pieces.rbegin(); piece != pieces.rend(); ++piece) {
        DWM_THUMBNAIL_PROPERTIES p{};
        p.dwFlags = DWM_TNP_RECTDESTINATION | DWM_TNP_RECTSOURCE | DWM_TNP_VISIBLE | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY;
        p.rcDestination = p.rcSource = {0, 0, piece->width, piece->height};
        p.opacity = 255;
        p.fVisible = TRUE;
        com_ptr<IDCompositionVisual2> copy;
        HTHUMBNAIL thumbnail = nullptr;
        const HRESULT hr = s_createThumbnail(s_window, piece->window, 2, &p, s_device.get(), copy.put_void(), &thumbnail);
        if (thumbnail) s_shown.push_back(thumbnail);
        winrt::check_hresult(hr);
        const auto visual = copy.as<wuc::Visual>();
        visual.Offset({static_cast<float>(piece->x), static_cast<float>(piece->y), 0});
        desktop.Children().InsertAtTop(visual);
    }
    return desktop;
}
static void Start(HWND slide, int step) {
    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    const int duration = g_duration;
    const double seconds = duration / 1000.0;
    const LONGLONG begin = g_begin;
    const bool busy = now.QuadPart < s_busyUntil;
    s_busyUntil = begin + static_cast<LONGLONG>((seconds + 0.05) * frequency.QuadPart);
    Hide();
    MONITORINFO monitor{sizeof(monitor)};
    Search search{};
    if (busy || std::abs(step) != 1 || GetSystemMetrics(SM_CMONITORS) != 1 || !GetMonitorInfoW(MonitorFromWindow(slide, MONITOR_DEFAULTTOPRIMARY), &monitor) || !FindDesktops(step, search.desktop)) {
        Wh_Log(L"no blur: busy %d, step %d", busy, step);
        return;
    }
    search.view = monitor.rcWork;  // The dock stays sharp.
    EnumWindows(AddWindow, reinterpret_cast<LPARAM>(&search));

    const int width = search.view.right - search.view.left, height = search.view.bottom - search.view.top;
    const HWND wallpaper = FindWindowW(L"Progman", nullptr);
    SIZE size{};
    RECT place{};
    if (!wallpaper || FAILED(s_sourceSize(wallpaper, FALSE, &size)) || !GetWindowRect(wallpaper, &place)) return;
    const Piece back{wallpaper, static_cast<int>(place.left - search.view.left), static_cast<int>(place.top - search.view.top), static_cast<int>(size.cx), static_cast<int>(size.cy)};
    for (auto& pieces : search.pieces) pieces.push_back(back);

    // One picture with the two desktops side by side, in the same order as on the slide.
    const int arrives = step > 0 ? width : 0;
    const auto strip = s_compositor.CreateContainerVisual();
    strip.Size({width * 2.0f, static_cast<float>(height)});
    for (int i = 0; i < 2; i++) {
        const auto desktop = Draw(search.pieces[i], width, height);
        desktop.Offset({static_cast<float>(i ? arrives : width - arrives), 0, 0});
        strip.Children().InsertAtTop(desktop);
    }
    const auto picture = s_compositor.CreateVisualSurface();
    picture.SourceVisual(strip);
    picture.SourceSize(strip.Size());
    const auto brush = s_compositor.CreateSurfaceBrush(picture);
    brush.Stretch(wuc::CompositionStretch::None);

    // Both slides start with a new frame of the screen. Count the frames between them.
    DWM_TIMING_INFO timing{sizeof(timing)};
    QueryPerformanceCounter(&now);
    const double late = (now.QuadPart - begin) * 1000.0 / frequency.QuadPart;
    if (late > 60 || FAILED(DwmGetCompositionTimingInfo(nullptr, &timing)) || !timing.qpcRefreshPeriod) {
        Wh_Log(L"no blur: ready after %.1f ms", late);
        Clear();
        return;
    }
    const double period = static_cast<double>(timing.qpcRefreshPeriod);
    auto frame = [&](LONGLONG time) { return std::ceil((time - static_cast<LONGLONG>(timing.qpcVBlank)) / period); };
    const double elapsed = (frame(now.QuadPart + frequency.QuadPart / 1000) - frame(begin)) * period / frequency.QuadPart;

    // Copy 0 is solid and hides the slide below it. The others are spread evenly around it.
    const int count = g_copies;
    for (int i = 0; i <= count; i++) {
        const double share = (i + 1) / 2 * (i % 2 ? 1.0 : -1.0) / count * g_strength / 100.0;
        const auto copy = s_compositor.CreateSpriteVisual();
        copy.Size(strip.Size());
        copy.Brush(brush);
        copy.Opacity(1.0f / (i + 1));  // Every copy counts the same in the result.
        copy.StartAnimation(L"Offset.X", MakeOffset(arrives - width, -step * width, share, seconds, elapsed));
        s_root.Children().InsertAtTop(copy);
    }
    s_device->Commit();
    SetWindowPos(s_window, HWND_TOPMOST, search.view.left, search.view.top, width, height, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(s_window, 1, static_cast<UINT>(std::max(10.0, duration + 40 - late)), nullptr);
    QueryPerformanceCounter(&now);
    Wh_Log(L"blur on: %d copies, %d windows, %dx%d, band %lu, %.1f ms (%.0f ms of the slide) after the start", count, static_cast<int>(s_shown.size()), width, height, s_band, (now.QuadPart - begin) * 1000.0 / frequency.QuadPart, elapsed * 1000);
}
static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM w, LPARAM l) {
    switch (message) {
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_TIMER: Hide(); return 0;
    }
    return DefWindowProcW(window, message, w, l);
}

static bool Prepare(HINSTANCE instance) {
    const HMODULE dwm = GetModuleHandleW(L"dwmapi.dll");
    if (!dwm) return false;
    s_createThumbnail = reinterpret_cast<CreateSharedThumbnail_t>(GetProcAddress(dwm, MAKEINTRESOURCEA(147)));
    s_sourceSize = reinterpret_cast<QuerySourceSize_t>(GetProcAddress(dwm, MAKEINTRESOURCEA(162)));
    if (!s_createThumbnail || !s_sourceSize) return false;
    // These two functions have no name, only a number. Make sure that the numbers did not move in this Windows build.
    if (const HWND dock = FindWindowW(L"Shell_TrayWnd", nullptr)) {
        RECT r{};
        SIZE s{};
        if (!GetWindowRect(dock, &r) || FAILED(s_sourceSize(dock, FALSE, &s)) || std::abs(s.cx - (r.right - r.left)) > 8 || std::abs(s.cy - (r.bottom - r.top)) > 8) return false;
    }
    if (FAILED(CoCreateInstance(CLSID_VirtualDesktopManager, nullptr, CLSCTX_ALL, __uuidof(IVirtualDesktopManager), s_desktops.put_void()))) return false;
    WNDCLASSEXW c{sizeof(c)};
    c.lpfnWndProc = Proc;
    c.hInstance = instance;
    c.lpszClassName = kClass;
    RegisterClassExW(&c);
    s_window = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, instance, nullptr);
    if (!s_window) return false;
    // Not get_activation_factory: it keeps the factory after this thread closes COM.
    const winrt::hstring name = L"Windows.UI.Composition.Compositor";
    com_ptr<IInteropCompositorFactory> interop;
    const winrt::guid id = winrt::guid_of<wuc::Compositor>();
    winrt::check_hresult(RoGetActivationFactory(static_cast<HSTRING>(winrt::get_abi(name)), kInteropCompositorFactory, interop.put_void()));
    winrt::check_hresult(interop->CreateInteropCompositor(nullptr, nullptr, reinterpret_cast<const GUID&>(id), winrt::put_abi(s_compositor)));
    winrt::check_hresult(reinterpret_cast<::IUnknown*>(winrt::get_abi(s_compositor))->QueryInterface(__uuidof(IDCompositionDesktopDevice), s_device.put_void()));
    s_root = s_compositor.CreateContainerVisual();
    return MakeWindow(0);
}

static std::atomic<DWORD> g_thread{0};

static DWORD WINAPI Run(void* instance) {
    MSG m;
    PeekMessageW(&m, nullptr, 0, 0, PM_NOREMOVE);
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    bool ready = false;
    try {
        ready = Prepare(static_cast<HINSTANCE>(instance));
    } catch (...) {
        Wh_Log(L"error 0x%08X", static_cast<unsigned>(winrt::to_hresult().value));
    }
    Wh_Log(L"blur %ls", ready ? L"ready" : L"not available on this build");
    if (ready) g_thread = GetCurrentThreadId();
    static const auto bandOf = reinterpret_cast<GetWindowBand_t>(GetProcAddress(GetModuleHandleW(L"user32.dll"), "GetWindowBand"));
    while (ready && GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == kQuit) break;
        if (m.message == kStart) {
            const HWND slide = reinterpret_cast<HWND>(m.wParam);
            DWORD band = 0;
            if (bandOf) bandOf(slide, &band);
            try {
                if (band == s_band || MakeWindow(band)) Start(slide, static_cast<int>(m.lParam));
            } catch (...) {
                Wh_Log(L"no blur: error 0x%08X", static_cast<unsigned>(winrt::to_hresult().value));
                Hide();
            }
            continue;
        }
        DispatchMessageW(&m);
    }
    g_thread = 0;
    if (s_window) Hide();
    try {
        if (s_target) s_target.as<wuc::CompositionTarget>().Root(nullptr);
        if (s_device) s_device->Commit();
    } catch (...) {
        Wh_Log(L"error while closing");
    }
    s_target = nullptr;
    s_desktops = nullptr;
    s_root = nullptr;
    s_device = nullptr;
    s_compositor = nullptr;
    if (s_window) DestroyWindow(s_window);
    s_window = nullptr;
    UnregisterClassW(kClass, static_cast<HINSTANCE>(instance));
    CoUninitialize();
    return 0;
}

}  // namespace blur

static HANDLE g_worker;

using HotkeyCommit_t = HRESULT (*)(void*, void*, float);
static HotkeyCommit_t HotkeyCommit_Original;

// Windows calls this when the slide of the keyboard shortcut starts to move.
static HRESULT HotkeyCommit_Hook(void* self, void* animator, float target) {
    const HRESULT hr = HotkeyCommit_Original(self, animator, target);
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    g_begin = now.QuadPart;
    const DWORD thread = blur::g_thread;
    BOOL animate = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0);
    if (FAILED(hr) || !thread || !animate) return hr;
    for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"VirtualDesktopHotkeySwitcher", nullptr));) {
        DWORD process = 0;
        int cloaked = 0;
        GetWindowThreadProcessId(w, &process);
        DwmGetWindowAttribute(w, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
        if (process == GetCurrentProcessId() && IsWindowVisible(w) && !cloaked) {
            PostThreadMessageW(thread, blur::kStart, reinterpret_cast<WPARAM>(w), std::lround(-target));
            break;
        }
    }
    return hr;
}

static void LoadSettings() {
    g_strength = std::clamp(Wh_GetIntSetting(L"strength"), 10, 150);
    g_duration = std::clamp(Wh_GetIntSetting(L"durationMs"), 150, 5000);
    g_copies = std::clamp(Wh_GetIntSetting(L"copies"), 4, 32);
}

BOOL Wh_ModInit() {
    LoadSettings();
    const HMODULE shell = LoadLibraryExW(L"twinui.pcshell.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!shell) return FALSE;
    // twinui.pcshell.dll
    WindhawkUtils::SYMBOL_HOOK hooks[] = {
        {{L"public: long __cdecl VirtualDesktopHotKeyWindow::Commit(struct IVirtualDesktopSwitchAnimator2 *,float)"}, &HotkeyCommit_Original, HotkeyCommit_Hook},
    };
    return WindhawkUtils::HookSymbols(shell, hooks, ARRAYSIZE(hooks));
}

void Wh_ModAfterInit() {
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&blur::Run), &self);
    g_worker = CreateThread(nullptr, 0, blur::Run, self, 0, nullptr);
}

void Wh_ModUninit() {
    if (!g_worker) return;
    // The thread can still be starting, so ask until it stops.
    while (WaitForSingleObject(g_worker, 50) == WAIT_TIMEOUT)
        if (const DWORD thread = blur::g_thread) PostThreadMessageW(thread, blur::kQuit, 0, 0);
    CloseHandle(g_worker);
}

void Wh_ModSettingsChanged() { LoadSettings(); }
