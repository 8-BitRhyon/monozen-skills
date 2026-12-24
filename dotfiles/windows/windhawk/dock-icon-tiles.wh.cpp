// ==WindhawkMod==
// @id              dock-icon-tiles
// @name            Dock Icon Tiles
// @description     Draws every app icon on the taskbar in one matching style, like the tinted icons on macOS. Only the taskbar changes.
// @version         1.4
// @author          Claude, for this laptop
// @include         explorer.exe
// @architecture    x86-64
// @compilerOptions -lgdi32 -luser32 -lole32 -loleaut32 -lruntimeobject -lshcore -lwindowscodecs
// ==/WindhawkMod==

// ==WindhawkModReadme==
/*
# Dock Icon Tiles

Every app icon on the taskbar gets the same rounded tile and a soft white
symbol. Icons are only changed in memory while the taskbar draws them: no app
and no file is touched, and turning the mod off brings the original icons back
after Explorer restarts.

It also looks after icons that go blank. Now and then a button gets stuck: it
has its icon, in the right place, but Windows no longer draws it, so the app has
only its line until the next desktop switch. After a switch the mod looks at the
place of the icons on the screen, and an icon that is missing there is taken out
of its button and put back, which gets it drawn again. The mod only looks at the
icons' own strip of the dock, and nothing is saved or sent.

Every button also shows a picture that is already in memory, so icons do not
have to be loaded again at every switch.

The way it reaches the icons (recoloring the copy that `GetIconInfo` returns)
comes from "iOS-style Tinted Icons" by gesteral.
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
- minSize: 28
  $name: Smallest icon to change
  $description: In pixels. Smaller ones are the icons next to the clock, which stay as they are.
- report: 0
  $name: Report
  $description: 1 writes what happens to the icons to dock-icons.txt in the temp folder
*/
// ==/WindhawkModSettings==

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Drawing
// ---------------------------------------------------------------------------

struct Style {
    bool tile = true;
    float symbol[3] = {240, 240, 240};  // BGR
    float top[3] = {55, 52, 52};
    float bottom[3] = {29, 27, 27};
    float size = 0.62f;
};


static float Clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// Windows sometimes copies a finished icon and asks for it again. It is recognized by its own tile color between
// the edge and the symbol, which survives copying and resizing, so nothing is drawn twice.
static bool IsDone(const BYTE* p, int n, const Style& st) {
    if (!st.tile) return false;
    static const float at[8][2] = {{.5f, .1f}, {.5f, .9f}, {.1f, .5f}, {.9f, .5f}, {.3f, .1f}, {.7f, .1f}, {.3f, .9f}, {.7f, .9f}};
    for (const auto& a : at) {
        const int x = (int)(a[0] * n), y = (int)(a[1] * n);
        const BYTE* q = p + (y * n + x) * 4;
        if (q[3] < 250) return false;
        const float down = (y + 0.5f) / n;
        for (int c = 0; c < 3; c++)
            if (fabsf(q[c] - (st.top[c] + (st.bottom[c] - st.top[c]) * down)) > 7) return false;
    }
    return true;
}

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

// p: n*n pixels, BGRA with straight alpha, top row first
static void PaintIcon(BYTE* p, int n, const Style& st) {
    if (IsDone(p, n, st)) return;
    const int count = n * n;
    auto lum = [](const BYTE* q) { return q[2] * 0.299f + q[1] * 0.587f + q[0] * 0.114f; };

    int x0 = n, y0 = n, x1 = -1, y1 = -1;
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            if (p[(y * n + x) * 4 + 3] > 24) {
                x0 = std::min(x0, x); x1 = std::max(x1, x);
                y0 = std::min(y0, y); y1 = std::max(y1, y);
            }
    if (x1 < 0) return;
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
    if (gx1 < 0) return;
    const float gw = (float)(gx1 - gx0 + 1), gh = (float)(gy1 - gy0 + 1);
    float target = st.tile ? st.size : std::min(1.0f, st.size + 0.26f);
    if (ink > gw * gh * 0.72f && std::min(gw, gh) > std::max(gw, gh) * 0.8f) target *= 0.92f;  // full, square shapes look bigger
    const float scale = std::max(gw, gh) / (n * target);  // source pixels per drawn pixel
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

    std::vector<BYTE> out((size_t)count * 4);
    const float line = std::max(1.0f, n / 40.0f);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float s = 0, a = 0;
            for (int j = 0; j < 4; j++)
                for (int i = 0; i < 4; i++) {
                    float ss, sa;
                    sample(cx + (x + (i + 0.5f) / 4 - n / 2.0f) * scale, cy + (y + (j + 0.5f) / 4 - n / 2.0f) * scale, ss, sa);
                    s += ss / 16;
                    a += sa / 16;
                }
            const float sh = a > 0.001f ? s / a : 0;
            BYTE* q = out.data() + (y * n + x) * 4;
            if (!st.tile) {
                for (int c = 0; c < 3; c++) q[c] = (BYTE)(st.symbol[c] * sh + 0.5f);
                q[3] = (BYTE)(Clamp01(a) * 255 + 0.5f);
                continue;
            }
            const float cover = TileCoverage(x, y, n, 0);
            if (cover <= 0) continue;
            const float down = (y + 0.5f) / n;
            const float edge = (cover - TileCoverage(x, y, n, line)) / cover * (0.22f - 0.13f * down);
            for (int c = 0; c < 3; c++) {
                float v = st.top[c] + (st.bottom[c] - st.top[c]) * down;
                v += (255 - v) * edge;
                v += (st.symbol[c] * sh - v) * Clamp01(a);
                q[c] = (BYTE)(v < 0 ? 0 : v > 255 ? 255 : v + 0.5f);
            }
            q[3] = (BYTE)(cover * 255 + 0.5f);
        }
    memcpy(p, out.data(), out.size());
}

#ifndef DOCK_ICON_TEST

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

static std::mutex g_lock;
static Style g_style;
static int g_minSize = 28;
static bool g_report = false;

static void Report(const wchar_t* text) {
    if (!g_report) return;
    wchar_t path[MAX_PATH + 20];
    if (!GetTempPathW(MAX_PATH, path)) return;
    wcscat_s(path, L"dock-icons.txt");
    FILE* f = _wfopen(path, L"a, ccs=UTF-8");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fwprintf(f, L"%02d:%02d:%02d.%03d %ls\n", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, text);
    fclose(f);
}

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

static void LoadSettings() {
    Style st;
    PCWSTR s = Wh_GetStringSetting(L"style");
    st.tile = wcscmp(s, L"plain") != 0;
    Wh_FreeStringSetting(s);
    ReadColor(L"symbolColor", st.symbol);
    ReadColor(L"tileTop", st.top);
    ReadColor(L"tileBottom", st.bottom);
    st.size = std::clamp(Wh_GetIntSetting(L"symbolSize"), 30, 90) / 100.0f;
    const int smallest = std::clamp(Wh_GetIntSetting(L"minSize"), 16, 128);
    g_report = Wh_GetIntSetting(L"report") != 0;
    std::lock_guard<std::mutex> l(g_lock);
    g_style = st;
    g_minSize = smallest;
}

// ---------------------------------------------------------------------------
// Icons on their way to the taskbar
// ---------------------------------------------------------------------------

static void PaintBitmap(HBITMAP bmp, HBITMAP mask) {
    BITMAP bm = {};
    if (!GetObjectW(bmp, sizeof(bm), &bm) || bm.bmWidth != bm.bmHeight || bm.bmWidth > 256 || bm.bmBitsPixel < 16) return;
    Style st;
    {
        std::lock_guard<std::mutex> l(g_lock);
        if (bm.bmWidth < g_minSize) return;
        st = g_style;
    }
    const int n = bm.bmWidth;
    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = n;
    bi.bmiHeader.biHeight = -n;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    std::vector<BYTE> px((size_t)n * n * 4);
    HDC dc = GetDC(nullptr);
    if (!dc) return;
    if (GetDIBits(dc, bmp, 0, n, px.data(), &bi, DIB_RGB_COLORS) == n) {
        bool ok = true, hasAlpha = false;
        for (int i = 0; i < n * n && !hasAlpha; i++) hasAlpha = px[i * 4 + 3] != 0;
        if (!hasAlpha) {  // an old icon: its mask says what is see-through
            std::vector<BYTE> mk(px.size());
            ok = mask && GetDIBits(dc, mask, 0, n, mk.data(), &bi, DIB_RGB_COLORS) == n;
            if (ok)
                for (int i = 0; i < n * n; i++) px[i * 4 + 3] = mk[i * 4] ? 0 : 255;
        }
        if (g_report) {
            int filled = 0;
            for (int i = 0; i < n * n; i++) filled += px[i * 4 + 3] != 0;
            wchar_t line[120];
            swprintf_s(line, L"%d px, %d%% filled, own alpha %d, mask %d, done before %d", n, filled * 100 / (n * n), hasAlpha, mask != nullptr, IsDone(px.data(), n, st));
            Report(line);
        }
        if (ok) {
            PaintIcon(px.data(), n, st);
            SetDIBits(dc, bmp, 0, n, px.data(), &bi, DIB_RGB_COLORS);
            if (mask) {  // the tile is bigger than the old outline
                for (int i = 0; i < n * n; i++) {
                    const BYTE v = px[i * 4 + 3] ? 0 : 255;
                    px[i * 4] = px[i * 4 + 1] = px[i * 4 + 2] = v;
                }
                SetDIBits(dc, mask, 0, n, px.data(), &bi, DIB_RGB_COLORS);
            }
        }
    }
    ReleaseDC(nullptr, dc);
}

// True when the taskbar itself is asking, so File Explorer, Alt+Tab and the desktop keep their icons
static bool AskedByTaskbar() {
    void* frames[12];
    const USHORT count = CaptureStackBackTrace(0, ARRAYSIZE(frames), frames, nullptr);
    const HMODULE a = GetModuleHandleW(L"taskbar.dll"), b = GetModuleHandleW(L"Taskbar.View.dll");
    for (USHORT i = 0; i < count; i++) {
        HMODULE m = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)frames[i], &m) &&
            m && (m == a || m == b))
            return true;
    }
    return false;
}

using GetIconInfo_t = decltype(&GetIconInfo);
GetIconInfo_t GetIconInfo_Original;
BOOL WINAPI GetIconInfo_Hook(HICON icon, PICONINFO info) {
    const BOOL ok = GetIconInfo_Original(icon, info);
    if (ok && info && info->fIcon && info->hbmColor && AskedByTaskbar()) PaintBitmap(info->hbmColor, info->hbmMask);
    return ok;
}

using GetIconInfoExW_t = decltype(&GetIconInfoExW);
GetIconInfoExW_t GetIconInfoExW_Original;
BOOL WINAPI GetIconInfoExW_Hook(HICON icon, PICONINFOEXW info) {
    const BOOL ok = GetIconInfoExW_Original(icon, info);
    if (ok && info && info->fIcon && info->hbmColor && AskedByTaskbar()) PaintBitmap(info->hbmColor, info->hbmMask);
    return ok;
}

// ---------------------------------------------------------------------------
// Blank icons: every button shows a picture that is already in memory, and the screen is checked after a switch
// ---------------------------------------------------------------------------

#include <shcore.h>
#include <wincodec.h>
#include <windhawk_utils.h>

#undef GetCurrentTime
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Automation.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Media.Imaging.h>

namespace wux = winrt::Windows::UI::Xaml;
namespace wuxc = winrt::Windows::UI::Xaml::Controls;
namespace wuxm = winrt::Windows::UI::Xaml::Media;
namespace wuxmi = winrt::Windows::UI::Xaml::Media::Imaging;
using winrt::Windows::Storage::Streams::IRandomAccessStream;

struct Picture {
    int w = 0, h = 0;
    std::vector<BYTE> px;  // BGRA, premultiplied
    bool operator==(const Picture&) const = default;
};

struct Button {
    winrt::weak_ref<wux::FrameworkElement> element;
    winrt::weak_ref<wuxc::Image> image;
    winrt::event_token loadedToken{};
    IRandomAccessStream icon{nullptr};      // the last icon Windows gave this button
    wuxm::ImageSource theirs{nullptr};      // Windows' own picture, which it keeps up to date itself
    wuxmi::WriteableBitmap ours{nullptr};   // the one that is shown
    Picture shown;
    bool look = false, busy = false;
    int looks = 0;
    int tries = 0;  // how often the icon was put back since the button got its place
    ULONGLONG checked = 0;
};

// All of this is only used on the taskbar's own thread
[[clang::no_destroy]] static std::map<void*, std::shared_ptr<Button>> g_buttons;
[[clang::no_destroy]] static winrt::Windows::UI::Core::CoreDispatcher g_dispatcher{nullptr};
static DWORD g_barThread = 0;
static bool g_stopping = false;
static UINT_PTR g_timer = 0;

static void Tell(const Button& b, const wchar_t* what) {
    if (!g_report) return;
    const auto e = b.element.get();
    Report((std::wstring(what) + L" " + (e ? std::wstring(wux::Automation::AutomationProperties::GetAutomationId(e)) : L"?")).c_str());
}

// Reads an icon at once. "size" is what the screen needs; bigger ones are made smaller here, which looks better than letting
// the graphics card do it.
static bool ReadIcon(const IRandomAccessStream& icon, int size, Picture& out) {
    const auto copy = icon.CloneStream();
    copy.Seek(0);
    winrt::com_ptr<IStream> stream;
    winrt::com_ptr<IWICImagingFactory> wic;
    winrt::com_ptr<IWICBitmapDecoder> decoder;
    winrt::com_ptr<IWICBitmapFrameDecode> frame;
    winrt::com_ptr<IWICFormatConverter> pixels;
    UINT w = 0, h = 0;
    if (FAILED(CreateStreamOverRandomAccessStream(static_cast<::IUnknown*>(winrt::get_abi(copy)), IID_PPV_ARGS(stream.put()))) ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(wic.put()))) ||
        FAILED(wic->CreateDecoderFromStream(stream.get(), nullptr, WICDecodeMetadataCacheOnDemand, decoder.put())) ||
        FAILED(decoder->GetFrame(0, frame.put())) || FAILED(wic->CreateFormatConverter(pixels.put())) ||
        FAILED(pixels->Initialize(frame.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) ||
        FAILED(pixels->GetSize(&w, &h)) || !w || !h || w > 512 || h > 512)
        return false;
    winrt::com_ptr<IWICBitmapSource> source = pixels;
    if (size >= 16 && (int)w > size && w == h) {
        winrt::com_ptr<IWICBitmapScaler> smaller;
        if (SUCCEEDED(wic->CreateBitmapScaler(smaller.put())) && SUCCEEDED(smaller->Initialize(pixels.get(), size, size, WICBitmapInterpolationModeFant))) {
            source = smaller;
            w = h = size;
        }
    }
    out.w = w;
    out.h = h;
    out.px.resize((size_t)w * h * 4);
    return SUCCEEDED(source->CopyPixels(nullptr, w * 4, (UINT)out.px.size(), out.px.data()));
}

static void Show(Button& b, Picture&& p) {
    const auto image = b.image.get();
    if (!image) return;
    const auto now = image.Source();
    const bool isOurs = b.ours && now == b.ours;
    if (now && !isOurs) b.theirs = now;
    if (!b.ours || !(p == b.shown)) {
        wuxmi::WriteableBitmap made(p.w, p.h);
        const auto buffer = made.PixelBuffer();
        if (buffer.Capacity() < p.px.size()) return;
        memcpy(buffer.data(), p.px.data(), p.px.size());
        made.Invalidate();
        b.ours = made;
        b.shown = std::move(p);
        Tell(b, L"new picture:");
    } else if (isOurs) {
        return;
    }
    image.Source(b.ours);
}

static void ShowIcon(Button& b) {
    const auto image = b.image.get();
    if (!b.icon || !image) return;  // "Loaded" comes again
    const auto root = image.XamlRoot();
    Picture p;
    if (ReadIcon(b.icon, root ? (int)lround(image.ActualWidth() * root.RasterizationScale()) : 0, p)) Show(b, std::move(p));
    else Tell(b, L"cannot read the icon:");
}

static void GiveBack(Button& b) {
    const auto image = b.image.get();
    if (image && b.ours && image.Source() == b.ours) image.Source(b.theirs);
    b.ours = nullptr;
    b.shown = {};
}

// Icons that Windows gave before the mod was there are not known. They are remembered the way they look.
static void CALLBACK OnTimer(HWND, UINT, UINT_PTR id, DWORD);
static void LookSoon(Button& b) {
    b.look = true;
    if (!g_timer && !g_stopping) g_timer = SetTimer(nullptr, 0, 300, OnTimer);
}

static bool OnScreen(const wuxc::Image& image) {
    if (!image.IsLoaded() || image.Visibility() != wux::Visibility::Visible || image.ActualWidth() < 16) return false;
    return image.TransformToVisual(nullptr).TransformPoint({0, 0}).X > -1000;  // Windows parks unused buttons far to the left
}

static winrt::fire_and_forget LookAt(std::shared_ptr<Button> b) {
    b->busy = true;
    b->look = false;
    b->checked = GetTickCount64();
    try {
        const auto image = b->image.get();
        if (image && OnScreen(image)) {
            const auto source = image.Source();
            wuxmi::RenderTargetBitmap shot;
            co_await shot.RenderAsync(image);
            Picture p;
            p.w = shot.PixelWidth();
            p.h = shot.PixelHeight();
            const auto px = co_await shot.GetPixelsAsync();
            const size_t count = (size_t)p.w * p.h;
            if (!g_stopping && !b->icon && !b->ours && p.w >= 16 && p.h >= 16 && px.Length() >= count * 4 && OnScreen(image) && image.Source() == source) {
                p.px.assign(px.data(), px.data() + count * 4);
                size_t filled = 0;
                for (size_t i = 0; i < count; i++) filled += p.px[i * 4 + 3] > 24;
                if (filled * 50 > count) Show(*b, std::move(p));
            }
        }
    } catch (...) {
    }
    if (!g_stopping && !b->icon && !b->ours && ++b->looks < 12) LookSoon(*b);
    b->busy = false;
}

static void CALLBACK OnTimer(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    g_timer = 0;
    if (g_stopping) return;
    const auto all = g_buttons;
    for (const auto& [key, b] : all) {
        if (!b->look) continue;
        if (b->busy) LookSoon(*b);
        else LookAt(b);
    }
}

// Makes sure the button shows its picture
static void Check(Button& b) {
    if (b.icon || b.ours) {
        const auto image = b.image.get();
        if (!image || (b.ours && image.Source() == b.ours)) return;
        if (b.icon) ShowIcon(b);
        else Show(b, Picture(b.shown));
    } else if (!b.look && !b.busy && GetTickCount64() - b.checked > 3000) {
        b.looks = 0;
        LookSoon(b);
    }
}

// A button can get stuck: everything about its icon is right, but Windows does not draw it. Windows does not notice that
// itself, even a RenderTargetBitmap of such an icon is fine, so only the screen tells. Taking the icon out of the button and
// putting it back makes Windows draw it again.
static UINT_PTR g_calmTimer = 0;
static void CALLBACK OnCalm(HWND, UINT, UINT_PTR id, DWORD);
static void CheckScreenSoon() {
    if (g_stopping) return;
    if (g_calmTimer) KillTimer(nullptr, g_calmTimer);
    g_calmTimer = SetTimer(nullptr, 0, 450, OnCalm);  // counts from the last change, so the dock has stopped moving
}

static bool IsBright(const BYTE* q) { return q[0] > 150 && q[1] > 150 && q[2] > 150; }

static void PutBack(Button& b, const wuxc::Image& image) {
    const auto panel = wuxm::VisualTreeHelper::GetParent(image).try_as<wuxc::Panel>();
    uint32_t at = 0;
    if (!panel || !panel.Children().IndexOf(image, at)) return;
    if (b.tries > 1) {
        image.Source(nullptr);
        image.UpdateLayout();
        image.Source(b.ours);
    }
    panel.Children().RemoveAt(at);
    panel.Children().InsertAt(at, image);
}

static void CALLBACK OnCalm(HWND, UINT, UINT_PTR id, DWORD) {
    KillTimer(nullptr, id);
    g_calmTimer = 0;
    if (g_stopping) return;
    const HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    RECT area{}, strip{};
    if (!bar || !GetWindowRect(bar, &area)) return;

    struct Place {
        std::shared_ptr<Button> button;
        wuxc::Image image;
        RECT r;
    };
    std::vector<Place> places;
    for (const auto& [key, b] : g_buttons) {
        try {
            const auto image = b->image.get();
            const auto root = image ? image.XamlRoot() : nullptr;
            if (!root || !b->ours || !OnScreen(image)) continue;
            const double s = root.RasterizationScale();
            if (fabs(root.Size().Width * s - (area.right - area.left)) > 4) continue;  // the taskbar of another screen
            const auto p = image.TransformToVisual(nullptr).TransformBounds({0, 0, (float)image.ActualWidth(), (float)image.ActualHeight()});
            RECT r = {area.left + lround(p.X * s), area.top + lround(p.Y * s), area.left + lround((p.X + p.Width) * s), area.top + lround((p.Y + p.Height) * s)};
            if (r.right - r.left < 16 || r.bottom - r.top < 16) continue;
            if (GetAncestor(WindowFromPoint({(r.left + r.right) / 2, (r.top + r.bottom) / 2}), GA_ROOT) != bar) continue;  // something is in front of it
            UnionRect(&strip, &strip, &r);
            places.push_back({b, image, r});
        } catch (...) {
        }
    }
    const int w = strip.right - strip.left, h = strip.bottom - strip.top;
    if (places.empty() || w > 8000 || h > 400) return;

    BITMAPINFO bi = {};
    bi.bmiHeader = {sizeof(bi.bmiHeader), w, -h, 1, 32, BI_RGB};
    BYTE* px = nullptr;
    bool ok = false;
    const HDC screen = GetDC(nullptr), dc = CreateCompatibleDC(screen);
    const HBITMAP bmp = CreateDIBSection(screen, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0);
    if (dc && bmp) {
        const auto old = SelectObject(dc, bmp);
        ok = BitBlt(dc, 0, 0, w, h, screen, strip.left, strip.top, SRCCOPY);
        GdiFlush();
        SelectObject(dc, old);
    }
    bool again = false;
    if (ok)
        for (const auto& [b, image, r] : places) {
            const auto& own = b->shown.px;
            int want = 0, got = 0;
            for (size_t i = 0; i < own.size(); i += 4) want += IsBright(&own[i]);
            for (int y = r.top - strip.top; y < r.bottom - strip.top; y++)
                for (int x = r.left - strip.left; x < r.right - strip.left; x++) got += IsBright(px + ((size_t)y * w + x) * 4);
            want = want * 100 / std::max(1, b->shown.w * b->shown.h);
            got = got * 100 / ((r.right - r.left) * (r.bottom - r.top));
            const bool blank = want >= 3 && got * 4 < want;
            if (g_report) Tell(*b, (L"on the screen " + std::to_wstring(got) + L"% of " + std::to_wstring(want) + (blank ? L"%, BLANK," : L"%, fine,")).c_str());
            if (!blank) {
                b->tries = 0;
            } else if (b->tries < 3) {
                b->tries++;
                again = true;
                try {
                    PutBack(*b, image);
                    Tell(*b, L"put back:");
                } catch (...) {
                }
            }
        }
    if (bmp) DeleteObject(bmp);
    if (dc) DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    if (again) CheckScreenSoon();
}

static wux::FrameworkElement ChildNamed(const wux::DependencyObject& parent, std::wstring_view name, int depth) {
    const int n = wuxm::VisualTreeHelper::GetChildrenCount(parent);
    for (int i = 0; i < n; i++) {
        const auto c = wuxm::VisualTreeHelper::GetChild(parent, i).try_as<wux::FrameworkElement>();
        if (!c) continue;
        if (c.Name() == name) return c;
        if (depth > 1)
            if (const auto r = ChildNamed(c, name, depth - 1)) return r;
    }
    return nullptr;
}

static void FindImage(Button& b) {
    if (b.image.get()) return;
    if (const auto element = b.element.get())
        if (const auto found = ChildNamed(element, L"Icon", 3))
            if (const auto image = found.try_as<wuxc::Image>()) b.image = image;
}

static std::shared_ptr<Button> Find(void* self) {
    winrt::Windows::Foundation::IUnknown object;
    winrt::copy_from_abi(object, (void**)self + 3);
    const auto element = object.try_as<wux::FrameworkElement>();
    if (!element) return nullptr;
    if (!g_barThread) {
        g_barThread = GetCurrentThreadId();
        g_dispatcher = element.Dispatcher();
    }
    if (g_barThread != GetCurrentThreadId()) return nullptr;

    auto& b = g_buttons[self];
    if (!b || b->element.get() != element) {
        b = std::make_shared<Button>();
        b->element = element;
        const std::weak_ptr<Button> weak = b;
        b->loadedToken = element.Loaded([weak](auto&&, auto&&) {  // also after a switch to another desktop
            try {
                if (const auto p = weak.lock(); p && !g_stopping) {
                    p->tries = 0;
                    FindImage(*p);
                    Check(*p);
                    CheckScreenSoon();
                }
            } catch (...) {
            }
        });
    }
    const auto result = b;
    FindImage(*result);
    if (g_buttons.size() > 60) std::erase_if(g_buttons, [](const auto& e) { return !e.second->element.get(); });
    return result;
}

// Icon(IRandomAccessStream) takes over the reference that is in *stream
using Icon_t = void(WINAPI*)(void* self, void** stream);
Icon_t Icon_Original;
void WINAPI Icon_Hook(void* self, void** stream) {
    IRandomAccessStream icon{nullptr};
    if (!g_stopping && stream && *stream) {
        try {
            IRandomAccessStream given{nullptr};
            winrt::copy_from_abi(given, *stream);
            icon = given.CloneStream();
        } catch (...) {
        }
    }
    Icon_Original(self, stream);
    if (g_stopping) return;
    try {
        if (const auto b = Find(self)) {
            b->icon = icon;
            b->tries = 0;
            if (icon) ShowIcon(*b);
            else GiveBack(*b);
            CheckScreenSoon();
        }
    } catch (...) {
    }
}

using UpdateVisualStates_t = void(WINAPI*)(void*);
UpdateVisualStates_t UpdateVisualStates_Original;
void WINAPI UpdateVisualStates_Hook(void* self) {
    UpdateVisualStates_Original(self);
    if (g_stopping || !self) return;
    try {
        if (const auto b = Find(self)) {
            Check(*b);
            CheckScreenSoon();
        }
    } catch (...) {
    }
}
static bool g_viewHooked = false;

static HMODULE ViewModule() {
    const HMODULE m = GetModuleHandleW(L"Taskbar.View.dll");
    return m ? m : GetModuleHandleW(L"ExplorerExtensions.dll");
}

static bool HookView(HMODULE m) {
    WindhawkUtils::SYMBOL_HOOK hooks[] = {
        {
            {LR"(public: void __cdecl winrt::Taskbar::implementation::TaskListButton::Icon(struct winrt::Windows::Storage::Streams::IRandomAccessStream))"},
            &Icon_Original,
            Icon_Hook,
        },
        {
            {LR"(private: void __cdecl winrt::Taskbar::implementation::TaskListButton::UpdateVisualStates(void))"},
            &UpdateVisualStates_Original,
            UpdateVisualStates_Hook,
        },
    };
    const bool ok = WindhawkUtils::HookSymbols(m, hooks, ARRAYSIZE(hooks));
    Report(ok ? L"watching the icons" : L"cannot watch the icons");
    return ok;
}

using LoadLibraryExW_t = decltype(&LoadLibraryExW);
LoadLibraryExW_t LoadLibraryExW_Original;
HMODULE WINAPI LoadLibraryExW_Hook(LPCWSTR name, HANDLE file, DWORD flags) {
    const HMODULE m = LoadLibraryExW_Original(name, file, flags);
    if (m && !g_viewHooked && !g_stopping && m == ViewModule()) {
        g_viewHooked = true;
        if (HookView(m)) Wh_ApplyHookOperations();
    }
    return m;
}

static void StartWatching() {
    if (const HMODULE m = ViewModule()) {
        g_viewHooked = true;
        HookView(m);  // without it the icons still get their tile
    } else if (void* f = (void*)GetProcAddress(GetModuleHandleW(L"kernelbase.dll"), "LoadLibraryExW")) {
        Wh_SetFunctionHook(f, (void*)LoadLibraryExW_Hook, (void**)&LoadLibraryExW_Original);
    }
}

static void StopWatching() {
    g_stopping = true;
    if (!g_dispatcher) return;
    // A look may still be going on, and it needs this code when it ends. So the code stays in memory.
    HMODULE self = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (LPCWSTR)&StopWatching, &self);
    const std::shared_ptr<void> done(CreateEventW(nullptr, TRUE, FALSE, nullptr), [](HANDLE h) { if (h) CloseHandle(h); });
    try {
        g_dispatcher.RunAsync(winrt::Windows::UI::Core::CoreDispatcherPriority::High, [done] {
            if (g_timer) KillTimer(nullptr, g_timer);
            if (g_calmTimer) KillTimer(nullptr, g_calmTimer);
            for (const auto& [key, b] : g_buttons) {
                try {
                    if (const auto e = b->element.get()) e.Loaded(b->loadedToken);
                    GiveBack(*b);
                } catch (...) {
                }
            }
            g_buttons.clear();
            SetEvent(done.get());
        });
        WaitForSingleObject(done.get(), 3000);
    } catch (...) {
    }
}

BOOL Wh_ModInit() {
    LoadSettings();
    StartWatching();
    return Wh_SetFunctionHook((void*)GetIconInfo, (void*)GetIconInfo_Hook, (void**)&GetIconInfo_Original) &&
           Wh_SetFunctionHook((void*)GetIconInfoExW, (void*)GetIconInfoExW_Hook, (void**)&GetIconInfoExW_Original);
}

void Wh_ModSettingsChanged() { LoadSettings(); }

void Wh_ModBeforeUninit() { StopWatching(); }

#endif  // DOCK_ICON_TEST
