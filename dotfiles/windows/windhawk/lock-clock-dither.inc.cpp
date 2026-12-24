// ---------------------------------------------------------------------------
// Dithered clock (local addition): dot-matrix digits that are solid at the top and melt into dots, with a red dithered
// shadow, in the style of the Fuji pictures. Drawn pixel by pixel in the screen's own pixels, so it stays sharp and needs no font.
// ---------------------------------------------------------------------------

[[clang::no_destroy]] wuxc::Image g_ditherImage{ nullptr };
[[clang::no_destroy]] wuxc::TextBlock g_ditherDateText{ nullptr };
double g_ditherScale = 1.0;
std::atomic<bool> g_ditherHurry{ true };  // no clock on the screen yet: look for the lock screen more often

static const char* const kDitherDigits[10] = {
    "0111110" "1111111" "1100011" "1100011" "1100011" "1100011" "1100011" "1100011" "1100011" "1111111" "0111110",
    "0011100" "0111100" "0001100" "0001100" "0001100" "0001100" "0001100" "0001100" "0001100" "0111110" "0111110",
    "0111110" "1111111" "0000011" "0000011" "0000011" "0111111" "1111110" "1100000" "1100000" "1111111" "1111111",
    "0111110" "1111111" "0000011" "0000011" "0011111" "0011111" "0000011" "0000011" "0000011" "1111111" "0111110",
    "1100011" "1100011" "1100011" "1100011" "1100011" "1111111" "0111111" "0000011" "0000011" "0000011" "0000011",
    "1111111" "1111111" "1100000" "1100000" "1111110" "1111111" "0000011" "0000011" "0000011" "1111111" "0111110",
    "0111110" "1111111" "1100000" "1100000" "1111110" "1111111" "1100011" "1100011" "1100011" "1111111" "0111110",
    "1111111" "1111111" "0000011" "0000011" "0000110" "0000110" "0001100" "0001100" "0011000" "0011000" "0011000",
    "0111110" "1111111" "1100011" "1100011" "0111110" "1111111" "1100011" "1100011" "1100011" "1111111" "0111110",
    "0111110" "1111111" "1100011" "1100011" "1100011" "1111111" "0111111" "0000011" "0000011" "1111111" "0111110" };

struct DitherPicture {
    int w = 0, h = 0, dotW = 0;
    std::vector<uint32_t> px;  // 0xAARRGGBB, premultiplied
};

// 8x8 ordered dithering, one step per 2 screen pixels, like the wallpaper
inline double DitherLimit(int x, int y) {
    static const int k[2][2] = { { 0, 2 }, { 3, 1 } };
    int v = 0;
    for (int bit = 0; bit < 3; bit++) v = v * 4 + k[(y / 2 >> bit) & 1][(x / 2 >> bit) & 1];
    return (v + 0.5) / 64.0;
}

DitherPicture DrawDitherTime(const std::wstring& time, int size) {
    const uint32_t kWhite = 0xFFF0F0F0, kWhiteBody = 0xFF2E2E30, kRed = 0xFFFF4D5A, kRedBody = 0xFF46181D, kShadow = 0xFF80262E;
    DitherPicture p;
    const int dw = std::max(4, (int)std::lround(size * 16.0 / 118.0 / 2.0) * 2);
    const int dh = std::max(4, (int)std::lround(dw * 0.75 / 2.0) * 2);
    int cols = 0;
    for (wchar_t c : time) cols += (c == L':' ? 2 : 7) + 2;
    cols -= 2;
    if (cols <= 0) return p;
    std::vector<uint8_t> dots(cols * 11, 0);  // 1 = digit, 2 = colon
    int at = 0;
    for (wchar_t c : time) {
        if (c == L':') {
            for (int row : { 3, 4, 7, 8 }) dots[row * cols + at] = dots[row * cols + at + 1] = 2;
            at += 4;
        } else if (c >= L'0' && c <= L'9') {
            const char* d = kDitherDigits[c - L'0'];
            for (int i = 0; i < 77; i++) if (d[i] == '1') dots[(i / 7) * cols + at + i % 7] = 1;
            at += 9;
        }
    }
    const int w = cols * dw, h = 11 * dh;
    p.dotW = dw;
    p.w = w + dw;  // room for the shadow
    p.h = h + dh;
    p.px.assign((size_t)p.w * p.h, 0);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        if (dots[(y / dh) * cols + x / dw] && 0.62 - 0.34 * y / h > DitherLimit(x, y)) p.px[(size_t)(y + dh) * p.w + x + dw] = kShadow;
    }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        const uint8_t dot = dots[(y / dh) * cols + x / dw];
        if (!dot) continue;
        const bool lit = 1.25 - 0.95 * y / h > DitherLimit(x, y);
        p.px[(size_t)y * p.w + x] = dot == 2 ? (lit ? kRed : kRedBody) : (lit ? kWhite : kWhiteBody);
    }
    return p;
}

void UpdateDitherClock(const SYSTEMTIME& st, int displayHour, bool is12h, bool secondChanged) {
    WCHAR text[16];
    swprintf_s(text, is12h ? L"%d:%02d" : L"%02d:%02d", displayHour, st.wMinute);
    if (g_ditherImage && g_timeCache.lastAnsiBanner != text) {
        const DitherPicture p = DrawDitherTime(text, g_settings.clockFontSize);
        if (p.w > 0) {
            wuxmi::WriteableBitmap made(p.w, p.h);
            const auto buffer = made.PixelBuffer();
            const size_t bytes = p.px.size() * sizeof(uint32_t);
            if (buffer.Capacity() >= bytes) {
                memcpy(buffer.data(), p.px.data(), bytes);
                made.Invalidate();
                g_ditherImage.Width(p.w / g_ditherScale);
                g_ditherImage.Height(p.h / g_ditherScale);
                g_ditherImage.Source(made);
            }
        }
        g_timeCache.lastAnsiBanner = text;
        if (g_ditherDateText) {
            WCHAR date[64] = { 0 };
            if (GetDateFormatW(LOCALE_USER_DEFAULT, 0, &st, L"ddd d MMM", date, ARRAYSIZE(date)) > 0) {
                CharLowerBuffW(date, (DWORD)wcslen(date));
                g_ditherDateText.Text(date);
            }
        }
    }
    if (g_ansiCursorTextBlock && secondChanged) g_ansiCursorTextBlock.Opacity(st.wSecond % 2 == 0 ? 1.0 : 0.0);
}

wux::UIElement BuildDitherClockElement() {
    wuxc::Grid root;
    root.Name(L"WindhawkDitherContainer");
    ApplyAlignmentAndMargin(root);
    root.UseLayoutRounding(true);
    g_ditherScale = 1.0;
    try {
        const double s = winrt::Windows::Graphics::Display::DisplayInformation::GetForCurrentView().RawPixelsPerViewPixel();
        if (s >= 0.5 && s <= 8.0) g_ditherScale = s;
    } catch (...) {}

    const auto side = g_settings.clockAlignment == L"right" ? wux::HorizontalAlignment::Right
        : (g_settings.clockAlignment == L"left" || g_settings.clockAlignment == L"bottomLeft") ? wux::HorizontalAlignment::Left
        : wux::HorizontalAlignment::Center;
    wuxc::StackPanel panel;
    panel.UseLayoutRounding(true);
    wuxc::Image image;
    image.Name(L"WindhawkDitherTime");
    image.Stretch(wuxm::Stretch::Fill);
    image.HorizontalAlignment(side);
    g_ditherImage = image;
    panel.Children().Append(image);

    if (g_settings.showDateCapsule) {
        const wuxm::FontFamily mono(L"Consolas");
        wuxc::StackPanel line;
        line.Orientation(wuxc::Orientation::Horizontal);
        line.HorizontalAlignment(side);
        // the shadow sticks out to the right of the digits: line up with the digits, not with the shadow
        const double shadow = std::max(4L, std::lround(g_settings.clockFontSize * 16.0 / 118.0 / 2.0) * 2) / g_ditherScale;
        line.Margin(wux::Thickness{ 0.0, 20.0, side == wux::HorizontalAlignment::Right ? shadow : 0.0, 0.0 });
        wuxc::TextBlock date;
        date.Name(L"WindhawkDitherDate");
        date.FontFamily(mono);
        date.FontSize(22.0);
        date.Foreground(wuxm::SolidColorBrush(wu::ColorHelper::FromArgb(255, 170, 170, 174)));
        line.Children().Append(date);
        g_ditherDateText = date;
        wuxs::Rectangle gap;
        gap.Width(12.0);
        line.Children().Append(gap);
        wuxc::TextBlock cursor;
        cursor.FontFamily(mono);
        cursor.FontSize(22.0);
        cursor.Text(L"\u2588");
        cursor.Foreground(wuxm::SolidColorBrush(wu::ColorHelper::FromArgb(255, 255, 77, 90)));
        line.Children().Append(cursor);
        g_ansiCursorTextBlock = cursor;
        panel.Children().Append(line);
    }
    root.Children().Append(panel);
    UpdateTimeAndDate();
    return root;
}

