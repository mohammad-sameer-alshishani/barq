// Small helpers: text and colours from the screen, places of windows, batteries, time in games.
#include "core.h"
#include <cfgmgr32.h>
#include <initguid.h>
#include <devpkey.h>

// ================================================================ text or a colour from the screen
// The screens are frozen into one picture. It is gone again as soon as something was chosen,
// and it never leaves this PC: the text is read by Windows itself.
struct Lens {
    HWND h = nullptr;
    int mode = 0; // 0 text, 1 colour
    RECT v{};
    HDC mem = nullptr;
    HBITMAP bmp = nullptr;
    uint32_t* px = nullptr;
    POINT a{}, p{-9999, -9999};
    bool down = false;
    int w() const { return v.right - v.left; }
    int hh() const { return v.bottom - v.top; }
    RECT sel() const { return {std::min(a.x, p.x), std::min(a.y, p.y), std::max(a.x, p.x), std::max(a.y, p.y)}; }
    uint32_t at(int x, int y) const { return x < 0 || y < 0 || x >= w() || y >= hh() ? 0 : px[(size_t)y * w() + x] & 0xffffff; }
    RECT box() const { // the magnifier stays on the screen
        int x = p.x + 24, y = p.y + 24;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromPoint({p.x + v.left, p.y + v.top}, MONITOR_DEFAULTTONEAREST), &mi);
        if (x + 170 > mi.rcMonitor.right - v.left) x = p.x - 194;
        if (y + 206 > mi.rcMonitor.bottom - v.top) y = p.y - 230;
        return {x, y, x + 170, y + 206};
    }
};
static Lens* lens = nullptr;
static COLORREF cr(Col c) { return RGB((int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255)); }
static HFONT ui_font(int size, int weight) { return CreateFontW(-size, 0, 0, 0, weight, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); }

wstring colour_text(uint32_t c, const wstring& form) {
    int r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
    if (form == L"rgb") return fmt(L"rgb(%d, %d, %d)", r, g, b);
    if (form == L"hsl") {
        float R = r / 255.f, G = g / 255.f, B = b / 255.f, hi = std::max({R, G, B}), lo = std::min({R, G, B}), l = (hi + lo) / 2, d = hi - lo, h = 0, s = 0;
        if (d > 0) {
            s = d / (1 - std::abs(2 * l - 1));
            h = hi == R ? std::fmod((G - B) / d + 6, 6.f) : hi == G ? (B - R) / d + 2 : (R - G) / d + 4;
        }
        return fmt(L"hsl(%.0f, %.0f%%, %.0f%%)", h * 60, s * 100, l * 100);
    }
    return fmt(L"#%02X%02X%02X", r, g, b);
}
static void lens_close() {
    if (!lens) return;
    Lens* l = lens;
    lens = nullptr;
    DestroyWindow(l->h), DeleteDC(l->mem), DeleteObject(l->bmp);
    delete l;
}
static void label(HDC dc, RECT r, const wstring& t, int size, COLORREF back) {
    HBRUSH b = CreateSolidBrush(back);
    FillRect(dc, &r, b), DeleteObject(b);
    HFONT f = ui_font(size, 600), old = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT), SetTextColor(dc, RGB(245, 245, 250));
    DrawTextW(dc, t.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | (ar ? DT_RTLREADING : 0));
    SelectObject(dc, old), DeleteObject(f);
}
static void lens_paint(Lens* l, HDC dc, RECT d) {
    int w = d.right - d.left, h = d.bottom - d.top;
    HDC m = CreateCompatibleDC(dc);
    HBITMAP b = CreateCompatibleBitmap(dc, w, h), old = (HBITMAP)SelectObject(m, b);
    BitBlt(m, 0, 0, w, h, l->mem, d.left, d.top, SRCCOPY);
    SetViewportOrgEx(m, -d.left, -d.top, nullptr);
    if (l->mode == 0) {
        HDC k = CreateCompatibleDC(dc);
        HBITMAP one = CreateCompatibleBitmap(dc, 1, 1), was = (HBITMAP)SelectObject(k, one);
        SetPixel(k, 0, 0, 0);
        AlphaBlend(m, d.left, d.top, w, h, k, 0, 0, 1, 1, {AC_SRC_OVER, 0, 110, 0});
        SelectObject(k, was), DeleteObject(one), DeleteDC(k);
        if (l->down) {
            RECT s = l->sel();
            BitBlt(m, s.left, s.top, s.right - s.left, s.bottom - s.top, l->mem, s.left, s.top, SRCCOPY);
            HBRUSH e = CreateSolidBrush(cr(th.accent));
            for (int i = 1; i <= 2; ++i) { RECT q{s.left - i, s.top - i, s.right + i, s.bottom + i}; FrameRect(m, &q, e); }
            DeleteObject(e);
        }
    } else if (l->p.x > -9000) {
        RECT q = l->box();
        HBRUSH e = CreateSolidBrush(RGB(20, 20, 26)), f = CreateSolidBrush(RGB(255, 255, 255));
        FillRect(m, &q, e);
        SetStretchBltMode(m, COLORONCOLOR);
        StretchBlt(m, q.left + 3, q.top + 3, 165, 165, l->mem, l->p.x - 7, l->p.y - 7, 15, 15, SRCCOPY);
        RECT c{q.left + 3 + 77, q.top + 3 + 77, q.left + 3 + 88, q.top + 3 + 88};
        FrameRect(m, &c, e);
        InflateRect(&c, 1, 1), FrameRect(m, &c, f);
        uint32_t v = l->at(l->p.x, l->p.y);
        RECT sw{q.left + 10, q.top + 177, q.left + 32, q.top + 199};
        HBRUSH s = CreateSolidBrush(RGB(v >> 16 & 255, v >> 8 & 255, v & 255));
        label(m, {q.left + 34, q.top + 170, q.right - 2, q.bottom - 2}, colour_text(v, cfg.s("pick.form", L"hex")), 14, RGB(20, 20, 26));
        FillRect(m, &sw, s);
        for (HBRUSH x : {e, f, s}) DeleteObject(x);
    }
    if (!l->down) { // what to do, on every screen
        struct Q { Lens* l; HDC m; } q{l, m};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, LPRECT r, LPARAM p) -> BOOL {
            auto& q = *(Q*)p;
            int cx = (r->left + r->right) / 2 - q.l->v.left, y = r->top - q.l->v.top + 40;
            label(q.m, {cx - 210, y, cx + 210, y + 38}, q.l->mode ? T(L"Click a colour to copy it  ·  Esc to cancel", L"اكبس على اللون لينتسخ  ·  Esc للإلغاء") : T(L"Drag over the text  ·  Esc to cancel", L"اسحب فوق النص  ·  Esc للإلغاء"), 14, RGB(20, 20, 26));
            return TRUE;
        }, (LPARAM)&q);
    }
    SetViewportOrgEx(m, 0, 0, nullptr);
    BitBlt(dc, d.left, d.top, w, h, m, 0, 0, SRCCOPY);
    SelectObject(m, old), DeleteObject(b), DeleteDC(m);
}
static void text_read(wstring t) {
    if (t.empty()) { note_say({L"", 0xE8D2, T(L"No text found there", L"ما لقيت نص هون"), T(L"Try a larger area", L"جرّب مساحة أكبر")}, 3000); return; }
    clip_use(t, false);
    wstring one = t.substr(0, 60);
    for (auto& c : one) if (c < 32) c = L' ';
    note_say({L"", 0xE8D2, T(L"Text copied", L"انتسخ النص"), one}, 4000);
}
void text_from(vector<uint32_t> px, int w, int h) { // small letters are read far better when the picture is enlarged
    if (px.size() != (size_t)w * h || w < 1 || h < 1) return;
    int k = h < 60 && w < 800 ? 3 : w < 1300 && h < 900 ? 2 : 1;
    if (k > 1) {
        vector<uint32_t> o((size_t)w * k * h * k);
        for (int y = 0; y < h * k; ++y) for (int x = 0; x < w * k; ++x) { // between the dots
            float fx = std::clamp((x + .5f) / k - .5f, 0.f, w - 1.f), fy = std::clamp((y + .5f) / k - .5f, 0.f, h - 1.f);
            int x0 = (int)fx, y0 = (int)fy, x1 = std::min(x0 + 1, w - 1), y1 = std::min(y0 + 1, h - 1);
            unsigned a = px[(size_t)y0 * w + x0], b = px[(size_t)y0 * w + x1], c = px[(size_t)y1 * w + x0], d = px[(size_t)y1 * w + x1], r = 0xff000000;
            for (int s : {0, 8, 16}) {
                float t = (a >> s & 255) * (1 - fx + x0) + (b >> s & 255) * (fx - x0), u = (c >> s & 255) * (1 - fx + x0) + (d >> s & 255) * (fx - x0);
                r |= (unsigned)std::lround(t * (1 - fy + y0) + u * (fy - y0)) << s;
            }
            o[(size_t)y * w * k + x] = r;
        }
        px = std::move(o), w *= k, h *= k;
    }
    read_text(std::move(px), w, h, text_read);
}
static void lens_text(Lens* l) { // cut out, enlarged: small letters are read far better that way
    RECT s = l->sel();
    int w = s.right - s.left, h = s.bottom - s.top;
    if (w < 6 || h < 6) return lens_close();
    int k = h < 60 && w < 800 ? 3 : w < 1300 && h < 900 ? 2 : 1, m = 24;
    int W = w * k + 2 * m, H = h * k + 2 * m;
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB}};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0), old = (HBITMAP)SelectObject(dc, b);
    vector<uint32_t> px;
    if (bits) {
        uint32_t edge = l->at(s.left, s.top);
        RECT all{0, 0, W, H};
        HBRUSH e = CreateSolidBrush(RGB(edge >> 16 & 255, edge >> 8 & 255, edge & 255));
        FillRect(dc, &all, e), DeleteObject(e);
        SetStretchBltMode(dc, HALFTONE), SetBrushOrgEx(dc, 0, 0, nullptr);
        StretchBlt(dc, m, m, w * k, h * k, l->mem, s.left, s.top, w, h, SRCCOPY);
        GdiFlush();
        px.assign((uint32_t*)bits, (uint32_t*)bits + (size_t)W * H);
        for (auto& x : px) x |= 0xff000000;
    }
    SelectObject(dc, old), DeleteObject(b), DeleteDC(dc);
    lens_close();
    read_text(std::move(px), W, H, text_read);
}
static LRESULT CALLBACK lens_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Lens* q = lens;
    if (!q || q->h != h) return DefWindowProcW(h, m, w, l);
    auto redraw = [&](RECT r) { InflateRect(&r, 4, 4), InvalidateRect(h, &r, FALSE); };
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT p;
        HDC dc = BeginPaint(h, &p);
        if (p.rcPaint.right > p.rcPaint.left && p.rcPaint.bottom > p.rcPaint.top) lens_paint(q, dc, p.rcPaint);
        EndPaint(h, &p);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT n{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (q->mode) { redraw(q->box()), q->p = n, redraw(q->box()); return 0; }
        if (q->down) redraw(q->sel()), q->p = n, redraw(q->sel());
        return 0;
    }
    case WM_LBUTTONDOWN:
        q->a = q->p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if (q->mode) {
            uint32_t v = q->at(q->p.x, q->p.y);
            wstring t = colour_text(v, cfg.s("pick.form", L"hex"));
            lens_close(), clip_use(t, false);
            note_say({L"", 0, L"\u200E" + t + L"\u200E", T(L"Colour copied", L"انتسخ اللون"), rgb(v)}, 4000);
            return 0;
        }
        q->down = true, SetCapture(h), InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP:
        if (q->down) { q->p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}, q->down = false; ReleaseCapture(); lens_text(q); }
        return 0;
    case WM_RBUTTONUP: lens_close(); return 0;
    case WM_KEYDOWN: {
        if (w == VK_ESCAPE) { lens_close(); return 0; }
        POINT p; // one pixel at a time
        GetCursorPos(&p);
        if (w == VK_LEFT) --p.x; else if (w == VK_RIGHT) ++p.x; else if (w == VK_UP) --p.y; else if (w == VK_DOWN) ++p.y; else return 0;
        SetCursorPos(p.x, p.y);
        return 0;
    }
    case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) lens_close(); return 0;
    case WM_CLOSE: lens_close(); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void lens_open(int mode) {
    if (lens) { lens_close(); return; }
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = lens_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqLens", c.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        RegisterClassW(&c), cls = true;
    }
    auto* l = new Lens;
    l->mode = mode;
    l->v = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
    l->v.right = l->v.left + GetSystemMetrics(SM_CXVIRTUALSCREEN), l->v.bottom = l->v.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), l->w(), -l->hh(), 1, 32, BI_RGB}};
    HDC sc = GetDC(nullptr);
    l->mem = CreateCompatibleDC(sc);
    l->bmp = CreateDIBSection(l->mem, &bi, DIB_RGB_COLORS, (void**)&l->px, nullptr, 0);
    if (!l->bmp) { DeleteDC(l->mem), ReleaseDC(nullptr, sc), delete l; return; }
    SelectObject(l->mem, l->bmp);
    BitBlt(l->mem, 0, 0, l->w(), l->hh(), sc, l->v.left, l->v.top, SRCCOPY);
#ifdef BARQ_PROF // for tests: a stage nobody sees has no picture of its own
    if (string t = read_file(data_dir() + L"\\lens.txt"); !t.empty()) {
        HGDIOBJ f = SelectObject(l->mem, CreateFontW(-18, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"));
        RECT r{2000, 300, 2700, 520};
        HBRUSH b = CreateSolidBrush(RGB(0xf4, 0xf1, 0xe8));
        FillRect(l->mem, &r, b), DeleteObject(b), SetBkMode(l->mem, TRANSPARENT);
        r = {2020, 320, 2680, 500};
        wstring w = wide(t);
        bool a = w[0] > 0x600;
        DrawTextW(l->mem, w.c_str(), -1, &r, a ? DT_RTLREADING | DT_RIGHT : DT_LEFT);
        DeleteObject(SelectObject(l->mem, f));
    }
#endif
    GdiFlush(), ReleaseDC(nullptr, sc);
    lens = l;
    l->h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"BarqLens", L"Barq", WS_POPUP, l->v.left, l->v.top, l->w(), l->hh(), nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    POINT p;
    GetCursorPos(&p);
    if (mode) l->p = {p.x - l->v.left, p.y - l->v.top};
    ShowWindow(l->h, SW_SHOW);
    activate(l->h);
}
void lens_soon(int mode) { // after the panel it was started from is gone
    static int want;
    want = mode, panels_close();
    SetTimer(host, 90, 260, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), lens_open(want); });
}

// ================================================================ places of windows
vector<Layout> layouts;
static wstring file() { return data_dir() + L"\\windows.txt"; }
wstring mon_name(HMONITOR m) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(m, &mi);
    return mi.szDevice;
}
static HMONITOR mon_find(const wstring& name) {
    struct Q { const wstring& n; HMONITOR m; } q{name, nullptr};
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM l) -> BOOL { auto& q = *(Q*)l; if (mon_name(m) == q.n) q.m = m; return TRUE; }, (LPARAM)&q);
    return q.m;
}
vector<Layout> layouts_parse(const wstring& all) {
    vector<Layout> v;
    for (auto& raw : split(all, L'\n')) {
        wstring l = trim(raw);
        if (l.size() > 1 && l[0] == L'#') { v.push_back({trim(l.substr(1))}); continue; }
        auto f = split(l, L'|');
        Place p;
        if (v.empty() || f.size() < 4 || swscanf_s(f[2].c_str(), L"%d,%ld,%ld,%ld,%ld", &p.show, &p.r.left, &p.r.top, &p.r.right, &p.r.bottom) != 5) continue;
        p.key = f[0], p.mon = f[1], p.title = f[3], v.back().v.push_back(p);
    }
    return v;
}
wstring layouts_write(const vector<Layout>& v) {
    wstring o;
    auto clean = [](wstring s) { for (auto& c : s) if (c == L'|' || c < 32) c = L' '; return s = trim(s), s.empty() ? wstring(L"-") : s; };
    for (auto& l : v) {
        o += L"#" + clean(l.name) + L"\n";
        for (auto& p : l.v) o += clean(p.key) + L"|" + clean(p.mon) + L"|" + fmt(L"%d,%d,%d,%d,%d", p.show, p.r.left, p.r.top, p.r.right, p.r.bottom) + L"|" + clean(p.title) + L"\n";
    }
    return o;
}
void layouts_load() { layouts = layouts_parse(wide(read_file(file()))); }
static void layouts_save() { write_file(file(), utf8(layouts_write(layouts))); settings_touch(); }
Place place_of(const Win& w) {
    WINDOWPLACEMENT k{sizeof k};
    if (!GetWindowPlacement(w.h, &k)) return {};
    Place p{w.key, mon_name(w.mon), w.title, w.min ? 2 : IsZoomed(w.h) ? 3 : 1, k.rcNormalPosition};
    if (p.show == 1) GetWindowRect(w.h, &p.r); // a window snapped to one half says something else as its normal place
    return p;
}
bool place_put(const Win& w, const Place& p) {
    HMONITOR m = mon_find(p.mon);
    if (!m) return false;
    bool big = IsZoomed(w.h);
    if (p.show == 1) {
        if (big || IsIconic(w.h)) ShowWindowAsync(w.h, SW_SHOWNOACTIVATE);
        // twice: the first move may change the scale of the window
        for (int n = 0; n < 2; ++n) SetWindowPos(w.h, nullptr, p.r.left, p.r.top, p.r.right - p.r.left, p.r.bottom - p.r.top, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
        return true;
    }
    MONITORINFO main{sizeof main}, mi{sizeof mi};
    GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &main);
    int ox = main.rcWork.left - main.rcMonitor.left, oy = main.rcWork.top - main.rcMonitor.top; // normal places are counted from the free area
    WINDOWPLACEMENT k{sizeof k};
    GetWindowPlacement(w.h, &k);
    RECT r = p.r;
    GetMonitorInfoW(m, &mi);
    if (MonitorFromPoint({(r.left + r.right) / 2 + ox, (r.top + r.bottom) / 2 + oy}, MONITOR_DEFAULTTONEAREST) != m)
        OffsetRect(&r, (mi.rcWork.left + mi.rcWork.right) / 2 - (r.left + r.right) / 2 - ox, (mi.rcWork.top + mi.rcWork.bottom) / 2 - (r.top + r.bottom) / 2 - oy);
    k.rcNormalPosition = r, k.flags = WPF_ASYNCWINDOWPLACEMENT;
    if (!big || w.mon != m) k.showCmd = SW_SHOWNOACTIVATE, SetWindowPlacement(w.h, &k);
    if (p.show == 3) ShowWindowAsync(w.h, SW_MAXIMIZE);
    else k.showCmd = SW_SHOWMINNOACTIVE, SetWindowPlacement(w.h, &k);
    return true;
}
void layout_keep(wstring name) {
    wins_refresh();
    name = trim(name);
    if (name.empty()) name = fmt(T(L"Layout %d", L"ترتيب %d"), (int)layouts.size() + 1);
    Layout l{name};
    for (auto& w : wins) if (Place p = place_of(w); !p.key.empty()) l.v.push_back(p);
    size_t n = l.v.size();
    std::erase_if(layouts, [&](auto& x) { return x.name == name; });
    layouts.insert(layouts.begin(), l), layouts_save();
    note_say({L"", 0xE7C4, fmt(T(L"\"%s\" saved", L"انحفظ \"%s\""), name.c_str()), fmt(T(L"%d windows", L"%d نافذة"), (int)n), {0, 0, 0, 0}, true}, 3500);
}
void layout_drop(size_t i) { if (i < layouts.size()) layouts.erase(layouts.begin() + i), layouts_save(); }
void layout_apply(size_t i) {
    if (i >= layouts.size()) return;
    wins_refresh();
    HWND front = fg;
    vector<HWND> used;
    int done = 0, missing = 0;
    auto free_ = [&](HWND h) { return std::find(used.begin(), used.end(), h) == used.end(); };
    for (auto& p : layouts[i].v) {
        const Win* w = nullptr;
        for (auto& x : wins) if (x.key == p.key && free_(x.h) && (!w || x.title == p.title)) { w = &x; if (x.title == p.title) break; }
        if (!w || !place_put(*w, p)) { ++missing; continue; }
        used.push_back(w->h), ++done;
    }
    if (front) activate(front);
    wstring sub = missing ? fmt(T(L"%d windows, %d not open now", L"%d نافذة، و%d مش مفتوحة هسا"), done, missing) : fmt(T(L"%d windows", L"%d نافذة"), done);
    note_say({L"", 0xE7C4, layouts[i].name, sub, {0, 0, 0, 0}, true}, 3000);
}
void layout_menu(POINT p) {
    vector<std::pair<int, wstring>> v;
    for (size_t i = 0; i < layouts.size() && i < 9; ++i) v.push_back({(int)i + 10, layouts[i].name});
    if (!v.empty()) v.push_back({0, L""});
    v.push_back({1, T(L"Save the windows as they are now", L"احفظ النوافذ زي ما هي هسا")}), v.push_back({2, T(L"Change the list", L"تعديل القائمة")});
    int c = popup(host, p, v);
    if (c == 1) layout_keep(L"");
    else if (c == 2) settings_open(L"wins");
    else if (c >= 10) layout_apply(c - 10);
}

// ================================================================ batteries
vector<Battery> bats;
static const DEVPROPKEY bat_key = {{0x104EA319, 0x6EE2, 0x4701, {0xBD, 0x47, 0x8D, 0xDB, 0xF4, 0x25, 0xBB, 0xE5}}, 2};
static const DEVPROPKEY bt_connected = {{0x83DA6326, 0x97A6, 0x4088, {0x94, 0x53, 0xA1, 0x92, 0x3F, 0x57, 0x3B, 0x29}}, 15};
template <class V> static bool dev_get(DEVINST d, const DEVPROPKEY& k, DEVPROPTYPE want, V& out) {
    DEVPROPTYPE t = 0;
    ULONG n = sizeof out;
    return CM_Get_DevNode_PropertyW(d, &k, &t, (BYTE*)&out, &n, 0) == CR_SUCCESS && t == want;
}
void bats_read() { // Bluetooth devices tell Windows their charge; Windows keeps it with the device
    if (demo) return;
    bg([] {
        struct Dev { GUID box; wstring name; int pct = -1; bool on = false, main = false; };
        vector<Dev> v;
        for (const wchar_t* from : {L"BTHENUM", L"BTHLE", L"BTHLEDevice"}) {
            ULONG n = 0;
            const ULONG fl = CM_GETIDLIST_FILTER_ENUMERATOR | CM_GETIDLIST_FILTER_PRESENT;
            if (CM_Get_Device_ID_List_SizeW(&n, from, fl) != CR_SUCCESS || n < 2) continue;
            vector<wchar_t> ids(n);
            if (CM_Get_Device_ID_ListW(from, ids.data(), n, fl) != CR_SUCCESS) continue;
            for (wchar_t* s = ids.data(); *s; s += wcslen(s) + 1) {
                DEVINST d;
                Dev x;
                BYTE pct = 0;
                DEVPROP_BOOLEAN on = 0;
                wchar_t name[128]{};
                if (CM_Locate_DevNodeW(&d, s, CM_LOCATE_DEVNODE_NORMAL) != CR_SUCCESS || !dev_get(d, DEVPKEY_Device_ContainerId, DEVPROP_TYPE_GUID, x.box)) continue;
                if (dev_get(d, bat_key, DEVPROP_TYPE_BYTE, pct) && pct <= 100) x.pct = pct;
                x.main = wcsstr(CharUpperW(s), L"\\DEV_") != nullptr;
                if (x.main && dev_get(d, bt_connected, DEVPROP_TYPE_BOOLEAN, on)) x.on = on != 0;
                if (x.main && dev_get(d, DEVPKEY_Device_FriendlyName, DEVPROP_TYPE_STRING, name)) x.name = name;
                auto i = std::find_if(v.begin(), v.end(), [&](auto& y) { return y.box == x.box; });
                if (i == v.end()) { v.push_back(x); continue; }
                if (x.pct >= 0) i->pct = x.pct;
                if (!x.name.empty()) i->name = x.name;
                i->on |= x.on;
            }
        }
        vector<Battery> o;
        for (auto& x : v) {
            if (x.pct < 0 || !x.on) continue;
            wstring l = lower(x.name);
            auto has = [&](const wchar_t* w) { return l.find(w) != wstring::npos; };
            o.push_back({x.name, x.pct, (wchar_t)(has(L"mouse") || has(L"mx ") ? 0xE962 : has(L"key") ? 0xE765 : has(L"controller") || has(L"gamepad") ? 0xE7FC : 0xE7F6), false});
        }
        SYSTEM_POWER_STATUS p{};
        if (GetSystemPowerStatus(&p) && !(p.BatteryFlag & 128) && p.BatteryLifePercent <= 100) o.push_back({T(L"This PC", L"هذا الجهاز"), p.BatteryLifePercent, 0xE7F8, p.ACLineStatus == 1});
        ui([o] {
            static std::map<wstring, bool> warned;
            bats = o;
            int low = (int)cfg.f("bat.low", 20);
            for (auto& b : bats) {
                bool& w = warned[b.name];
                if (b.pct > low + 5 || b.plugged) w = false;
                else if (b.pct <= low && !w && low > 0) w = true, note_say({L"\U0001FAAB", 0, fmt(T(L"%s: %d%% left", L"%s: ضايل %d%%"), b.name.c_str(), b.pct), T(L"Time to charge", L"بدها شحن")}, 9000);
            }
            shell_update();
        });
    });
}

// ================================================================ playing
// Which program is a game: the list Windows keeps itself, the folders of the shops, and what the user adds.
Play play;
static bool browser(const wstring& exe) {
    for (const wchar_t* b : {L"chrome.exe", L"msedge.exe", L"firefox.exe", L"opera.exe", L"brave.exe", L"vivaldi.exe", L"vlc.exe", L"mpc-hc64.exe", L"mpv.exe", L"potplayermini64.exe", L"powerpnt.exe", L"discord.exe", L"obs64.exe", L"spotify.exe", L"explorer.exe", L"steam.exe", L"steamwebhelper.exe", L"epicgameslauncher.exe", L"wallpaper64.exe", L"wallpaper32.exe", L"devenv.exe", L"code.exe"})
        if (exe == b) return true;
    return false;
}
static wstring exe_of(const wstring& path) { return path.substr(path.find_last_of(L'\\') + 1); }
bool is_game(const wstring& path) { // lower case
    wstring exe = exe_of(path);
    if (exe.empty() || browser(exe)) return false;
    auto in = [&](const char* k) { auto l = cfg.list(k); return std::find(l.begin(), l.end(), exe) != l.end(); };
    if (in("game.not")) return false;
    if (in("game.apps")) return true;
    for (const wchar_t* d : {L"\\steamapps\\common\\", L"\\epic games\\", L"\\riot games\\", L"\\xboxgames\\", L"\\ea games\\", L"\\ubisoft game launcher\\games\\", L"\\gog games\\", L"\\battle.net\\games\\"})
        if (path.find(d) != wstring::npos) return exe.find(L"launcher") == wstring::npos && exe.find(L"crash") == wstring::npos;
    static vector<wstring> known;
    static ULONGLONG when = 0;
    if (!when || GetTickCount64() - when > 1800000) {
        when = GetTickCount64(), known.clear();
        HKEY k;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"System\\GameConfigStore\\Children", 0, KEY_READ, &k) == ERROR_SUCCESS) {
            wchar_t n[80];
            for (DWORD i = 0; RegEnumKeyW(k, i, n, 80) == ERROR_SUCCESS; ++i)
                if (wstring p = reg_str(k, n, L"MatchedExeFullPath"); !p.empty()) known.push_back(lower(p));
            RegCloseKey(k);
        }
    }
    return std::find(known.begin(), known.end(), path) != known.end();
}
static wstring played_file() { return data_dir() + L"\\played.txt"; }
static wstring stamp(const SYSTEMTIME& t) { return fmt(L"%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay); }
void played_add(const wstring& exe, const wstring& name, int sec) {
    if (demo) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    write_file(played_file(), plays_put(read_file(played_file()), stamp(today()), exe, name, sec, fmt(L"%02d:%02d", t.wHour, t.wMinute))), plays_changed();
}
vector<Played> played_list() { // the last seven days, most played first
    vector<Played> v;
    if (demo) return {{L"Rocket League", 4320, 25200}, {L"Minecraft", 0, 9000}};
    wstring now = stamp(today()), from = stamp(day_plus(today(), -6));
    for (auto& raw : split(wide(read_file(played_file())), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.size() < 4 || f[0] < from) continue;
        int s = _wtoi(f[3].c_str());
        auto i = std::find_if(v.begin(), v.end(), [&](auto& p) { return p.exe == f[1]; });
        if (i == v.end()) v.push_back({f[2], 0, 0, f[1]}), i = v.end() - 1;
        i->name = f[2], i->week += s, i->today += f[0] == now ? s : 0;
    }
    std::stable_sort(v.begin(), v.end(), [](auto& a, auto& b) { return a.week > b.week; });
    return v;
}
static wstring game_name(HWND h, const wstring& path) { // "Rocket League (64-bit, DX11, Cooked)"
    wchar_t t[128]{};
    GetWindowTextW(h, t, 128);
    wstring n = t;
    n = trim(n.substr(0, n.find(L'(')));
    for (auto& c : n) if (c == L'|' || c < 32) c = L' ';
    if (n.empty() || n.size() > 40) { n = exe_of(path); n = n.substr(0, n.find_last_of(L'.')); }
    return n;
}
static void play_end() {
    if (play.path.empty()) return;
    int s = (int)play.sec;
    wstring name = play.name, exe = exe_of(play.path);
    play.path.clear(), play.sec = 0, play.h = nullptr;
    if (s < 60 || !cfg.b("game.log", true)) return;
    played_add(exe, name, s);
    if (s < 300 || !cfg.b("game.say", true)) return;
    int all = 0;
    for (auto& p : played_list()) all += p.today;
    note_say({L"\U0001F3AE", 0, fmt(T(L"You played %s", L"لعبت %s"), name.c_str()), span_text(s - 59) + (all > s + 60 ? T(L"  ·  today ", L"  ·  مجموع اليوم ") + span_text(all - 59) : L"")}, 9000);
}
#ifdef BARQ_PROF
HWND test_front = nullptr;
#endif
void play_tick() { // every two seconds
    static ULONGLONG last = 0, gone = 0;
    ULONGLONG now = GetTickCount64();
    double dt = std::min(5., (now - last) / 1000.);
    last = now;
#ifdef BARQ_PROF
    HWND f = test_front ? test_front : GetForegroundWindow();
#else
    HWND f = GetForegroundWindow();
#endif
    static HWND asked = nullptr;
    static wstring path;
    static bool game = false;
    if (f != asked) asked = f, path = lower(window_path(f)), game = is_game(path);
    bool on = game && f && !IsIconic(f);
    if (on) {
        if (path != play.path) play_end(), play.path = path, play.name = game_name(f, path);
        play.h = f, play.sec += dt, gone = 0;
        if (play.name.empty()) play.name = game_name(f, path);
    } else if (!play.path.empty() && !IsWindow(play.h)) { // some games close one window and open the next
        if (!gone) gone = now;
        else if (now - gone > 7000) gone = 0, play_end();
    }
    play.on = on || play.force;
}
void play_quit() { play_end(); }

bool selftest_handy() {
    bool ok = colour_text(0x3FA2C8, L"hex") == L"#3FA2C8" && colour_text(0xff0000, L"rgb") == L"rgb(255, 0, 0)" && colour_text(0x00ff00, L"hsl") == L"hsl(120, 100%, 50%)" && colour_text(0x808080, L"hsl") == L"hsl(0, 0%, 50%)";
    vector<Layout> a = {{L"شغل", {{L"c:\\a|b.exe", L"\\\\.\\DISPLAY1", L"One | two", 3, {-10, 20, 300, 400}}, {L"x", L"m", L"", 1, {0, 0, 5, 6}}}}, {L"Games", {}}};
    auto b = layouts_parse(layouts_write(a));
    ok &= b.size() == 2 && b[0].name == L"شغل" && b[0].v.size() == 2 && b[0].v[0].r.left == -10 && b[0].v[0].show == 3 && b[0].v[1].r.bottom == 6 && b[1].name == L"Games";
    ok &= is_game(L"d:\\steamapps\\common\\x\\x.exe") && !is_game(L"c:\\program files\\google\\chrome\\application\\chrome.exe") && !is_game(L"");
    return ok;
}
