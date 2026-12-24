// ==WindhawkMod==
// @id              start-icon-tiles
// @name            Start Icon Tiles
// @description     Start menu app icons in the same style as Dock Icon Tiles, with the names as quick tooltips instead of text.
// @version         1.2
// @author          Claude, for this laptop
// @include         StartMenuExperienceHost.exe
// @architecture    x86-64
// @compilerOptions -lole32 -loleaut32 -lruntimeobject -luser32
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Start Icon Tiles

The app icons in the Start menu get the same dark rounded tile and soft white
symbol as the dock. The names under them are hidden and shown as a tooltip: the
first one waits a moment, and while you keep moving from icon to icon the next
ones appear at once. Only what the menu shows is changed: no app and no file is
touched. Turning the mod off puts everything back.
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- style: tile
  $name: Style
  $options:
  - tile: Rounded tile with a white symbol
  - plain: White symbol only
- symbolColor: "#F0F0F0"
  $name: Symbol color
- tileTop: "#343437"
  $name: Tile color at the top
- tileBottom: "#1B1B1D"
  $name: Tile color at the bottom
- symbolSize: 62
  $name: Symbol size
  $description: In percent of the tile, from 30 to 90
- hideNames: true
  $name: Hide the names
  $description: Shows them as tooltips instead. The list view, where the name is next to the icon, keeps its names.
- iconSize: 44
  $name: Icon size without a name
  $description: From 32 to 56
- tipDelay: 400
  $name: Wait before the first tooltip
  $description: In milliseconds
- tipMemory: 350
  $name: How long the next tooltip still appears at once
  $description: In milliseconds, after leaving an icon
- report: false
  $name: Write a report
  $description: For finding problems. Lists the pictures it finds in start-icons.txt in the Start menu's own temporary folder.
*/
// ==/WindhawkModSettings==

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#undef GetCurrentTime
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Text.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.Primitives.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Data.h>
#include <winrt/Windows.UI.Xaml.Input.h>
#include <winrt/Windows.UI.Xaml.Media.Animation.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.h>

namespace wf = winrt::Windows::Foundation;
namespace wux = winrt::Windows::UI::Xaml;
namespace wuxc = winrt::Windows::UI::Xaml::Controls;
namespace wuxp = winrt::Windows::UI::Xaml::Controls::Primitives;
namespace wuxi = winrt::Windows::UI::Xaml::Input;
namespace wuxm = winrt::Windows::UI::Xaml::Media;
namespace wuxa = winrt::Windows::UI::Xaml::Media::Animation;
namespace wuxmi = winrt::Windows::UI::Xaml::Media::Imaging;

// ---------------------------------------------------------------------------
// Drawing (from dock-icon-tiles.wh.cpp; this copy can also draw larger than the original icon)
// ---------------------------------------------------------------------------

struct Style {
    bool tile = true;
    float symbol[3] = {240, 240, 240};  // BGR
    float top[3] = {55, 52, 52};
    float bottom[3] = {29, 27, 27};
    float size = 0.62f;
};


static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// How much of a pixel is inside a rounded square with macOS-like continuous corners
static float TileCoverage(int x, int y, int n, float inset) {
    const float c = n / 2.0f, r = c - inset;
    int in = 0;
    for (int sy = 0; sy < 4; sy++)
        for (int sx = 0; sx < 4; sx++) {
            const float u = fabsf(x + (sx + 0.5f) / 4 - c) / r, v = fabsf(y + (sy + 0.5f) / 4 - c) / r;
            const float u2 = u * u, v2 = v * v;
            if (u2 * u2 * u + v2 * v2 * v <= 1) in++;
        }
    return in / 16.0f;
}

// p: n*n pixels, BGRA with straight alpha, top row first. Gives m*m pixels back, or nothing for an empty icon.
static std::vector<BYTE> PaintIcon(const BYTE* p, int n, int m, const Style& st) {
    const int count = n * n;
    auto lum = [](const BYTE* q) { return q[2] * 0.299f + q[1] * 0.587f + q[0] * 0.114f; };

    int x0 = n, y0 = n, x1 = -1, y1 = -1;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (p[(y * n + x) * 4 + 3] > 24) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    if (x1 < 0) return {};
    const int bw = x1 - x0 + 1, bh = y1 - y0 + 1;

    // Does the app bring its own tile? Then a ring just inside its edge is solid and one color.
    bool ownTile = false;
    float bg[3] = {};
    const int ix = std::max(1, bw * 8 / 100), iy = std::max(1, bh * 8 / 100);
    if (bw * 10 > bh * 9 && bh * 10 > bw * 9) {
        int hist[3][256] = {}, ring = 0, area = 0;
        auto inRing = [&](int x, int y) {
            const int l = x - x0, r = x1 - x, t = y - y0, b = y1 - y;
            return l >= ix && r >= ix && t >= iy && b >= iy && (l < 2 * ix || r < 2 * ix || t < 2 * iy || b < 2 * iy);
        };
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                if (!inRing(x, y)) continue;
                area++;
                const BYTE* q = p + (y * n + x) * 4;
                if (q[3] <= 200) continue;
                ring++;
                for (int c = 0; c < 3; c++) hist[c][q[c]]++;
            }
        if (ring > 12 && ring * 10 > area * 8) {
            for (int c = 0; c < 3; c++)
                for (int i = 0, m = 0; i < 256; i++) { m += hist[c][i]; if (m * 2 >= ring) { bg[c] = (float)i; break; } }
            int close = 0;
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++) {
                    const BYTE* q = p + (y * n + x) * 4;
                    if (!inRing(x, y) || q[3] <= 200) continue;
                    const float a = q[0] - bg[0], b = q[1] - bg[1], d = q[2] - bg[2];
                    if (sqrtf(a * a + b * b + d * d) < 40) close++;
                }
            ownTile = close * 10 > ring * 7;
        }
    }

    // The symbol: shade (0..1) and alpha (0..1) for every pixel
    std::vector<float> shade(count), alpha(count);
    if (ownTile) {
        float found = 0;
        for (int y = y0 + iy; y <= y1 - iy; y++)
            for (int x = x0 + ix; x <= x1 - ix; x++) {
                const BYTE* q = p + (y * n + x) * 4;
                const float a = q[0] - bg[0], b = q[1] - bg[1], d = q[2] - bg[2];
                // stay clear of the tile's own rounded corners and outline
                const float u = fabsf((x - x0 + 0.5f) / bw * 2 - 1) / 0.84f, v = fabsf((y - y0 + 0.5f) / bh * 2 - 1) / 0.84f;
                if (u * u * u * u + v * v * v * v > 1) continue;
                alpha[y * n + x] = Clamp01((sqrtf(a * a + b * b + d * d) - 24) / 90) * q[3] / 255;
                shade[y * n + x] = 0.97f;
                found += alpha[y * n + x];
            }
        if (found < bw * bh * 0.03f) ownTile = false;  // nothing on it: the shape itself is the symbol
    }
    if (!ownTile) {
        int hist[256] = {}, total = 0;
        for (int i = 0; i < count; i++)
            if (p[i * 4 + 3] > 128) { hist[(int)lum(p + i * 4)]++; total++; }
        int lo = 0, hi = 255;
        for (int i = 0, a = 0; i < 256; i++) { a += hist[i]; if (a * 40 >= total) { lo = i; break; } }
        for (int i = 255, a = 0; i >= 0; i--) { a += hist[i]; if (a * 40 >= total) { hi = i; break; } }
        // Low-contrast icons stay light and calm, and all icons end up about equally bright
        const float range = std::max(110.0f, (float)(hi - lo));
        float sum = 0, weight = 0;
        for (int i = 0; i < count; i++) {
            alpha[i] = p[i * 4 + 3] / 255.0f;
            shade[i] = Clamp01(1 - (hi - lum(p + i * 4)) / range);
            sum += alpha[i] * shade[i];
            weight += alpha[i];
        }
        const float mean = std::clamp(sum / std::max(weight, 0.001f), 0.05f, 0.98f);
        const float gamma = std::clamp(logf(0.82f) / logf(mean), 0.35f, 1.0f);
        for (int i = 0; i < count; i++) shade[i] = 0.34f + 0.63f * powf(shade[i], gamma);
    }

    // What the symbol really covers, so every app's symbol ends up the same size
    int gx0 = n, gy0 = n, gx1 = -1, gy1 = -1;
    float ink = 0;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            const float a = alpha[y * n + x];
            if (a <= 0.2f) continue;
            ink += a;
            gx0 = std::min(gx0, x); gx1 = std::max(gx1, x);
            gy0 = std::min(gy0, y); gy1 = std::max(gy1, y);
        }
    if (gx1 < 0) return {};
    const float gw = (float)(gx1 - gx0 + 1), gh = (float)(gy1 - gy0 + 1);
    float target = st.tile ? st.size : std::min(1.0f, st.size + 0.26f);
    if (ink > gw * gh * 0.72f && std::min(gw, gh) > std::max(gw, gh) * 0.8f) target *= 0.92f;  // full, square shapes look bigger
    const float scale = std::max(gw, gh) / (m * target);  // source pixels per drawn pixel
    const float cx = (gx0 + gx1 + 1) / 2.0f, cy = (gy0 + gy1 + 1) / 2.0f;

    // Smooth reading of the source, weighted by alpha
    auto sample = [&](float fx, float fy, float& s, float& a) {
        fx -= 0.5f; fy -= 0.5f;
        const int ax = (int)floorf(fx), ay = (int)floorf(fy);
        const float tx = fx - ax, ty = fy - ay;
        s = a = 0;
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 2; i++) {
                const int x = ax + i, y = ay + j;
                if (x < 0 || y < 0 || x >= n || y >= n) continue;
                const float w = (i ? tx : 1 - tx) * (j ? ty : 1 - ty), al = alpha[y * n + x];
                a += w * al;
                s += w * al * shade[y * n + x];
            }
    };

    std::vector<BYTE> out((size_t)m * m * 4);
    const float line = std::max(1.0f, m / 40.0f);
    for (int y = 0; y < m; y++)
        for (int x = 0; x < m; x++) {
            float s = 0, a = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) {
                    float ss, sa;
                    sample(cx + (x + (i + 0.5f) / 4 - m / 2.0f) * scale, cy + (y + (j + 0.5f) / 4 - m / 2.0f) * scale, ss, sa);
                    s += ss / 16;
                    a += sa / 16;
                }
            const float sh = a > 0.001f ? s / a : 0;
            BYTE* q = out.data() + (y * m + x) * 4;
            if (!st.tile) {
                for (int c = 0; c < 3; c++) q[c] = (BYTE)(st.symbol[c] * sh + 0.5f);
                q[3] = (BYTE)(Clamp01(a) * 255 + 0.5f);
                continue;
            }
            const float cover = TileCoverage(x, y, m, 0);
            if (cover <= 0) continue;
            const float down = (y + 0.5f) / m;
            const float edge = (cover - TileCoverage(x, y, m, line)) / cover * (0.22f - 0.13f * down);
            for (int c = 0; c < 3; c++) {
                float v = st.top[c] + (st.bottom[c] - st.top[c]) * down;
                v += (255 - v) * edge;
                v += (st.symbol[c] * sh - v) * Clamp01(a);
                q[c] = (BYTE)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
            }
            q[3] = (BYTE)(cover * 255 + 0.5f);
        }
    return out;
}

// ---------------------------------------------------------------------------
// Settings and report
// ---------------------------------------------------------------------------

struct Setup {
    Style style;
    bool hideNames = true;
    int iconSize = 44, tipDelay = 400, tipMemory = 350;
};

static Setup g_setup;  // Start's own thread only, after the start
static std::atomic<bool> g_report{false};

static void ReadColor(PCWSTR name, float* bgr) {
    PCWSTR s = Wh_GetStringSetting(name);
    PCWSTR d = s;
    while (*d == L'#' || *d == L' ') d++;
    wchar_t* end = nullptr;
    const unsigned long v = wcstoul(d, &end, 16);
    if (end - d == 6) {
        bgr[0] = (float)(v & 255);
        bgr[1] = (float)((v >> 8) & 255);
        bgr[2] = (float)((v >> 16) & 255);
    }
    Wh_FreeStringSetting(s);
}

static Setup LoadSettings() {
    Setup su;
    PCWSTR s = Wh_GetStringSetting(L"style");
    su.style.tile = wcscmp(s, L"plain") != 0;
    Wh_FreeStringSetting(s);
    ReadColor(L"symbolColor", su.style.symbol);
    ReadColor(L"tileTop", su.style.top);
    ReadColor(L"tileBottom", su.style.bottom);
    su.style.size = std::clamp(Wh_GetIntSetting(L"symbolSize"), 30, 90) / 100.0f;
    su.hideNames = Wh_GetIntSetting(L"hideNames") != 0;
    su.iconSize = std::clamp(Wh_GetIntSetting(L"iconSize"), 32, 56);
    su.tipDelay = std::clamp(Wh_GetIntSetting(L"tipDelay"), 0, 3000);
    su.tipMemory = std::clamp(Wh_GetIntSetting(L"tipMemory"), 0, 3000);
    g_report = Wh_GetIntSetting(L"report") != 0;
    return su;
}

static void Report(const std::wstring& line) {
    Wh_Log(L"%s", line.c_str());
    if (!g_report) return;
    wchar_t dir[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, dir)) return;
    const HANDLE f = CreateFileW((std::wstring(dir) + L"start-icons.txt").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char head[32];
    snprintf(head, sizeof(head), "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
    const std::string text = head + winrt::to_string(line) + "\r\n";
    DWORD done;
    WriteFile(f, text.data(), (DWORD)text.size(), &done, nullptr);
    CloseHandle(f);
}

// ---------------------------------------------------------------------------
// Everything from here to "Getting onto Start's own thread" runs on Start's own thread.
// Every property that is changed is remembered, so it can be put back.
// ---------------------------------------------------------------------------

enum class Prop { Width, Height, Visible, Tip, Margin, Vertical, Horizontal, RowSpan };

static wux::DependencyProperty Property(Prop p) {
    switch (p) {
        case Prop::Width: return wux::FrameworkElement::WidthProperty();
        case Prop::Height: return wux::FrameworkElement::HeightProperty();
        case Prop::Visible: return wux::UIElement::VisibilityProperty();
        case Prop::Tip: return wuxc::ToolTipService::ToolTipProperty();
        case Prop::Margin: return wux::FrameworkElement::MarginProperty();
        case Prop::Vertical: return wux::FrameworkElement::VerticalAlignmentProperty();
        case Prop::Horizontal: return wux::FrameworkElement::HorizontalAlignmentProperty();
        default: return wuxc::Grid::RowSpanProperty();
    }
}

struct Change {
    winrt::weak_ref<wux::DependencyObject> object;
    wf::IInspectable before{nullptr};
};
[[clang::no_destroy]] static std::map<std::pair<void*, Prop>, Change> g_changes;

static void* Key(const wf::IInspectable& o) { return winrt::get_abi(o.as<wf::IUnknown>()); }

// renew: Start gave it a new value since the last time, so that is the one to put back
static void Set(const wux::DependencyObject& o, Prop p, const wf::IInspectable& value, bool renew = false) {
    Change& c = g_changes[{Key(o), p}];
    if (renew || c.object.get() != o) {
        c.object = o;
        c.before = o.ReadLocalValue(Property(p));
    }
    o.SetValue(Property(p), value);
}

static void PutBack() {
    for (const auto& [key, c] : g_changes) {
        try {
            const auto o = c.object.get();
            if (!o) continue;
            if (c.before == wux::DependencyProperty::UnsetValue()) o.ClearValue(Property(key.second));
            else o.SetValue(Property(key.second), c.before);
        } catch (...) {
        }
    }
    g_changes.clear();
}

static bool IsEnlarged(const wuxc::Image& image) {
    const auto it = g_changes.find({Key(image), Prop::Width});
    return it != g_changes.end() && it->second.object.get() == image;
}

// ---------------------------------------------------------------------------
// The app pictures in the menu
// ---------------------------------------------------------------------------

struct Picture {
    winrt::weak_ref<wuxc::Image> image;
    int64_t sourceToken = 0;
    winrt::event_token openedToken{};
    wuxm::ImageSource original{nullptr};  // what Start showed
    wuxm::ImageSource painted{nullptr};   // what is shown instead
    bool busy = false;
    int empty = 0;
    std::vector<BYTE> pixels;  // what was painted, to bring it back when Windows loses it
    int size = 0;
};

[[clang::no_destroy]] static std::map<void*, std::shared_ptr<Picture>> g_pictures;
[[clang::no_destroy]] static winrt::weak_ref<wux::FrameworkElement> g_root;
static HWND g_window = nullptr;
static winrt::event_token g_layoutToken{};
static UINT_PTR g_timer = 0;
static std::atomic<int> g_pending{0};
static std::atomic<bool> g_stopping{false};

static void Update(const std::shared_ptr<Picture>& pic);
static void Schedule(UINT ms);

// Right after sleep or a graphics reset an icon often cannot be read yet, and the menu may not change again to trigger a new look
static void Retry(Picture& pic) {
    if (++pic.empty < 20) Schedule(100 + 100 * pic.empty);
}

static wuxmi::WriteableBitmap MakeBitmap(const Picture& pic) {
    wuxmi::WriteableBitmap b(pic.size, pic.size);
    memcpy(b.PixelBuffer().data(), pic.pixels.data(), pic.pixels.size());
    b.Invalidate();
    return b;
}

static winrt::fire_and_forget Paint(std::shared_ptr<Picture> pic, wuxc::Image image, wuxm::ImageSource source) {
    pic->busy = true;
    g_pending++;
    bool again = false;
    try {
        wuxmi::RenderTargetBitmap shot;
        co_await shot.RenderAsync(image);
        const int w = shot.PixelWidth(), h = shot.PixelHeight(), n = std::max(w, h);
        const int m = IsEnlarged(image) ? std::clamp((int)lround(g_setup.iconSize * GetDpiForWindow(g_window) / 96.0), 16, 256) : n;
        if (abs(n - m) > 1) {  // Windows still had the old size, so this one is cut off: read it again
            Retry(*pic);
        } else if (!g_stopping && image.Source() == source && n >= 16 && n <= 256 && std::min(w, h) >= n - 2) {
            const auto pixels = co_await shot.GetPixelsAsync();
            if (!g_stopping && image.Source() == source && pixels.Length() >= (uint32_t)(w * h * 4)) {
                std::vector<BYTE> px((size_t)n * n * 4);
                for (int y = 0; y < h; y++)
                    for (int x = 0; x < w; x++) {
                        const BYTE* q = pixels.data() + (y * w + x) * 4;
                        BYTE* o = &px[(y * n + x) * 4];
                        const int a = q[3];
                        if (!a) continue;
                        for (int c = 0; c < 3; c++) o[c] = (BYTE)std::min(255, (q[c] * 255 + a / 2) / a);
                        o[3] = (BYTE)a;
                    }
                Style st = g_setup.style;
                if (image.ActualWidth() < 24) st.size = std::max(st.size, 0.76f);  // the tiny ones in a group need a bigger symbol to be readable
                const std::vector<BYTE> out = PaintIcon(px.data(), n, m, st);
                if (g_report && IsEnlarged(image)) Report(L"painted " + std::to_wstring(n) + L" -> " + std::to_wstring(m));
                if (!out.empty()) {
                    pic->size = m;
                    pic->pixels.resize(out.size());
                    BYTE* to = pic->pixels.data();
                    for (int i = 0; i < m * m; i++) {
                        const int a = out[i * 4 + 3];
                        for (int c = 0; c < 3; c++) to[i * 4 + c] = (BYTE)((out[i * 4 + c] * a + 127) / 255);
                        to[i * 4 + 3] = (BYTE)a;
                    }
                    const auto result = MakeBitmap(*pic);
                    pic->original = source;
                    pic->painted = result;
                    pic->empty = 0;
                    image.Source(result);
                } else {
                    Retry(*pic);  // not loaded yet
                }
            }
        }
        again = !g_stopping && image.Source() != source && image.Source() != pic->painted;
    } catch (...) {
        Retry(*pic);
        Report(L"not painted, error " + std::to_wstring((unsigned)winrt::to_hresult()));
    }
    pic->busy = false;
    if (again) Update(pic);
    g_pending--;
}

static void Update(const std::shared_ptr<Picture>& pic) {
    if (g_stopping || pic->busy) return;
    const auto image = pic->image.get();
    if (!image) return;
    const auto source = image.Source();
    if (!source || source == pic->painted || image.ActualWidth() < 16) return;
    // Still growing: its picture would be cut off. The next look at the menu paints it.
    if (IsEnlarged(image) && fabs(image.ActualWidth() - g_setup.iconSize) > 0.5) return Schedule(40);
    Paint(pic, image, source);
}

// Windows drops pictures from the graphics memory when the PC sleeps or the graphics restart. Those would stay blank.
static UINT_PTR g_renewTimer = 0;
static winrt::event_token g_lostToken{};
static ULONGLONG g_hiddenSince = 0;

static void CALLBACK OnRenew(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    g_renewTimer = 0;
    if (g_stopping) return;
    int count = 0;
    for (const auto& [key, pic] : g_pictures) {
        try {
            const auto image = pic->image.get();
            if (!image || !pic->painted || image.Source() != pic->painted) continue;
            pic->painted = MakeBitmap(*pic);
            image.Source(pic->painted);
            count++;
        } catch (...) {
        }
    }
    Report(L"renewed " + std::to_wstring(count));
    Schedule(40);
}

static void Renew() {
    if (!g_renewTimer && !g_stopping) g_renewTimer = SetTimer(nullptr, 0, 300, OnRenew);
}

// Only app icons: they sit in one of Start's app tiles. The rest (search, your picture, the phone pane) stays as it is.
static bool IsAppIcon(const wuxc::Image& image) {
    const double w = image.ActualWidth(), h = image.ActualHeight();
    bool app = false, other = false;
    wux::DependencyObject at = image;
    for (int i = 0; i < 14 && at; i++) {
        const std::wstring cls(winrt::get_class_name(at));
        std::wstring name;
        if (const auto fe = at.try_as<wux::FrameworkElement>()) name = fe.Name();
        if (name == L"LogoContainer" || name == L"LogoBackgroundPlate" || name == L"AllAppsItemLogo" || name == L"AllAppsTileLogo" || name == L"FolderPlate" ||
            cls == L"StartMenu.PinnedListTile" || cls == L"StartMenu.CategoryControl")
            app = true;
        if (name.rfind(L"SearchIcon", 0) == 0 || cls.find(L"Companion") != std::wstring::npos || cls.rfind(L"AdaptiveCards", 0) == 0) other = true;
        at = wuxm::VisualTreeHelper::GetParent(at);
    }
    return app && !other && w >= 16 && w <= 96 && fabs(w - h) <= 1;
}

static void Track(const wuxc::Image& image) {
    void* key = Key(image);
    const auto it = g_pictures.find(key);
    if (it != g_pictures.end() && it->second->image.get() == image) {
        if (it->second->empty < 20) Update(it->second);
        return;
    }
    if (image.ActualWidth() < 1 || !image.Source()) return;  // seen again once it is laid out
    const auto pic = std::make_shared<Picture>();
    pic->image = image;
    g_pictures[key] = pic;
    if (!IsAppIcon(image) || image.GetBindingExpression(wuxc::Image::SourceProperty())) {
        pic->busy = true;  // remembered only so that it is not checked again
        return;
    }
    const std::weak_ptr<Picture> weak = pic;
    pic->sourceToken = image.RegisterPropertyChangedCallback(wuxc::Image::SourceProperty(), [weak](auto&&, auto&&) {
        if (const auto p = weak.lock()) {
            p->empty = 0;
            Update(p);
        }
    });
    pic->openedToken = image.ImageOpened([weak](auto&&, auto&&) {
        if (const auto p = weak.lock()) Update(p);
    });
    Update(pic);
}

// ---------------------------------------------------------------------------
// The names: hidden in the menu, kept for the tooltip
// ---------------------------------------------------------------------------

struct Tile {
    winrt::weak_ref<wux::FrameworkElement> item, anchor;
    winrt::weak_ref<wuxc::TextBlock> name;
};
[[clang::no_destroy]] static std::map<void*, Tile> g_tiles;
[[clang::no_destroy]] static std::map<void*, std::wstring> g_ownTips;  // text of Windows' own, slower tooltips

struct Found {  // in one tile or group
    std::vector<wuxc::TextBlock> texts;
    std::vector<wuxc::Image> images;
    wux::FrameworkElement logo{nullptr};
};

// Windows' own tooltip would show up a second time
static void TakeOwnTip(const wux::FrameworkElement& fe) {
    const auto tip = wuxc::ToolTipService::GetToolTip(fe);
    if (!tip) return;
    wf::IInspectable content = tip;
    if (const auto t = tip.try_as<wuxc::ToolTip>()) content = t.Content();
    if (const auto t = content.try_as<wuxc::TextBlock>()) g_ownTips[Key(fe)] = t.Text();
    else if (const auto s = content.try_as<wf::IReference<winrt::hstring>>()) g_ownTips[Key(fe)] = s.Value();
    Set(fe, Prop::Tip, nullptr, true);
}

static void Dump(const wux::DependencyObject& at, int depth) {
    std::wstring line(depth * 2, L' ');
    const std::wstring cls(winrt::get_class_name(at));
    line += cls.rfind(L"Windows.UI.Xaml", 0) == 0 ? cls.substr(cls.rfind(L'.') + 1) : cls;
    if (const auto fe = at.try_as<wux::FrameworkElement>()) {
        const auto m = fe.Margin();
        wchar_t b[260];
        swprintf(b, 260, L" #%s %.0fx%.0f set %.0fx%.0f margin %.0f,%.0f,%.0f,%.0f row %d/%d v%d h%d%s", fe.Name().c_str(), fe.ActualWidth(), fe.ActualHeight(), fe.Width(), fe.Height(),
                 m.Left, m.Top, m.Right, m.Bottom, wuxc::Grid::GetRow(fe), wuxc::Grid::GetRowSpan(fe), (int)fe.VerticalAlignment(), (int)fe.HorizontalAlignment(),
                 fe.Visibility() == wux::Visibility::Visible ? L"" : L" hidden");
        line += b;
        const auto name = wux::Automation::AutomationProperties::GetName(fe);
        if (!name.empty()) line += L" says \"" + std::wstring(name) + L"\"";
        if (const auto it = g_ownTips.find(Key(fe)); it != g_ownTips.end()) line += L" tip \"" + it->second + L"\"";
    }
    if (const auto t = at.try_as<wuxc::TextBlock>()) line += L" text \"" + std::wstring(t.Text()) + L"\"";
    Report(line);
    const int count = wuxm::VisualTreeHelper::GetChildrenCount(at);
    for (int i = 0; i < count && depth < 30; i++)
        if (const auto child = wuxm::VisualTreeHelper::GetChild(at, i)) Dump(child, depth + 1);
}

static std::map<std::wstring, int> g_dumped;
static void DumpOnce(const std::wstring& kind, const wux::DependencyObject& at) {
    if (g_report && !g_dumped[kind]++) {
        Report(L"---- " + kind);
        Dump(at, 0);
    }
}

static wuxc::TextBlock HideTexts(const Found& f) {
    wuxc::TextBlock name{nullptr};
    for (const auto& t : f.texts) {
        if (!name || std::wstring_view(t.Name()).find(L"DisplayName") != std::wstring_view::npos) name = t;
        if (t.Visibility() == wux::Visibility::Visible) Set(t, Prop::Visible, winrt::box_value(wux::Visibility::Collapsed));
    }
    return name;
}

[[clang::no_destroy]] static std::vector<wuxc::Image> g_found;  // painted once the new sizes are in place

static void ArrangeTile(const wux::FrameworkElement& item, const Found& f) {
    wuxc::Image logo{nullptr};
    for (const auto& image : f.images) {
        const auto name = image.Name();
        if (name == L"Logo" || name == L"AllAppsTileLogo") logo = image;
    }
    if (g_setup.hideNames && !f.texts.empty() && f.logo && (logo ? logo.ActualWidth() >= 16 : !f.images.empty())) {
        DumpOnce(logo ? std::wstring(logo.Name()) : L"folder", item);
        TakeOwnTip(item);
        if (const auto name = HideTexts(f)) {
            wux::FrameworkElement anchor = f.logo;
            if (logo) anchor = logo;
            g_tiles[Key(item)] = {item, anchor, name};
        }
        if (logo && logo.Width() != g_setup.iconSize) {
            Set(logo, Prop::Width, winrt::box_value((double)g_setup.iconSize));
            Set(logo, Prop::Height, winrt::box_value((double)g_setup.iconSize));
        }
        // Centered in the whole tile, now that there is no text below
        if (wuxc::Grid::GetRowSpan(f.logo) != 9) {
            Set(f.logo, Prop::RowSpan, winrt::box_value(9));
            Set(f.logo, Prop::Vertical, winrt::box_value(wux::VerticalAlignment::Center));
            Set(f.logo, Prop::Margin, winrt::box_value(wux::Thickness{0, 0, 0, 0}));
            if (logo) {
                Set(f.logo, Prop::Width, winrt::box_value(std::nan("")));
                Set(f.logo, Prop::Height, winrt::box_value(std::nan("")));
            }
        }
    }
    g_found.insert(g_found.end(), f.images.begin(), f.images.end());
}

static void ArrangeGroup(const wux::FrameworkElement& control, const Found& f) {
    if (!g_setup.hideNames) return;
    DumpOnce(L"group", control);
    // The name is a button that opens the group, like the last icon in it: without its text it would be an empty box
    for (const auto& text : f.texts) {
        wux::DependencyObject at = text;
        for (int i = 0; i < 6 && at; i++, at = wuxm::VisualTreeHelper::GetParent(at)) {
            const auto button = at.try_as<wuxc::Button>();
            if (!button || button.Name() != L"SeeAllButton") continue;
            if (button.Visibility() == wux::Visibility::Visible) Set(button, Prop::Visible, winrt::box_value(wux::Visibility::Collapsed));
            g_tiles[Key(control)] = {control, control, text};
            return;
        }
    }
}

enum class Place { Elsewhere, Tile, Group };

static void Walk(const wux::DependencyObject& at, int depth, Place place, Found* found) {
    if (depth > 90) return;
    if (const auto image = at.try_as<wuxc::Image>()) {
        if (place == Place::Tile) found->images.push_back(image);
        else Track(image);
        return;
    }
    if (const auto text = at.try_as<wuxc::TextBlock>()) {
        if (found) found->texts.push_back(text);
        return;
    }
    const auto fe = at.try_as<wux::FrameworkElement>();
    const auto children = [&](Place p, Found* f) {
        const int count = wuxm::VisualTreeHelper::GetChildrenCount(at);
        for (int i = 0; i < count; i++)
            if (const auto child = wuxm::VisualTreeHelper::GetChild(at, i)) Walk(child, depth + 1, p, f);
    };
    if (fe) {
        if (at.try_as<wuxc::GridViewItem>()) {
            Found f;
            children(Place::Tile, &f);
            ArrangeTile(fe, f);
            return;
        }
        if (winrt::get_class_name(at) == L"StartMenu.CategoryControl") {
            Found f;
            children(Place::Group, &f);
            ArrangeGroup(fe, f);
            return;
        }
        if (place != Place::Elsewhere) {
            if (g_setup.hideNames) TakeOwnTip(fe);
            if (place == Place::Tile && !found->logo && fe.Name() == L"LogoContainer") found->logo = fe;
        }
    }
    children(place, found);
}

template <class M, class F>
static void Forget(M& map, F gone) {
    for (auto it = map.begin(); it != map.end();) it = gone(it->second) ? map.erase(it) : std::next(it);
}

static void Scan() {
    LARGE_INTEGER a, b, f;
    QueryPerformanceCounter(&a);
    Forget(g_pictures, [](const auto& p) { return !p->image.get(); });
    Forget(g_tiles, [](const auto& t) { return !t.item.get(); });
    Forget(g_changes, [](const auto& c) { return !c.object.get(); });
    if (const auto root = g_root.get()) {
        g_found.clear();
        Walk(root, 0, Place::Elsewhere, nullptr);
        root.UpdateLayout();
        for (const auto& image : g_found) Track(image);
        g_found.clear();
    }
    QueryPerformanceCounter(&b);
    QueryPerformanceFrequency(&f);
    if (g_report) Report(L"looked through the menu in " + std::to_wstring((b.QuadPart - a.QuadPart) * 1000000 / f.QuadPart) + L" us, " + std::to_wstring(g_tiles.size()) + L" names hidden");
}

// ---------------------------------------------------------------------------
// The tooltip: waits before the first one, then follows at once from icon to icon
// ---------------------------------------------------------------------------

struct Tip {
    wuxp::Popup popup{nullptr};
    wuxc::Border box{nullptr};
    wuxc::TextBlock text{nullptr};
    wuxa::Storyboard fade{nullptr};
    winrt::weak_ref<wux::DependencyObject> source;            // the exact spot the pointer was on last
    winrt::weak_ref<wux::FrameworkElement> element, anchor;  // the app it belongs to
    std::wstring name;
    bool shown = false, keyboard = false;
    ULONGLONG hidden = 0;  // when the last one went away
    UINT_PTR wait = 0, watch = 0;
    wf::IInspectable moved{nullptr}, pressed{nullptr}, wheel{nullptr}, left{nullptr};
    winrt::event_token focus{}, visible{}, active{};
};
[[clang::no_destroy]] static Tip g_tip;

struct Target {
    wux::FrameworkElement element{nullptr}, anchor{nullptr};
    std::wstring name;
};

static wux::FrameworkElement FirstImage(const wux::DependencyObject& at, int depth) {
    if (const auto image = at.try_as<wuxc::Image>()) return image;
    const int count = depth < 8 ? wuxm::VisualTreeHelper::GetChildrenCount(at) : 0;
    for (int i = 0; i < count; i++)
        if (const auto child = wuxm::VisualTreeHelper::GetChild(at, i))
            if (const auto image = FirstImage(child, depth + 1)) return image;
    return nullptr;
}

static Target FindTarget(wux::DependencyObject at) {
    wux::FrameworkElement plate{nullptr};
    for (int i = 0; i < 40 && at; i++, at = wuxm::VisualTreeHelper::GetParent(at)) {
        const auto fe = at.try_as<wux::FrameworkElement>();
        if (!fe) continue;
        if (at.try_as<wuxc::Button>()) {
            const auto id = fe.Name();
            if (id == L"LogoContainer") {  // an app in a group
                const auto it = g_ownTips.find(Key(fe));  // the plain name; the other one can end in ", New"
                const auto image = FirstImage(fe, 0);
                return {fe, image ? image : fe, it != g_ownTips.end() ? it->second : std::wstring(wux::Automation::AutomationProperties::GetName(fe))};
            }
            if (id == L"FolderPlate") plate = fe;  // the rest of a group
        }
        const auto it = g_tiles.find(Key(fe));
        if (it == g_tiles.end() || it->second.item.get() != fe) continue;
        const auto name = it->second.name.get();
        const auto anchor = it->second.anchor.get();
        if (!name || !anchor) return {};
        return {plate ? plate : fe, anchor, std::wstring(name.Text())};
    }
    return {};
}

static void StopTimer(UINT_PTR& t) {
    if (t) KillTimer(nullptr, t);
    t = 0;
}

static void MakeTip() {
    const auto brush = [](BYTE a, BYTE r, BYTE g, BYTE b) { return wuxm::SolidColorBrush(winrt::Windows::UI::Color{a, r, g, b}); };
    g_tip.text = wuxc::TextBlock();
    g_tip.text.FontSize(12);
    g_tip.text.Foreground(brush(255, 240, 240, 240));
    g_tip.box = wuxc::Border();
    g_tip.box.Background(brush(245, 24, 24, 26));
    g_tip.box.BorderBrush(brush(40, 255, 255, 255));
    g_tip.box.BorderThickness({1, 1, 1, 1});
    g_tip.box.CornerRadius({8, 8, 8, 8});
    g_tip.box.Padding({10, 5, 10, 6});
    g_tip.box.IsHitTestVisible(false);
    g_tip.box.Child(g_tip.text);
    g_tip.popup = wuxp::Popup();
    g_tip.popup.IsHitTestVisible(false);
    g_tip.popup.Child(g_tip.box);
    wuxa::DoubleAnimation a;
    a.From(0.0);
    a.To(1.0);
    a.Duration(wux::DurationHelper::FromTimeSpan(std::chrono::milliseconds(110)));
    wuxa::Storyboard::SetTarget(a, g_tip.box);
    wuxa::Storyboard::SetTargetProperty(a, L"Opacity");
    g_tip.fade = wuxa::Storyboard();
    g_tip.fade.Children().Append(a);
}

static void HideTip(bool remember) {
    StopTimer(g_tip.wait);
    StopTimer(g_tip.watch);
    if (g_tip.shown) {
        g_tip.popup.IsOpen(false);
        g_tip.hidden = remember ? GetTickCount64() : 0;
        if (g_report) Report(L"tooltip away");
    } else if (!remember) {
        g_tip.hidden = 0;
    }
    g_tip.shown = false;
}

static void NoTarget(bool remember) {
    HideTip(remember);
    g_tip.source = nullptr;
    g_tip.element = nullptr;
    g_tip.anchor = nullptr;
}

// Only runs while a tooltip is on screen or about to be: the pointer can leave without Start being told
static void CALLBACK OnWatch(HWND, UINT, UINT_PTR, DWORD) {
    try {
        const auto anchor = g_tip.element.get();
        bool ok = anchor && wuxm::VisualTreeHelper::GetParent(anchor) && wux::Window::Current().Visible();
        if (ok && !g_tip.keyboard) {
            POINT p;
            if (GetCursorPos(&p) && ScreenToClient(g_window, &p)) {
                const double scale = GetDpiForWindow(g_window) / 96.0;
                const auto r = anchor.TransformToVisual(nullptr).TransformBounds({0, 0, (float)anchor.ActualWidth(), (float)anchor.ActualHeight()});
                const double x = p.x / scale, y = p.y / scale;
                ok = x >= r.X - 2 && y >= r.Y - 2 && x <= r.X + r.Width + 2 && y <= r.Y + r.Height + 2;
            }
        }
        if (!ok) NoTarget(true);
    } catch (...) {
        StopTimer(g_tip.watch);
    }
}

static void ShowTip(bool atOnce) {
    StopTimer(g_tip.wait);
    const auto anchor = g_tip.anchor.get();
    if (!anchor || g_tip.name.empty()) return HideTip(true);
    if (!g_tip.popup) MakeTip();
    if (const auto it = g_tiles.begin(); it != g_tiles.end())
        if (const auto t = it->second.name.get()) g_tip.text.FontFamily(t.FontFamily());  // the menu's own font
    g_tip.text.Text(g_tip.name);
    g_tip.box.Measure({2000, 200});
    const auto size = g_tip.box.DesiredSize();
    const auto r = anchor.TransformToVisual(nullptr).TransformBounds({0, 0, (float)anchor.ActualWidth(), (float)anchor.ActualHeight()});
    const auto window = wux::Window::Current().Bounds();
    const double x = std::clamp((double)(r.X + r.Width / 2 - size.Width / 2), 8.0, std::max(8.0, (double)(window.Width - size.Width - 8)));
    double y = r.Y + r.Height + 8;
    if (y + size.Height > window.Height - 8) y = r.Y - size.Height - 8;
    g_tip.popup.HorizontalOffset(round(x));
    g_tip.popup.VerticalOffset(round(y));
    g_tip.fade.Stop();
    if (!g_tip.shown) g_tip.popup.IsOpen(true);
    if (!atOnce) g_tip.fade.Begin();
    g_tip.shown = true;
    if (!g_tip.watch) g_tip.watch = SetTimer(nullptr, 0, 100, OnWatch);
    if (g_report) Report((atOnce ? L"tooltip at once: " : L"tooltip after waiting: ") + g_tip.name);
}

static void CALLBACK OnWaited(HWND, UINT, UINT_PTR, DWORD) {
    try {
        ShowTip(false);
    } catch (...) {
        StopTimer(g_tip.wait);
        Report(L"tooltip stopped, error " + std::to_wstring((unsigned)winrt::to_hresult()));
    }
}

static void Point(const wux::DependencyObject& source, bool keyboard) {
    if (g_stopping || !g_setup.hideNames) return;
    if (!keyboard && source && g_tip.source.get() == source) return;  // still on the same spot
    Target t;
    if (source) t = FindTarget(source);
    if (!t.element || t.name.empty()) {
        NoTarget(true);
        if (source) g_tip.source = source;
        return;
    }
    g_tip.source = source;
    if (g_tip.element.get() == t.element && g_tip.keyboard == keyboard) return;
    g_tip.element = t.element;
    g_tip.anchor = t.anchor;
    g_tip.name = t.name;
    g_tip.keyboard = keyboard;
    if (keyboard || g_tip.shown || GetTickCount64() - g_tip.hidden < (ULONGLONG)g_setup.tipMemory) {
        ShowTip(true);
    } else {
        StopTimer(g_tip.wait);
        g_tip.wait = SetTimer(nullptr, 0, std::max(10, g_setup.tipDelay), OnWaited);
        if (!g_tip.watch) g_tip.watch = SetTimer(nullptr, 0, 100, OnWatch);
        if (g_report) Report(L"waiting: " + g_tip.name);
    }
}

template <class F>
static void Safely(F f) {
    try {
        f();
    } catch (...) {
        Report(L"pointer, error " + std::to_wstring((unsigned)winrt::to_hresult()));
    }
}

static void StartTips(const wux::FrameworkElement& root) {
    g_tip.moved = winrt::box_value(wuxi::PointerEventHandler([](auto&&, const wuxi::PointerRoutedEventArgs& e) {
        Safely([&] { Point(e.OriginalSource().try_as<wux::DependencyObject>(), false); });
    }));
    g_tip.left = winrt::box_value(wuxi::PointerEventHandler([](auto&&, const wuxi::PointerRoutedEventArgs& e) {
        Safely([&] {
            if (e.OriginalSource() == g_root.get()) NoTarget(true);
        });
    }));
    // A click or scrolling puts it away; it does not come back for the same app until the pointer has left it
    g_tip.pressed = winrt::box_value(wuxi::PointerEventHandler([](auto&&, auto&&) { Safely([] { HideTip(false); }); }));
    g_tip.wheel = winrt::box_value(wuxi::PointerEventHandler([](auto&&, auto&&) { Safely([] { NoTarget(false); }); }));
    root.AddHandler(wux::UIElement::PointerMovedEvent(), g_tip.moved, true);
    root.AddHandler(wux::UIElement::PointerExitedEvent(), g_tip.left, true);
    root.AddHandler(wux::UIElement::PointerPressedEvent(), g_tip.pressed, true);
    root.AddHandler(wux::UIElement::PointerWheelChangedEvent(), g_tip.wheel, true);
    // Arrow keys show the name too
    g_tip.focus = root.GotFocus([](auto&&, const wux::RoutedEventArgs& e) {
        Safely([&] {
            const auto c = e.OriginalSource().try_as<wuxc::Control>();
            if (c && c.FocusState() == wux::FocusState::Keyboard) Point(c, true);
            else if (g_tip.keyboard) NoTarget(false);
        });
    });
    const auto window = wux::Window::Current();
    g_tip.visible = window.VisibilityChanged([](auto&&, const winrt::Windows::UI::Core::VisibilityChangedEventArgs& e) {
        Safely([&] {
            NoTarget(false);
            if (!e.Visible()) g_hiddenSince = GetTickCount64();
            else if (g_hiddenSince && GetTickCount64() - g_hiddenSince > 60000) Renew();  // it may have slept in between
            for (const auto& [key, pic] : g_pictures) pic->empty = 0;  // a fresh try for icons that could not be read yet
            Schedule(40);
        });
    });
    g_tip.active = window.Activated([](auto&&, const winrt::Windows::UI::Core::WindowActivatedEventArgs& e) {
        Safely([&] {
            if (e.WindowActivationState() == winrt::Windows::UI::Core::CoreWindowActivationState::Deactivated) NoTarget(false);
        });
    });
}

static void StopTips() {
    try {
        NoTarget(false);
        if (const auto root = g_root.get(); root && g_tip.moved) {
            root.RemoveHandler(wux::UIElement::PointerMovedEvent(), g_tip.moved);
            root.RemoveHandler(wux::UIElement::PointerExitedEvent(), g_tip.left);
            root.RemoveHandler(wux::UIElement::PointerPressedEvent(), g_tip.pressed);
            root.RemoveHandler(wux::UIElement::PointerWheelChangedEvent(), g_tip.wheel);
            root.GotFocus(g_tip.focus);
            const auto window = wux::Window::Current();
            window.VisibilityChanged(g_tip.visible);
            window.Activated(g_tip.active);
        }
        if (g_tip.popup) g_tip.popup.Child(nullptr);
    } catch (...) {
    }
    g_tip = Tip{};
}

// ---------------------------------------------------------------------------
// Start and stop
// ---------------------------------------------------------------------------

static void CALLBACK OnTimer(HWND, UINT, UINT_PTR id, DWORD);

static ULONGLONG g_lastScan = 0;

static void Schedule(UINT ms) {
    if (g_timer || g_stopping) return;
    if (GetTickCount64() - g_lastScan < 400) ms = std::max(ms, 150u);  // not again and again while something moves
    g_timer = SetTimer(nullptr, 0, ms, OnTimer);
}

static HWND FindStartWindow();

static bool Attach() {
    if (g_root.get()) return true;
    const auto window = wux::Window::Current();
    const auto content = window ? window.Content().try_as<wux::FrameworkElement>() : nullptr;
    if (!content) return false;
    g_root = content;
    g_window = FindStartWindow();
    // Fires only when the menu's layout changes, so nothing runs while Start is closed
    g_layoutToken = content.LayoutUpdated([](auto&&, auto&&) { Schedule(40); });
    g_lostToken = wuxm::CompositionTarget::SurfaceContentsLost([](auto&&, auto&&) {
        for (const auto& [key, pic] : g_pictures) pic->empty = 0;
        Renew();
    });
    Report(L"attached to " + std::wstring(winrt::get_class_name(content)));
    if (g_setup.hideNames) StartTips(content);
    return true;
}

static int g_attachTries = 0;
static void CALLBACK OnTimer(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    g_timer = 0;
    if (g_stopping) return;
    try {
        g_lastScan = GetTickCount64();
        if (Attach()) Scan();
        else if (++g_attachTries < 240) Schedule(500);  // Start is still loading
    } catch (...) {
        Report(L"scan stopped, error " + std::to_wstring((unsigned)winrt::to_hresult()));
    }
}

static void RestoreAll() {
    StopTimer(g_timer);
    StopTimer(g_renewTimer);
    StopTips();
    try {
        if (g_lostToken) wuxm::CompositionTarget::SurfaceContentsLost(g_lostToken);
        g_lostToken = {};
    } catch (...) {
    }
    try {
        if (const auto root = g_root.get()) root.LayoutUpdated(g_layoutToken);
    } catch (...) {
    }
    g_root = nullptr;
    for (const auto& [key, pic] : g_pictures) {
        try {
            const auto image = pic->image.get();
            if (!image) continue;
            if (pic->sourceToken) image.UnregisterPropertyChangedCallback(wuxc::Image::SourceProperty(), pic->sourceToken);
            if (pic->openedToken) image.ImageOpened(pic->openedToken);
            if (pic->painted && image.Source() == pic->painted) image.Source(pic->original);
        } catch (...) {
        }
    }
    g_pictures.clear();
    PutBack();
    g_tiles.clear();
    g_ownTips.clear();
    g_dumped.clear();
}

// ---------------------------------------------------------------------------
// Getting onto Start's own thread (the way Windhawk's official Start menu mods do it)
// ---------------------------------------------------------------------------

static HWND FindStartWindow() {
    HWND found = nullptr;
    EnumWindows([](HWND w, LPARAM p) -> BOOL {
        DWORD pid = 0;
        wchar_t cls[64];
        if (GetWindowThreadProcessId(w, &pid) && pid == GetCurrentProcessId() && GetClassNameW(w, cls, ARRAYSIZE(cls)) &&
            !_wcsicmp(cls, L"Windows.UI.Core.CoreWindow")) {
            *(HWND*)p = w;
            return FALSE;
        }
        return TRUE;
    }, (LPARAM)&found);
    return found;
}

using Proc = void (*)(void*);
struct Call { Proc proc; void* param; };

static UINT CallMessage() {
    static const UINT m = RegisterWindowMessageW(L"Windhawk_RunFromWindowThread_" WH_MOD_ID);
    return m;
}

static bool RunOnWindowThread(HWND w, Proc proc, void* param) {
    const DWORD thread = GetWindowThreadProcessId(w, nullptr);
    if (!thread) return false;
    if (thread == GetCurrentThreadId()) {
        proc(param);
        return true;
    }
    const HHOOK hook = SetWindowsHookExW(WH_CALLWNDPROC, [](int code, WPARAM wp, LPARAM lp) -> LRESULT {
        const auto* m = (const CWPSTRUCT*)lp;
        if (code == HC_ACTION && m->message == CallMessage()) {
            const auto* c = (const Call*)m->lParam;
            c->proc(c->param);
        }
        return CallNextHookEx(nullptr, code, wp, lp);
    }, nullptr, thread);
    if (!hook) return false;
    Call call{proc, param};
    SendMessageW(w, CallMessage(), 0, (LPARAM)&call);
    UnhookWindowsHookEx(hook);
    return true;
}

static void Begin(void* setup) {
    if (setup) g_setup = *(Setup*)setup;
    g_attachTries = 0;
    Schedule(100);
}

static void OnWindowCreated(HWND w, LPCWSTR cls) {
    if (!w || g_stopping || !((ULONG_PTR)cls & ~(ULONG_PTR)0xFFFF) || _wcsicmp(cls, L"Windows.UI.Core.CoreWindow")) return;
    RunOnWindowThread(w, Begin, nullptr);
}

using CreateWindowInBand_t = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, PVOID, DWORD);
CreateWindowInBand_t CreateWindowInBand_Original;
HWND WINAPI CreateWindowInBand_Hook(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, PVOID param, DWORD band) {
    const HWND r = CreateWindowInBand_Original(ex, cls, name, style, x, y, w, h, parent, menu, inst, param, band);
    OnWindowCreated(r, cls);
    return r;
}

using CreateWindowInBandEx_t = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU, HINSTANCE, PVOID, DWORD, DWORD);
CreateWindowInBandEx_t CreateWindowInBandEx_Original;
HWND WINAPI CreateWindowInBandEx_Hook(DWORD ex, LPCWSTR cls, LPCWSTR name, DWORD style, int x, int y, int w, int h, HWND parent, HMENU menu, HINSTANCE inst, PVOID param, DWORD band, DWORD flags) {
    const HWND r = CreateWindowInBandEx_Original(ex, cls, name, style, x, y, w, h, parent, menu, inst, param, band, flags);
    OnWindowCreated(r, cls);
    return r;
}

BOOL Wh_ModInit() {
    g_setup = LoadSettings();
    const HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (void* f = (void*)GetProcAddress(user32, "CreateWindowInBand")) Wh_SetFunctionHook(f, (void*)CreateWindowInBand_Hook, (void**)&CreateWindowInBand_Original);
    if (void* f = (void*)GetProcAddress(user32, "CreateWindowInBandEx")) Wh_SetFunctionHook(f, (void*)CreateWindowInBandEx_Hook, (void**)&CreateWindowInBandEx_Original);
    return TRUE;
}

void Wh_ModAfterInit() {
    if (const HWND w = FindStartWindow()) RunOnWindowThread(w, Begin, nullptr);
}

static void WaitForPainting() {
    for (int i = 0; i < 500 && g_pending; i++) Sleep(10);
    // One more round on Start's thread: after it, no code of the mod is still running there
    if (const HWND w = FindStartWindow()) RunOnWindowThread(w, [](void*) {}, nullptr);
}

// A closed menu finishes its painting only when it opens again. The code has to be there then, or Start would crash.
static void StayLoadedIfPainting() {
    if (!g_pending) return;
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&StayLoadedIfPainting, &self);
    Report(L"still painting " + std::to_wstring((int)g_pending) + L", so this version stays in memory");
}

void Wh_ModSettingsChanged() {
    Setup su = LoadSettings();
    const HWND w = FindStartWindow();
    if (!w) {
        g_setup = su;
        return;
    }
    g_stopping = true;
    RunOnWindowThread(w, [](void*) { RestoreAll(); }, nullptr);
    WaitForPainting();
    g_stopping = false;
    RunOnWindowThread(w, Begin, &su);
}

void Wh_ModUninit() {
    g_stopping = true;
    if (const HWND w = FindStartWindow()) RunOnWindowThread(w, [](void*) { RestoreAll(); }, nullptr);
    WaitForPainting();
    StayLoadedIfPainting();
}
