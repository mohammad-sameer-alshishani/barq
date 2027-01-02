// A screenshot to draw on: the screens are frozen into one picture (as in handy.cpp), a part is chosen,
// arrows, boxes, a pen, text and blurred places go on top, then it is copied or saved.
// Everything exists only while it is open, and nothing leaves this PC.
#include "core.h"

enum { ARROW, BOX, PEN, TEXT, BLUR, TOOLS };
struct Mark { // in pixels of the frozen picture
    int kind = ARROW;
    vector<P2> p;
    Col c{};
    float w = 4; // of the line; the letters and the squares of a blurred place follow it
    wstring t;
};
static const unsigned colours[] = {0xff4757, 0xffc53d, 0x2ed573, 0x3ea6ff, 0xffffff, 0x101014};

// ================================================================ the drawing itself
static bool rtl_first(const wstring& t) { // the first letter decides
    for (wchar_t c : t) {
        if ((c >= 0x590 && c <= 0x8ff) || (c >= 0xfb1d && c <= 0xfefc)) return true;
        if (iswalpha(c)) return false;
    }
    return ar;
}
static ComPtr<IDWriteTextLayout> letters(const Mark& m) {
    static ComPtr<IDWriteFactory> dw;
    if (!dw) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf());
    ComPtr<IDWriteTextFormat> f;
    ComPtr<IDWriteTextLayout> l;
    dw->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 10 + m.w * 4, ar ? L"ar" : L"en", &f);
    if (!f) return l;
    f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (rtl_first(m.t)) f->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    if (FAILED(dw->CreateTextLayout(m.t.c_str(), (UINT32)m.t.size(), f.Get(), 1e4f, 1e4f, &l))) return l;
    return l;
}
static D2D1_POINT_2F letters_at(const Mark& m, IDWriteTextLayout* l) { // Arabic grows to the left of the place that was clicked
    DWRITE_LINE_METRICS lm[1]{};
    UINT32 n = 0;
    l->GetLineMetrics(lm, 1, &n);
    return {m.p[0].x - (rtl_first(m.t) ? 1e4f : 0), m.p[0].y - (10 + m.w * 4) * .67f};
}
static RECT box_of(const Mark& m) { // all pixels it may touch
    if (m.p.empty()) return {};
    float l = 1e9f, t = 1e9f, r = -1e9f, b = -1e9f, e = m.w / 2 + 3;
    for (auto& p : m.p) l = std::min(l, p.x), t = std::min(t, p.y), r = std::max(r, p.x), b = std::max(b, p.y);
    if (m.kind == ARROW) e = m.w * 4 + 8;
    if (m.kind == TEXT) {
        e = m.w * 2 + 8;
        if (auto y = letters(m)) {
            DWRITE_TEXT_METRICS k{};
            y->GetMetrics(&k);
            auto at = letters_at(m, y.Get());
            l = at.x + k.left, r = l + k.widthIncludingTrailingWhitespace, t = at.y, b = t + k.height;
            if (rtl_first(m.t)) l = at.x + 1e4f - k.widthIncludingTrailingWhitespace, r = at.x + 1e4f;
        }
    }
    return {(int)std::floor(l - e), (int)std::floor(t - e), (int)std::ceil(r + e), (int)std::ceil(b + e)};
}
static RECT rect_of(const Mark& m) { // of a box or a blurred place
    P2 a = m.p[0], b = m.p.back();
    return {(int)std::floor(std::min(a.x, b.x)), (int)std::floor(std::min(a.y, b.y)), (int)std::ceil(std::max(a.x, b.x)), (int)std::ceil(std::max(a.y, b.y))};
}
static void draw(Pic& p, const Mark& m, bool caret = false) {
    if (m.p.empty()) return;
    P2 a = m.p[0], b = m.p.back();
    if (m.kind == ARROW) {
        float dx = b.x - a.x, dy = b.y - a.y, len = std::sqrt(dx * dx + dy * dy);
        if (len < 1) return;
        dx /= len, dy /= len;
        float h = std::min(len, m.w * 3.6f + 6), k = h * .52f;
        p.line(a.x, a.y, b.x - dx * h * .8f, b.y - dy * h * .8f, m.w, m.c);
        p.shape({b, {b.x - dx * h - dy * k, b.y - dy * h + dx * k}, {b.x - dx * h * .78f, b.y - dy * h * .78f}, {b.x - dx * h + dy * k, b.y - dy * h - dx * k}}, m.c, false);
    } else if (m.kind == BOX) {
        RECT r = rect_of(m);
        p.t->DrawRoundedRectangle({{(float)r.left, (float)r.top, (float)r.right, (float)r.bottom}, m.w, m.w}, p.ink(m.c), m.w);
    } else if (m.kind == PEN) {
        if (m.p.size() < 2) p.ell(a.x, a.y, m.w / 2, m.w / 2, m.c);
        else p.curve(m.p, m.w, m.c);
    } else if (m.kind == TEXT) {
        auto l = letters(m);
        if (!l) return;
        auto at = letters_at(m, l.Get());
        p.t->DrawTextLayout(at, l.Get(), p.ink(m.c), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
        if (!caret) return;
        float x = 0, y = 0;
        DWRITE_HIT_TEST_METRICS k{};
        l->HitTestTextPosition((UINT32)m.t.size(), FALSE, &x, &y, &k);
        p.line(at.x + x, at.y + y + 2, at.x + x, at.y + y + k.height - 2, 2, th.accent);
    }
}
// Squares of one colour each. A square also takes the mean of its neighbours, so that far less is left than letters need.
static void squares(uint32_t* px, int W, int H, RECT r, int n) {
    r = {std::max(0L, r.left), std::max(0L, r.top), std::min((LONG)W, r.right), std::min((LONG)H, r.bottom)};
    if (r.right <= r.left || r.bottom <= r.top) return;
    int nx = (r.right - r.left + n - 1) / n, ny = (r.bottom - r.top + n - 1) / n;
    struct Sum { uint64_t r = 0, g = 0, b = 0, n = 0; };
    vector<Sum> s((size_t)nx * ny);
    for (int y = r.top; y < r.bottom; ++y)
        for (int x = r.left; x < r.right; ++x) {
            uint32_t v = px[(size_t)y * W + x];
            Sum& q = s[(size_t)((y - r.top) / n) * nx + (x - r.left) / n];
            q.r += v >> 16 & 255, q.g += v >> 8 & 255, q.b += v & 255, ++q.n;
        }
    for (int j = 0; j < ny; ++j)
        for (int i = 0; i < nx; ++i) {
            Sum a;
            for (int v = std::max(0, j - 1); v <= std::min(ny - 1, j + 1); ++v)
                for (int u = std::max(0, i - 1); u <= std::min(nx - 1, i + 1); ++u) { Sum& q = s[(size_t)v * nx + u]; a.r += q.r, a.g += q.g, a.b += q.b, a.n += q.n; }
            uint32_t c = 0xff000000 | (uint32_t)(a.r / a.n) << 16 | (uint32_t)(a.g / a.n) << 8 | (uint32_t)(a.b / a.n);
            int x0 = r.left + i * n, x1 = std::min(x0 + n, (int)r.right);
            for (int y = r.top + j * n; y < std::min((int)r.top + (j + 1) * n, (int)r.bottom); ++y) std::fill_n(px + (size_t)y * W + x0, x1 - x0, c);
        }
}
struct Dib { // a picture GDI and Direct2D can both paint on
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ old = nullptr;
    uint32_t* px = nullptr;
    int w = 0, h = 0;
    ~Dib() { drop(); }
    void drop() { if (dc) SelectObject(dc, old), DeleteDC(dc); if (bmp) DeleteObject(bmp); dc = nullptr, bmp = nullptr, px = nullptr, w = h = 0; }
    bool make(int w_, int h_) {
        drop();
        BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w_, -h_, 1, 32, BI_RGB}};
        bmp = CreateDIBSection(nullptr, &bi, DIB_RGB_COLORS, (void**)&px, nullptr, 0);
        if (!bmp) return false;
        dc = CreateCompatibleDC(nullptr), old = SelectObject(dc, bmp), w = w_, h = h_;
        return true;
    }
};
static void put(Dib& d, POINT from, const Mark* m, size_t n, bool caret = false) { // from: which place of the frozen picture is the corner of d
    for (size_t i = 0; i < n;) {
        if (m[i].kind == BLUR) {
            RECT r = rect_of(m[i]);
            OffsetRect(&r, -from.x, -from.y), GdiFlush(), squares(d.px, d.w, d.h, r, std::max(10, (int)(8 + m[i].w * 1.6f))), ++i;
            continue;
        }
        size_t e = i;
        while (e < n && m[e].kind != BLUR) ++e;
        pic_on(d.dc, d.w, d.h, [&](Pic& p) {
            p.push((float)-from.x, (float)-from.y);
            for (; i < e; ++i) draw(p, m[i], caret && i + 1 == n);
        });
    }
}

// ================================================================ out of here
static string png_of(const vector<uint32_t>& px, int w, int h) { // without the fourth channel, which not every program understands
    vector<BYTE> b((size_t)w * h * 3);
    for (size_t i = 0; i < (size_t)w * h; ++i) b[i * 3] = px[i] & 255, b[i * 3 + 1] = px[i] >> 8 & 255, b[i * 3 + 2] = px[i] >> 16 & 255;
    ComPtr<IWICImagingFactory> f; // not on the thread of the other one
    ComPtr<IStream> st;
    ComPtr<IWICBitmapEncoder> en;
    ComPtr<IWICBitmapFrameEncode> fr;
    WICPixelFormatGUID pf = GUID_WICPixelFormat24bppBGR;
    if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &st)) ||
        FAILED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en)) || FAILED(en->Initialize(st.Get(), WICBitmapEncoderNoCache)) || FAILED(en->CreateNewFrame(&fr, nullptr)) ||
        FAILED(fr->Initialize(nullptr)) || FAILED(fr->SetSize(w, h)) || FAILED(fr->SetPixelFormat(&pf)) || FAILED(fr->WritePixels(h, w * 3, (UINT)b.size(), b.data())) || FAILED(fr->Commit()) || FAILED(en->Commit())) return "";
    STATSTG z{};
    LARGE_INTEGER o{};
    ULONG n = 0;
    st->Stat(&z, STATFLAG_NONAME), st->Seek(o, STREAM_SEEK_SET, nullptr);
    string s((size_t)z.cbSize.QuadPart, 0);
    return SUCCEEDED(st->Read(s.data(), (ULONG)s.size(), &n)) && n == s.size() ? s : "";
}
static bool to_clipboard(const vector<uint32_t>& px, int w, int h, const string& png) {
    bool open = false;
    for (int i = 0; i < 5 && !(open = OpenClipboard(host)); ++i) Sleep(20); // another program is just looking at it
    if (!open) return false;
    EmptyClipboard();
    size_t row = ((size_t)w * 3 + 3) / 4 * 4;
    bool ok = false;
    if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + row * h)) {
        auto* b = (BYTE*)GlobalLock(g);
        *(BITMAPINFOHEADER*)b = {sizeof(BITMAPINFOHEADER), w, h, 1, 24, BI_RGB, (DWORD)(row * h)};
        b += sizeof(BITMAPINFOHEADER);
        for (int y = 0; y < h; ++y) {
            BYTE* o = b + row * (h - 1 - y);
            const uint32_t* s = px.data() + (size_t)y * w;
            memset(o + row - 4, 0, 4);
            for (int x = 0; x < w; ++x) o[x * 3] = s[x] & 255, o[x * 3 + 1] = s[x] >> 8 & 255, o[x * 3 + 2] = s[x] >> 16 & 255;
        }
        GlobalUnlock(g), ok = SetClipboardData(CF_DIB, g) != nullptr;
        if (!ok) GlobalFree(g);
    }
    if (!png.empty()) if (HGLOBAL g = GlobalAlloc(GMEM_MOVEABLE, png.size())) {
        memcpy(GlobalLock(g), png.data(), png.size()), GlobalUnlock(g);
        if (!SetClipboardData(RegisterClipboardFormatW(L"PNG"), g)) GlobalFree(g);
    }
    CloseClipboard();
    return ok;
}
wstring shot_dir() {
    if (wstring d = trim(cfg.s("shot.dir")); !d.empty()) return d;
    PWSTR p = nullptr;
    wstring d;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &p))) d = p;
    CoTaskMemFree(p);
    return d + L"\\Barq";
}
void shot_dir_ask(HWND h) {
    ComPtr<IFileOpenDialog> d;
    ComPtr<IShellItem> i;
    PWSTR p = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
    d->SetOptions(FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_NOCHANGEDIR);
    if (SUCCEEDED(d->Show(h)) && SUCCEEDED(d->GetResult(&i)) && SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) cfg.set("shot.dir", wstring(p));
    CoTaskMemFree(p);
}
static wstring new_name(const wchar_t* ext) { // of a file that is not there yet
    wstring d = shot_dir();
    SYSTEMTIME t;
    GetLocalTime(&t);
    SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    wstring n = d + fmt(L"\\Barq %04d-%02d-%02d %02d.%02d.%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond), f = n + ext;
    for (int i = 2; PathFileExistsW(f.c_str()) && i < 100; ++i) f = n + fmt(L" (%d)", i) + ext;
    return f;
}
static wstring keep_file(const string& png) { // the name of the new file, or nothing
    wstring f = new_name(L".png");
    return !png.empty() && write_file(f, png) ? f : L"";
}
static void finish(vector<uint32_t> px, int w, int h, bool save) {
    if (px.empty()) return;
    bg([px = std::move(px), w, h, save]() mutable {
        string png = png_of(px, w, h);
        wstring f = save ? keep_file(png) : L"";
        ui([px = std::move(px), png = std::move(png), w, h, save, f]() mutable {
            wstring size = fmt(L"\u200E%d × %d\u200E", w, h);
            if (save && !f.empty()) { isle_picture(std::move(px), w, h, T(L"Screenshot saved", L"انحفظت اللقطة"), f.substr(f.find_last_of(L'\\') + 1), f); return; }
            bool ok = to_clipboard(px, w, h, png); // what could not be saved is not lost
            if (save) note_say({L"", 0xE783, T(L"That folder can not be written to", L"ما قدرت أحفظ بهالمجلد"), ok ? T(L"The screenshot is copied instead", L"نسختلك اللقطة بدالها") : L""}, 6000);
            else if (ok) isle_picture(std::move(px), w, h, T(L"Screenshot copied", L"انتسخت اللقطة"), size, L"");
            else note_say({L"", 0xE722, T(L"The clipboard is busy", L"الحافظة مشغولة"), size}, 3000);
        });
    });
}

// ================================================================ the window over all screens, and its tools
struct ShotBar;
struct Shot {
    HWND h = nullptr;
    RECT v{};         // all screens
    Dib raw, out;     // as it was, and the chosen part with everything drawn on it
    RECT sel{};       // counted from the corner of all screens
    bool chosen = false, down = false, typing = false;
    int edges = 0;    // which edges move: 1 left, 2 top, 4 right, 8 bottom
    POINT a{};
    vector<Mark> marks, gone; // gone: for Ctrl+Y
    Mark now;
    bool drawing = false;
    int tool = ARROW, col = 0, size = 1;
    float k = 1;      // the scale of the screen it is on
    ShotBar* bar = nullptr;

    bool any() const { return drawing || typing; }
    float width() const { return (size == 0 ? 2.5f : size == 1 ? 4.f : 7.f) * k; }
    void redraw(RECT r) { InflateRect(&r, 3, 3), InvalidateRect(h, &r, FALSE); }
    void around(RECT r) { int e = (int)(46 * k); r.left -= e, r.top -= e, r.right = std::max(r.right, r.left + (LONG)(200 * k)) + e, r.bottom += e, InvalidateRect(h, &r, FALSE); } // with the size above it
    RECT on_screen() const { RECT r = sel; OffsetRect(&r, v.left, v.top); return r; }
    void compose() { // the chosen part anew
        if (!out.make(std::max(1L, sel.right - sel.left), std::max(1L, sel.bottom - sel.top))) return;
        BitBlt(out.dc, 0, 0, out.w, out.h, raw.dc, sel.left, sel.top, SRCCOPY);
        put(out, {sel.left, sel.top}, marks.data(), marks.size());
    }
    void add(Mark m) {
        redraw(box_of(m)), marks.push_back(std::move(m)), gone.clear();
        put(out, {sel.left, sel.top}, &marks.back(), 1);
    }
    void typed() { // what was typed becomes part of the picture
        if (!typing) return;
        typing = false;
        redraw(box_of(now));
        if (!trim(now.t).empty()) add(now);
        touch_bar();
    }
    void undo() {
        if (typing) { typing = false, redraw(box_of(now)), touch_bar(); return; }
        if (marks.empty()) return;
        redraw(box_of(marks.back())), gone.push_back(marks.back()), marks.pop_back(), compose(), touch_bar();
    }
    void redo() {
        if (typing || gone.empty()) return;
        Mark m = gone.back();
        gone.pop_back();
        auto rest = gone;
        add(m), gone = rest, touch_bar();
    }
    int edge_at(POINT p) const {
        int d = (int)(7 * k), e = 0;
        if (!chosen || p.x < sel.left - d || p.x > sel.right + d || p.y < sel.top - d || p.y > sel.bottom + d) return 0;
        if (std::abs(p.x - sel.left) <= d) e |= 1; else if (std::abs(p.x - sel.right) <= d) e |= 4;
        if (std::abs(p.y - sel.top) <= d) e |= 2; else if (std::abs(p.y - sel.bottom) <= d) e |= 8;
        return e;
    }
    static bool picked(RECT r);
    void choose(RECT r) {
        IntersectRect(&sel, &r, &(const RECT&)RECT{0, 0, raw.w, raw.h});
        RECT o = on_screen();
        k = dpi_of(MonitorFromRect(&o, MONITOR_DEFAULTTONEAREST));
        if (picked(o)) return; // this window is gone now
        chosen = true, compose(), InvalidateRect(h, nullptr, FALSE), show_bar();
    }
    void show_bar();
    void touch_bar();
    void paint(HDC dc, RECT d);
    void set_tool(int t) { typed(), tool = t, cfg.keep("shot.tool", std::to_wstring(t)), touch_bar(); }
    void look() { // another colour or size also counts for the text that is being typed
        cfg.keep("shot.look", fmt(L"%d,%d", col, size));
        if (typing) redraw(box_of(now)), now.c = rgb(colours[col]), now.w = width(), redraw(box_of(now));
        touch_bar();
    }
};
static Shot* shot = nullptr;
static std::function<void(RECT)> pick; // somebody else only wants to know which part (gif.cpp)
static std::function<void(vector<uint32_t>, int, int)> pick_px; // or they want that part as it was when everything stood still
static wstring pick_hint;
static void shot_close();
static void shot_out(bool save) {
    if (!shot || !shot->chosen) return;
    shot->typed(), GdiFlush();
    vector<uint32_t> px(shot->out.px, shot->out.px + (size_t)shot->out.w * shot->out.h);
    int w = shot->out.w, h = shot->out.h;
    shot_close(), finish(std::move(px), w, h, save);
}
static void shot_float() { // it stays where it is, above everything (floats.cpp)
    if (!shot || !shot->chosen) return;
    shot->typed(), GdiFlush();
    vector<uint32_t> px(shot->out.px, shot->out.px + (size_t)shot->out.w * shot->out.h);
    int w = shot->out.w, h = shot->out.h;
    RECT at = shot->on_screen();
    shot_close(), float_pixels(std::move(px), w, h, &at);
}
struct ShotBar : Surface {
    static constexpr float BW = 746, BH = 48, E = 14;
    ShotBar() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override {
        Rc r{E, E, BW, BH};
        shadow(r, 16 * th.radius, E, .16f), glass(r, 16 * th.radius, .75f), hit(id("shotback"), r, nullptr);
        if (!shot) return;
        float x = r.x + 7, y = r.y + 6;
        const wchar_t* tip[] = {T(L"Arrow  1", L"سهم  1"), T(L"Box  2", L"مربع  2"), T(L"Pen  3", L"قلم  3"), T(L"Text  4  ·  Shift+Enter: new line", L"نص  4  ·  Shift+Enter: سطر جديد"), T(L"Blur  5", L"تغبيش  5")};
        for (int i = 0; i < TOOLS; ++i, x += 38) {
            Rc c{x, y, 36, 36};
            uint64_t q = id("shtool", i);
            float o = to(q, shot->tool == i ? 1.f : 0.f, 24);
            fill(c, 10 * th.radius, mix(fade(th.fill2, hov(q)), th.accent, o));
            Col t = mix(th.text, th.on_accent, o);
            float cx = c.cx(), cy = c.cy();
            if (i == ARROW) line(cx - 7, cy + 7, cx + 6, cy - 6, t, 2), line(cx - 2, cy - 7, cx + 7, cy - 7, t, 2), line(cx + 7, cy - 7, cx + 7, cy + 2, t, 2);
            if (i == BOX) stroke({cx - 8, cy - 7, 16, 14}, 3, t, 2);
            if (i == PEN) glyph(0xED63, c, 16, t);
            if (i == TEXT) glyph(0xE8D2, c, 16, t);
            if (i == BLUR) for (int n = 0; n < 9; ++n) fill({cx - 8 + n % 3 * 5.6f, cy - 8 + n / 3 * 5.6f, 4.8f, 4.8f}, 1, fade(t, n % 2 ? .35f : 1.f));
            hit(q, c, [i](const Ev&) { if (shot) shot->set_tool(i); }, CLICK, tip[i]);
        }
        auto gap = [&] { x += 5, line(x, y + 8, x, y + 28, th.line), x += 7; };
        gap();
        for (int i = 0; i < 6; ++i, x += 26) {
            Rc c{x + 3, y + 8, 20, 20};
            uint64_t q = id("shcol", i);
            fill(c.in(-1.5f * hov(q)), 12, rgb(colours[i])), stroke(c.in(-1.5f * hov(q)), 12, th.line, 1);
            if (shot->col == i) stroke(c.in(-3.5f), 14, th.text, 2);
            hit(q, {x, y, 26, 36}, [i](const Ev&) { if (shot) shot->col = i, shot->look(); });
        }
        gap();
        for (int i = 0; i < 3; ++i, x += 28) {
            Rc c{x, y + 4, 28, 28};
            uint64_t q = id("shsize", i);
            float d = 5 + i * 4.f;
            fill(c, 9 * th.radius, shot->size == i ? th.fill2 : fade(th.fill2, hov(q) * .6f)), fill({c.cx() - d / 2, c.cy() - d / 2, d, d}, d / 2, shot->size == i ? th.text : th.dim);
            hit(q, c, [i](const Ev&) { if (shot) shot->size = i, shot->look(); }, CLICK, i == 0 ? T(L"Thin", L"رفيع") : i == 1 ? T(L"Medium", L"وسط") : T(L"Thick", L"عريض"));
        }
        gap();
        iconbtn(id("shundo"), {x, y, 36, 36}, 0xE7A7, [] { if (shot) shot->undo(); }, T(L"Undo  Ctrl+Z", L"تراجع  Ctrl+Z"), 15), x += 42;
        float bw = (r.r() - 7 - 36 - 4 - x - 6 - 42) / 2;
        button(id("shcopy"), {x, y, bw, 36}, 0xE8C8, T(L"Copy", L"نسخ"), [] { shot_out(false); }, true), x += bw + 6;
        button(id("shsave"), {x, y, bw, 36}, 0xE74E, T(L"Save", L"حفظ"), [] { shot_out(true); }), x += bw + 4;
        iconbtn(id("shfloat"), {x, y, 36, 36}, 0xE840, [] { shot_float(); }, T(L"Keep it floating above all windows  P", L"خليها طافية فوق النوافذ  P"), 15), x += 40;
        iconbtn(id("shclose"), {x, y, 36, 36}, 0xE711, [] { shot_close(); }, T(L"Close  Esc", L"إغلاق  Esc"), 12);
    }
};
void Shot::touch_bar() { if (bar) bar->touch(); }
void Shot::show_bar() {
    RECT o = on_screen();
    HMONITOR m = MonitorFromRect(&o, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    RECT& r = mi.rcMonitor;
    if (!bar) {
        bar = new ShotBar, bar->create(true);
        SetWindowLongPtrW(bar->h, GWLP_HWNDPARENT, (LONG_PTR)h); // always above the picture
    }
    bar->mon = m, bar->s = std::min(k, (r.right - r.left) / (ShotBar::BW + 2 * ShotBar::E)); // a narrow, upright screen
    int e = (int)(ShotBar::E * bar->s), w = (int)(ShotBar::BW * bar->s), hh = (int)(ShotBar::BH * bar->s), gap = (int)(10 * k);
    int y = o.bottom + gap + hh + 4 <= r.bottom ? o.bottom + gap : o.top - gap - hh - (int)(30 * k) >= r.top ? o.top - gap - hh - (int)(30 * k) : std::min(o.bottom, r.bottom) - hh - gap;
    int x = std::clamp((int)(o.left + o.right - w) / 2, (int)r.left, std::max((int)r.left, (int)r.right - w));
    bar->place(x - e, y - e, w + 2 * e, hh + 2 * e);
    if (!bar->shown) bar->show(true);
    bar->touch();
}
static void shot_close() {
    if (!shot) return;
    Shot* s = shot;
    shot = nullptr; // first of all: destroying the window comes back here
    pick = nullptr, pick_px = nullptr;
    tip_hide();
    if (s->bar) SetWindowLongPtrW(s->bar->h, GWLP_HWNDPARENT, 0), s->bar->hide(false);
    DestroyWindow(s->h);
    delete s;
}
bool Shot::picked(RECT r) {
    if (pick_px) {
        RECT s;
        vector<uint32_t> px;
        auto f = std::move(pick_px);
        OffsetRect(&r, -shot->v.left, -shot->v.top), GdiFlush();
        if (IntersectRect(&s, &r, &(const RECT&)RECT{0, 0, shot->raw.w, shot->raw.h}))
            for (int y = s.top; y < s.bottom; ++y) px.insert(px.end(), shot->raw.px + (size_t)y * shot->raw.w + s.left, shot->raw.px + (size_t)y * shot->raw.w + s.right);
        shot_close(), f(std::move(px), s.right - s.left, s.bottom - s.top);
        return true;
    }
    if (!pick) return false;
    auto f = std::move(pick);
    shot_close(), f(r);
    return true;
}
static void tag(HDC dc, RECT r, const wstring& t, int size) {
    HBRUSH b = CreateSolidBrush(RGB(20, 20, 26));
    FillRect(dc, &r, b), DeleteObject(b);
    HFONT f = CreateFontW(-size, 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), old = (HFONT)SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT), SetTextColor(dc, RGB(245, 245, 250));
    DrawTextW(dc, t.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | (ar ? DT_RTLREADING : 0));
    SelectObject(dc, old), DeleteObject(f);
}
void Shot::paint(HDC dc, RECT d) {
    Dib b, one;
    if (!b.make(d.right - d.left, d.bottom - d.top) || !one.make(1, 1)) return;
    one.px[0] = 0;
    BitBlt(b.dc, 0, 0, b.w, b.h, raw.dc, d.left, d.top, SRCCOPY);
    AlphaBlend(b.dc, 0, 0, b.w, b.h, one.dc, 0, 0, 1, 1, {AC_SRC_OVER, 0, 120, 0});
    RECT s = sel, in;
    if ((chosen || down) && IntersectRect(&in, &s, &d)) {
        bool whole = chosen && !edges;
        BitBlt(b.dc, in.left - d.left, in.top - d.top, in.right - in.left, in.bottom - in.top, whole ? out.dc : raw.dc, in.left - (whole ? s.left : 0), in.top - (whole ? s.top : 0), SRCCOPY);
        if (chosen && (edges || any())) { // what changes just now
            Dib c;
            if (c.make(in.right - in.left, in.bottom - in.top)) { // nothing is drawn beyond the chosen part
                BitBlt(c.dc, 0, 0, c.w, c.h, b.dc, in.left - d.left, in.top - d.top, SRCCOPY);
                if (edges) put(c, {in.left, in.top}, marks.data(), marks.size());
                else put(c, {in.left, in.top}, &now, 1, typing);
                BitBlt(b.dc, in.left - d.left, in.top - d.top, c.w, c.h, c.dc, 0, 0, SRCCOPY);
            }
        }
    }
    SetViewportOrgEx(b.dc, -d.left, -d.top, nullptr);
    if (chosen || down) {
        HBRUSH e = CreateSolidBrush(RGB((int)(th.accent.r * 255), (int)(th.accent.g * 255), (int)(th.accent.b * 255)));
        for (int i = 1; i <= 2; ++i) { RECT q{s.left - i, s.top - i, s.right + i, s.bottom + i}; FrameRect(b.dc, &q, e); }
        if (chosen) for (int i = 0; i < 9; ++i) { // to take hold of
            if (i == 4) continue;
            int x = i % 3 == 0 ? s.left : i % 3 == 1 ? (s.left + s.right) / 2 : s.right, y = i / 3 == 0 ? s.top : i / 3 == 1 ? (s.top + s.bottom) / 2 : s.bottom, n = (int)(4 * k);
            RECT q{x - n, y - n, x + n, y + n};
            FillRect(b.dc, &q, e);
        }
        DeleteObject(e);
        int hh = (int)(24 * k), w = (int)(108 * k), top = s.top - hh - (int)(8 * k), left = std::clamp((int)s.left, 0, std::max(0, raw.w - w));
        POINT c{s.left + v.left, s.top + v.top};
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST), &mi);
        if (top + v.top < mi.rcMonitor.top) top = s.top + (int)(8 * k), left += (int)(8 * k);
        tag(b.dc, {left, top, left + w, top + hh}, fmt(L"\u200E%d × %d\u200E", (int)(s.right - s.left), (int)(s.bottom - s.top)), (int)(12 * k));
    } else {
        struct Q { Shot* s; HDC m; } q{this, b.dc};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT r, LPARAM p) -> BOOL { // what to do, on every screen
            auto& q = *(Q*)p;
            float k = dpi_of(m);
            int cx = (r->left + r->right) / 2 - q.s->v.left, y = r->top - q.s->v.top + (int)(40 * k), w = std::min((int)(250 * k), (int)(r->right - r->left) / 2 - 4);
            tag(q.m, {cx - w, y, cx + w, y + (int)(38 * k)}, pick || pick_px ? pick_hint : wstring(T(L"Drag over a part  ·  Click: the whole screen  ·  Esc to cancel", L"اسحب فوق الجزء  ·  كبسة: الشاشة كلها  ·  Esc للإلغاء")), (int)(14 * k));
            return TRUE;
        }, (LPARAM)&q);
    }
    SetViewportOrgEx(b.dc, 0, 0, nullptr);
    BitBlt(dc, d.left, d.top, b.w, b.h, b.dc, 0, 0, SRCCOPY);
}
static P2 straight(P2 a, P2 b, int kind) { // with Shift: a square, or an arrow along one of eight directions
    if (GetKeyState(VK_SHIFT) >= 0) return b;
    float dx = b.x - a.x, dy = b.y - a.y;
    if (kind == ARROW) {
        float len = std::sqrt(dx * dx + dy * dy), an = std::round(std::atan2(dy, dx) / .7853982f) * .7853982f;
        return {a.x + len * std::cos(an), a.y + len * std::sin(an)};
    }
    float n = std::max(std::abs(dx), std::abs(dy));
    return {a.x + (dx < 0 ? -n : n), a.y + (dy < 0 ? -n : n)};
}
static LRESULT CALLBACK shot_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Shot* q = shot;
    if (!q || q->h != h) return DefWindowProcW(h, m, w, l);
    POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    P2 f{(float)p.x, (float)p.y};
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (ps.rcPaint.right > ps.rcPaint.left && ps.rcPaint.bottom > ps.rcPaint.top) q->paint(dc, ps.rcPaint);
        EndPaint(h, &ps);
        return 0;
    }
#ifdef BARQ_PROF
    case WM_APP + 77: { // for tests: a picture of it, as every other window gives one
        Dib b;
        HDC dc = nullptr;
        if (!b.make(q->raw.w, q->raw.h)) return 0;
        dc = b.dc, q->paint(dc, {0, 0, b.w, b.h}), GdiFlush();
        BITMAPFILEHEADER fh{0x4d42, (DWORD)(54 + b.w * b.h * 4), 0, 0, 54};
        BITMAPINFOHEADER ih{40, b.w, -b.h, 1, 32};
        for (int i = 0; i < b.w * b.h; ++i) b.px[i] |= 0xff000000;
        string o((char*)&fh, 14);
        o.append((char*)&ih, 40).append((char*)b.px, (size_t)b.w * b.h * 4);
        write_file(data_dir() + fmt(L"\\s%lld.bmp", (long long)h), o);
        return 1;
    }
#endif
    case WM_SETCURSOR: {
        if (LOWORD(l) != HTCLIENT) break;
        POINT c;
        GetCursorPos(&c), ScreenToClient(h, &c);
        int e = q->edges ? q->edges : q->edge_at(c);
        bool in = PtInRect(&q->sel, c);
        SetCursor(LoadCursorW(nullptr, !q->chosen ? IDC_CROSS : e == 3 || e == 12 ? IDC_SIZENWSE : e == 6 || e == 9 ? IDC_SIZENESW : e & 5 ? IDC_SIZEWE : e ? IDC_SIZENS : in ? q->tool == TEXT ? IDC_IBEAM : IDC_CROSS : IDC_ARROW));
        return TRUE;
    }
    case WM_LBUTTONDBLCLK:
    case WM_LBUTTONDOWN: {
        if (q->typing) { q->typed(); return 0; } // a click beside the text ends it
        if (!q->chosen) { q->a = p, q->sel = {p.x, p.y, p.x, p.y}, q->down = true, SetCapture(h), InvalidateRect(h, nullptr, FALSE); return 0; }
        if (int e = q->edge_at(p)) { q->edges = e, q->a = p, SetCapture(h), q->around(q->sel); return 0; }
        if (!PtInRect(&q->sel, p)) {
            if (q->marks.empty()) q->chosen = false, q->bar->hide(false), q->bar = nullptr, SendMessageW(h, m, w, l); // another part
            return 0;
        }
        q->now = {q->tool, {f}, rgb(colours[q->col]), q->width()};
        if (q->tool == TEXT) { q->typing = true, q->redraw(box_of(q->now)), q->touch_bar(); return 0; }
        q->drawing = true, SetCapture(h), q->redraw(box_of(q->now));
        return 0;
    }
    case WM_MOUSEMOVE: {
        if (q->down) {
            q->around(q->sel);
            q->sel = {std::max(0L, std::min(q->a.x, p.x)), std::max(0L, std::min(q->a.y, p.y)), std::min((LONG)q->raw.w, std::max(q->a.x, p.x)), std::min((LONG)q->raw.h, std::max(q->a.y, p.y))};
            q->around(q->sel);
        } else if (q->edges) {
            q->around(q->sel);
            int least = (int)(12 * q->k), dx = p.x - q->a.x, dy = p.y - q->a.y;
            RECT& s = q->sel;
            q->a = p;
            if (q->edges & 1) s.left = std::clamp((int)s.left + dx, 0, (int)s.right - least);
            if (q->edges & 2) s.top = std::clamp((int)s.top + dy, 0, (int)s.bottom - least);
            if (q->edges & 4) s.right = std::clamp((int)s.right + dx, (int)s.left + least, q->raw.w);
            if (q->edges & 8) s.bottom = std::clamp((int)s.bottom + dy, (int)s.top + least, q->raw.h);
            q->around(q->sel);
        } else if (q->drawing) {
            auto& n = q->now;
            if (n.kind == PEN) {
                P2 e = n.p.back();
                if (std::abs(e.x - f.x) + std::abs(e.y - f.y) < 3) return 0;
                n.p.push_back(f);
                Mark tail = n; // only the end of the line looks different now
                if (tail.p.size() > 4) tail.p.erase(tail.p.begin(), tail.p.end() - 4);
                RECT r = box_of(tail);
                InflateRect(&r, (int)n.w * 2, (int)n.w * 2), q->redraw(r);
                return 0;
            }
            q->redraw(box_of(n)), n.p.resize(1), n.p.push_back(straight(n.p[0], f, n.kind)), q->redraw(box_of(n));
        }
        return 0;
    }
    case WM_LBUTTONUP:
        if (q->down) {
            q->down = false, ReleaseCapture();
            RECT s = q->sel;
            if (s.right - s.left < 6 || s.bottom - s.top < 6) { // a click: this whole screen
                MONITORINFO mi{sizeof mi};
                GetMonitorInfoW(MonitorFromPoint({p.x + q->v.left, p.y + q->v.top}, MONITOR_DEFAULTTONEAREST), &mi);
                s = mi.rcMonitor, OffsetRect(&s, -q->v.left, -q->v.top);
            }
            q->choose(s);
        } else if (q->edges) q->edges = 0, ReleaseCapture(), q->choose(q->sel);
        else if (q->drawing) {
            q->drawing = false, ReleaseCapture();
            RECT r = rect_of(q->now);
            q->redraw(box_of(q->now));
            if (q->now.kind == PEN || r.right - r.left + r.bottom - r.top > 6) q->add(q->now), q->touch_bar();
        }
        return 0;
    case WM_CAPTURECHANGED: // something came in between
        if (q->down) q->down = false, q->sel = {}, InvalidateRect(h, nullptr, FALSE);
        if (q->drawing) q->drawing = false, q->redraw(box_of(q->now));
        if (q->edges) q->edges = 0, q->choose(q->sel);
        return 0;
    case WM_RBUTTONUP:
        if (!q->chosen) shot_close();
        else if (q->marks.empty() && !q->any()) q->chosen = false, q->bar->hide(false), q->bar = nullptr, InvalidateRect(h, nullptr, FALSE);
        return 0;
    case WM_CHAR:
        if (!q->typing || w < 32 || w == 127) return 0;
        q->redraw(box_of(q->now)), q->now.t += (wchar_t)w, q->redraw(box_of(q->now));
        return 0;
    case WM_KEYDOWN: {
        bool ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0;
        if (q->any() && !q->typing && w != VK_ESCAPE) return 0;
        if (q->typing && w == VK_ESCAPE) { q->undo(); return 0; }
        if (w == VK_ESCAPE) { shot_close(); return 0; }
        if (!q->chosen) return 0;
        if (q->typing) {
            wstring& t = q->now.t;
            RECT was = box_of(q->now);
            if (w == VK_BACK && !t.empty()) { bool two = t.size() > 1 && t.back() >= 0xdc00 && t.back() <= 0xdfff; t.resize(t.size() - (two ? 2 : 1)); }
            else if (w == VK_RETURN && GetKeyState(VK_SHIFT) < 0) t += L'\n';
            else if (w == VK_RETURN) { q->typed(); return 0; }
            else if (ctrl && w == 'V') {
                if (!OpenClipboard(h)) return 0;
                if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) if (auto* c = (const wchar_t*)GlobalLock(d)) { for (wstring s(c, wcsnlen(c, 500)); wchar_t x : s) if (x >= 32 || x == L'\n') t += x; GlobalUnlock(d); }
                CloseClipboard();
            }
            if (!ctrl || w == 'V') { q->redraw(was), q->redraw(box_of(q->now)); return 0; }
        }
        if (ctrl && w == 'Z') q->undo();
        else if (ctrl && w == 'Y') q->redo();
        else if ((ctrl && w == 'C') || w == VK_RETURN) shot_out(false);
        else if (ctrl && w == 'S') shot_out(true);
        else if (!ctrl && w == 'P') shot_float();
        else if (!ctrl && w >= '1' && w < '1' + TOOLS) q->set_tool((int)w - '1');
        return 0;
    }
    case WM_ACTIVATE: // the user went somewhere else; only a drawing is worth staying for
        if (LOWORD(w) == WA_INACTIVE && q->marks.empty() && !q->typing) shot_close();
        return 0;
    case WM_DISPLAYCHANGE:
    case WM_CLOSE: shot_close(); return 0;
    case WM_DPICHANGED: return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void shot_open() {
    if (shot) { shot_close(); return; }
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = shot_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqShot";
        RegisterClassW(&c), cls = true;
    }
    tip_hide();
    auto* s = new Shot;
    s->v = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN)};
    s->v.right = s->v.left + GetSystemMetrics(SM_CXVIRTUALSCREEN), s->v.bottom = s->v.top + GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (!s->raw.make(s->v.right - s->v.left, s->v.bottom - s->v.top)) { delete s; return; }
    HDC sc = GetDC(nullptr);
    BitBlt(s->raw.dc, 0, 0, s->raw.w, s->raw.h, sc, s->v.left, s->v.top, SRCCOPY);
    GdiFlush(), ReleaseDC(nullptr, sc);
#ifdef BARQ_PROF // for tests: a stage nobody sees has no picture of its own
    if (PathFileExistsW((data_dir() + L"\\shot.test").c_str())) {
        struct Q { Shot* s; } q{s};
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR, HDC, LPRECT r, LPARAM p) -> BOOL {
            Shot* s = ((Q*)p)->s;
            int w = r->right - r->left, h = r->bottom - r->top;
            auto px = demo_wall(w, h);
            for (int y = 0; y < h; ++y) memcpy(s->raw.px + (size_t)(r->top - s->v.top + y) * s->raw.w + r->left - s->v.left, px.data() + (size_t)y * w, w * 4);
            for (int y = 60; y + 40 < h; y += 90) tag(s->raw.dc, {r->left - s->v.left + 60, r->top - s->v.top + y, r->left - s->v.left + 560, r->top - s->v.top + y + 36}, L"4929 1234 5678 9010  secret words", 22);
            return TRUE;
        }, (LPARAM)&q);
        GdiFlush();
    }
#endif
    s->tool = std::clamp((int)cfg.f("shot.tool", 0), 0, TOOLS - 1);
    swscanf_s(cfg.s("shot.look", L"0,1").c_str(), L"%d,%d", &s->col, &s->size);
    s->col = std::clamp(s->col, 0, 5), s->size = std::clamp(s->size, 0, 2);
    shot = s;
    s->h = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"BarqShot", L"Barq", WS_POPUP, s->v.left, s->v.top, s->raw.w, s->raw.h, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    ShowWindow(s->h, SW_SHOW);
    activate(s->h);
}
bool shot_fits(int w, int h) { // a screen shows all of it, with its real dots
    POINT p;
    GetCursorPos(&p);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    return w > 0 && h > 0 && w <= mi.rcMonitor.right - mi.rcMonitor.left && h <= mi.rcMonitor.bottom - mi.rcMonitor.top;
}
void shot_edit(vector<uint32_t> px, int w, int h) { // the picture lies in the middle of the screen with the mouse, the tools are there at once
    if (shot || px.size() != (size_t)w * h || !shot_fits(w, h)) return;
    shot_open();
    if (!shot) return;
    POINT p;
    GetCursorPos(&p);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& m = mi.rcMonitor;
    int x = (m.left + m.right - w) / 2 - shot->v.left, y = (m.top + m.bottom - h) / 2 - shot->v.top;
    for (int i = 0; i < h; ++i) for (int j = 0; j < w; ++j) shot->raw.px[(size_t)(y + i) * shot->raw.w + x + j] = px[(size_t)i * w + j] | 0xff000000;
    shot->choose({x, y, x + w, y + h});
}
void shot_soon() {
    panels_close();
    SetTimer(host, 100, 260, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), shot_open(); });
}
bool shot_key_free = true;
void shot_keys() {
    wstring k = cfg.s("shot.key", L"s");
    UnregisterHotKey(host, 100);
    shot_key_free = k == L"off" || RegisterHotKey(host, 100, MOD_NOREPEAT | (k == L"s" ? MOD_CONTROL | MOD_ALT : k == L"ctrlprint" ? MOD_CONTROL : 0), k == L"s" ? 'S' : VK_SNAPSHOT);
}

bool selftest_shot() {
    // black and white stripes one pixel wide: under the squares only grey may be left
    Dib d;
    if (!d.make(200, 120)) return false;
    for (int i = 0; i < 200 * 120; ++i) d.px[i] = i % 2 ? 0xffffffff : 0xff000000;
    vector<Mark> v = {{BLUR, {{1040, 1020}, {1000, 990}}, {}, 4}, {BOX, {{1100, 1020}, {1180, 1080}}, rgb(0xff0000), 4}, {ARROW, {{1010, 1100}, {1080, 1100}}, rgb(0x00ff00), 4}};
    put(d, {1000, 1000}, v.data(), v.size());
    auto at = [&](int x, int y) { return d.px[y * 200 + x] & 0xffffff; };
    bool ok = true;
    for (int y = 0; y < 20; ++y) for (int x = 0; x < 40; ++x) { int g = at(x, y) & 255; ok &= g > 100 && g < 155; }
    ok &= at(41, 5) == 0xffffff && at(40, 5) == 0 && at(140, 20) == 0xff0000 && at(140, 50) == 0 && at(40, 100) == 0x00ff00;
    // text reaches to the right, Arabic to the left; the box of a mark holds all of it
    RECT e = box_of({TEXT, {{100, 50}}, {}, 4, L"Hello"}), a = box_of({TEXT, {{100, 50}}, {}, 4, L"مرحبا"});
    ok &= e.right > 130 && e.left > 70 && a.left < 70 && a.right < 130 && e.top < 50 && e.bottom > 50;
    vector<uint32_t> px(d.px, d.px + 200 * 120);
    string png = png_of(px, 200, 120);
    ok &= png.size() > 100 && png.compare(1, 3, "PNG") == 0;
    return ok;
}

// ================================================================ for others: drawing on the screen, the GIF recorder, the QR window (ink.cpp, gif.cpp, qr.cpp)
void mark_draw(Pic& p, int kind, const vector<P2>& at, Col c, float w) { draw(p, {kind, at, c, w}); }
RECT mark_box(int kind, const vector<P2>& at, float w) { return box_of({kind, at, {}, w}); }
void shot_pick(const wstring& hint, std::function<void(RECT)> done) { // only which part of the screen
    if (!shot) shot_open();
    if (shot) pick_hint = hint, pick = std::move(done), InvalidateRect(shot->h, nullptr, FALSE);
}
void shot_pick_pixels(const wstring& hint, std::function<void(vector<uint32_t>, int, int)> done) {
    if (!shot) shot_open();
    if (shot) pick_hint = hint, pick_px = std::move(done), InvalidateRect(shot->h, nullptr, FALSE);
}
string png_bytes(const vector<uint32_t>& px, int w, int h) { return png_of(px, w, h); }
bool picture_copy(const vector<uint32_t>& px, int w, int h, const string& png) { return to_clipboard(px, w, h, png); }
wstring shot_name(const wchar_t* ext) { return new_name(ext); }
