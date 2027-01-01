// A soft light around the edges of the screen when a timer is over, at the call to prayer and for reminders. Clicks go
// through it, and it goes by itself. It is painted once; after that Windows only makes it stronger and weaker.
#include "core.h"

static constexpr UINT_PTR T_HALO = 423;
static vector<HWND> strips;
static ULONGLONG since = 0;
static float lasts = 6;
static const char* const keys_[] = {"halo.timer", "halo.pray", "halo.remind", "halo.soon"};

static float strength(int x, int y, int w, int h, float t) { // 1 at the edge, 0 where it ends; round in the corners
    float a = (float)std::min(x, w - 1 - x), b = (float)std::min(y, h - 1 - y), d = std::min(a, b);
    if (a < t && b < t) d = std::max(0.f, t - std::sqrt((t - a) * (t - a) + (t - b) * (t - b)));
    return d >= t ? 0 : 1 - d / t;
}
static float swell(float at, float all) { // how strong it is after so many seconds
    if (at < 0 || at >= all) return 0;
    float in = std::min(1.f, at / .7f), out = std::min(1.f, (all - at) / 1.2f), wave = .72f + .28f * cosf((at - .7f) * 2.6f);
    return in * in * (3 - 2 * in) * out * out * (3 - 2 * out) * wave;
}
static bool strip(const RECT& m, RECT r, float t, Col c, float most) {
    static ATOM cls = 0;
    if (!cls) {
        WNDCLASSW k{};
        k.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT { return m == WM_NCHITTEST ? HTTRANSPARENT : DefWindowProcW(h, m, w, l); };
        k.hInstance = GetModuleHandleW(nullptr), k.lpszClassName = L"BarqHalo", cls = RegisterClassW(&k);
    }
    int w = r.right - r.left, h = r.bottom - r.top, W = m.right - m.left, H = m.bottom - m.top, x0 = r.left - m.left, y0 = r.top - m.top;
    if (w < 1 || h < 1) return false;
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
    unsigned* p = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&p, nullptr, 0);
    if (!b) return DeleteDC(dc), false;
    unsigned table[1025];
    for (int i = 0; i <= 1024; ++i) {
        float v = i / 1024.f, a = std::min(1.f, (std::pow(v, 2.4f) * .72f + (v > .97f ? (v - .97f) / .03f * .28f : 0)) * most);
        auto part = [&](float q) { return (unsigned)std::lround(std::clamp(q * a, 0.f, 1.f) * 255); };
        table[i] = part(1) << 24 | part(c.r) << 16 | part(c.g) << 8 | part(c.b);
    }
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { // between the corners a line has one strength all along
        unsigned* q = p + (size_t)y * w + x;
        int X = x0 + x, Y = y0 + y;
        *q = X > t && X < W - 1 - t && x && X - 1 > t && std::min(Y, H - 1 - Y) < t ? q[-1] : Y > t && Y < H - 1 - t && y && Y - 1 > t ? q[-w] : table[(int)(strength(X, Y, W, H, t) * 1024)];
    }
    HWND n = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST, L"BarqHalo", L"", WS_POPUP, r.left, r.top, w, h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    HGDIOBJ old = SelectObject(dc, b);
    POINT src{}, dst{r.left, r.top};
    SIZE z{w, h};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 0, AC_SRC_ALPHA};
    bool ok = n && UpdateLayeredWindow(n, nullptr, &dst, &z, dc, &src, 0, &bf, ULW_ALPHA);
    SelectObject(dc, old), DeleteObject(b), DeleteDC(dc); // Windows has its own copy now
    if (!ok) { if (n) DestroyWindow(n); return false; }
    strips.push_back(n);
    return true;
}
void halo_end() {
    KillTimer(host, T_HALO);
    for (HWND h : strips) DestroyWindow(h);
    strips.clear();
}
static bool glow(float v) { // only its strength
    BLENDFUNCTION bf{AC_SRC_OVER, 0, (BYTE)std::lround(std::clamp(v, 0.f, 1.f) * 255), AC_SRC_ALPHA};
    bool ok = true;
    for (HWND h : strips) ok &= UpdateLayeredWindow(h, nullptr, nullptr, nullptr, nullptr, nullptr, 0, &bf, ULW_ALPHA) != 0;
    return ok;
}
static void CALLBACK breathe(HWND, UINT, UINT_PTR, DWORD) {
    float at = (GetTickCount64() - since) / 1000.f;
    if (at >= lasts) return halo_end();
    glow(swell(at, lasts));
}
static Col colour(int which) {
    if (cfg.s("halo.colour", L"own") == L"accent") return th.accent;
    return which == HALO_TIMER ? rgb(0x4aa8ff) : which == HALO_REMIND ? rgb(0xffa62b) : rgb(0x2fd08a);
}
void halo(int which, bool sure) {
    if (demo || (!sure && (!cfg.b("halo.on", true) || !cfg.b(keys_[which], which != HALO_SOON)))) return;
    halo_end();
    auto chosen = cfg.list("halo.screens");
    float t = std::clamp(cfg.f("halo.wide", 90), 20.f, 260.f), most = std::clamp(cfg.f("halo.much", .8f), .1f, 1.f);
    for (HMONITOR m : screens_all()) {
        if (!chosen.empty() && std::find(chosen.begin(), chosen.end(), mon_name(m)) == chosen.end()) continue;
        if (!sure && !cfg.b("halo.game", false) && full_screen(m)) continue; // the game, or the film, stays as it is
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        const RECT& r = mi.rcMonitor;
        int k = std::min((int)(t * dpi_of(m)), (int)std::min(r.right - r.left, r.bottom - r.top) / 3);
        Col c = colour(which);
        strip(r, {r.left, r.top, r.right, r.top + k}, (float)k, c, most), strip(r, {r.left, r.bottom - k, r.right, r.bottom}, (float)k, c, most);
        strip(r, {r.left, r.top + k, r.left + k, r.bottom - k}, (float)k, c, most), strip(r, {r.right - k, r.top + k, r.right, r.bottom - k}, (float)k, c, most);
    }
    if (strips.empty()) return;
    since = GetTickCount64(), lasts = std::clamp(cfg.f("halo.sec", 6), 2.f, 30.f);
    for (HWND h : strips) ShowWindow(h, SW_SHOWNOACTIVATE);
    SetTimer(host, T_HALO, 33, breathe);
}
void halo_rows(Surface& u, Rows& s) {
    s.head(T(L"Glow around the screen", L"هالة حوالين الشاشة"));
    s.sw(T(L"Glow at the edges", L"هالة على الأطراف"), T(L"A soft light that says something is due, and goes by itself. Clicks go through it.", L"ضو خفيف بيقول إنه في إشي حان وقته، وبيروح لحاله. والكليك بيمرق من خلاله."), "halo.on", true);
    if (!cfg.b("halo.on", true)) return;
    static const struct { const wchar_t *en, *arb; } l[] = {{L"When a timer is over", L"لما يخلص مؤقت"}, {L"At the call to prayer and the iqamah", L"وقت الأذان والإقامة"}, {L"For a reminder", L"للتذكير"}, {L"Shortly before a prayer", L"قبل الصلاة بشوي"}};
    for (int i = 0; i < HALOS; ++i) {
        float y = s.y;
        s.sw(T(l[i].en, l[i].arb), L"", keys_[i], i != HALO_SOON);
        u.iconbtn(id("halotry", i), {s.x + s.w - 110, y + (s.y - y - 8) / 2 - 16, 34, 34}, 0xE768, [i] { halo(i, true); }, T(L"Look at it", L"شوفها"), 13);
    }
    s.pick(T(L"Colour", L"اللون"), L"", "halo.colour", L"own", {{L"own", T(L"One for each", L"لكل إشي لونه")}, {L"accent", T(L"As in Barq", L"زي لون برق")}});
    s.num(T(L"How strong", L"قديش قوية"), L"", "halo.much", .1f, 1, .8f, L"%.0f%%", .05f, 100);
    s.num(T(L"How wide", L"قديش عريضة"), L"", "halo.wide", 20, 260, 90, L"%.0f", 10);
    s.num(T(L"How long", L"قديش بتضل"), T(L"Seconds", L"ثواني"), "halo.sec", 2, 30, 6, L"%.0f");
    screens_row(u, s, T(L"Which screens", L"أي شاشات"), T(L"As they stand on your desk", L"زي ما هم على مكتبك"), "halo.screens", true);
    s.sw(T(L"Also over games and films", L"كمان فوق الألعاب والأفلام"), T(L"In windowed full screen. Others are never covered.", L"اللي بوضع ملء الشاشة بنافذة. الباقي ما بتطلع فوقه."), "halo.game", false);
}
bool selftest_halo() {
    bool ok = swell(0, 6) == 0 && swell(6, 6) == 0 && swell(-1, 6) == 0 && swell(1, 6) > .5f;
    for (float a : {2.f, 6.f, 30.f}) for (float t = 0; t < a; t += .033f) { float v = swell(t, a), w = swell(t + .033f, a); ok &= v >= 0 && v <= 1.001f && std::abs(v - w) < .12f; } // no jumps
    const int W = 1920, H = 1080;
    for (float t : {20.f, 90.f, 260.f}) {
        ok &= strength(0, 500, W, H, t) > .99f && strength(W - 1, 500, W, H, t) > .99f && strength(900, H - 1, W, H, t) > .99f && strength(W / 2, H / 2, W, H, t) == 0 && strength(0, 0, W, H, t) == 1;
        for (int x = 0; x < 400; ++x) ok &= std::abs(strength(x, (int)t - 1, W, H, t) - strength(x, (int)t, W, H, t)) < .08f; // the strips meet without a seam
    }
    return ok;
}
#ifdef BARQ_PROF
static void picture(int which) { // as it would look over grey, for the eye
    const int W = 960, H = 540;
    Col c = colour(which);
    string b(54 + W * H * 4, 0);
    *(WORD*)&b[0] = 0x4d42, *(DWORD*)&b[2] = (DWORD)b.size(), *(DWORD*)&b[10] = 54, *(DWORD*)&b[14] = 40, *(int*)&b[18] = W, *(int*)&b[22] = -H, *(WORD*)&b[26] = 1, *(WORD*)&b[28] = 32;
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float v = strength(x * 2, y * 2, W * 2, H * 2, 90), a = std::min(1.f, (std::pow(v, 2.4f) * .72f + (v > .97f ? (v - .97f) / .03f * .28f : 0)) * .8f);
        for (int k = 0; k < 3; ++k) b[54 + (y * W + x) * 4 + k] = (char)(int)(((k == 0 ? c.b : k == 1 ? c.g : c.r) * a + .22f * (1 - a)) * 255);
    }
    write_file(data_dir() + L"\\halo.bmp", b);
}
void test_halo(int n) { // the kind; 100 more: also how long it takes, and whether its strength changes
    picture(n % 100);
    LARGE_INTEGER f, a, b;
    QueryPerformanceFrequency(&f), QueryPerformanceCounter(&a);
    halo(n % 100, true), QueryPerformanceCounter(&b);
    LARGE_INTEGER c, d;
    QueryPerformanceCounter(&c);
    bool ok = glow(.7f);
    QueryPerformanceCounter(&d);
    write_file(data_dir() + L"\\halo.txt", utf8(fmt(L"%d strips, made in %.1f ms, strength %d in %.2f ms", (int)strips.size(), (b.QuadPart - a.QuadPart) * 1e3 / f.QuadPart, ok, (d.QuadPart - c.QuadPart) * 1e3 / f.QuadPart)));
}
#endif
