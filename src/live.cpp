// The process the moving wallpapers and the little characters live in: Barq.exe --live. It is one of
// its own for two reasons. All of its memory is gone the moment nobody wants them any more, and a
// window behind the icons shares its input with Explorer, which must never have to wait for Barq.
#include "core.h"
#include <shobjidl.h>

// ================================================================ pictures that move
void Gif::shut() { d.Reset(); if (f != INVALID_HANDLE_VALUE) CloseHandle(f), f = INVALID_HANDLE_VALUE; }
static UINT meta(IWICMetadataQueryReader* q, const wchar_t* k, UINT def = 0) {
    PROPVARIANT v;
    PropVariantInit(&v);
    UINT o = def;
    if (q && SUCCEEDED(q->GetMetadataByName(k, &v))) o = v.vt == VT_UI1 ? v.bVal : v.vt == VT_UI2 ? v.uiVal : v.vt == VT_UI4 ? v.ulVal : def;
    PropVariantClear(&v);
    return o;
}
bool Gif::open(const wstring& file) {
    shut(), n = w = h = at = 0, undo = 0, px.clear(), before.clear();
    f = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    ComPtr<IWICBitmapFrameDecode> one;
    if (f == INVALID_HANDLE_VALUE || FAILED(wic->CreateDecoderFromFileHandle((ULONG_PTR)f, nullptr, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrameCount(&n)) || !n || FAILED(d->GetFrame(0, &one))) return shut(), false;
    GUID kind{};
    d->GetContainerFormat(&kind);
    if (kind != GUID_ContainerFormatGif) n = 1; // an icon or a TIFF has several pictures, not a film
    one->GetSize(&w, &h);
    if (n > 1) {
        ComPtr<IWICMetadataQueryReader> q;
        d->GetMetadataQueryReader(&q);
        w = std::max(w, meta(q.Get(), L"/logscrdesc/Width")), h = std::max(h, meta(q.Get(), L"/logscrdesc/Height"));
    }
    if (!w || !h || (uint64_t)w * h > 34000000) return shut(), false; // larger than 8K
    px.assign((size_t)w * h, 0);
    return true;
}
int Gif::next() {
    if (!d) return 0;
    if (!at) std::fill(px.begin(), px.end(), 0);
    else if (undo == 2) for (int y = last.top; y < last.bottom; ++y) std::fill_n(px.begin() + (size_t)y * w + last.left, last.right - last.left, 0);
    else if (undo == 3 && before.size() == px.size()) px = before;
    ComPtr<IWICBitmapFrameDecode> one;
    ComPtr<IWICMetadataQueryReader> q;
    ComPtr<IWICFormatConverter> c;
    UINT fw = 0, fh = 0;
    if (FAILED(d->GetFrame(at, &one))) return shut(), 0;
    if (n > 1) one->GetMetadataQueryReader(&q);
    one->GetSize(&fw, &fh);
    int x0 = meta(q.Get(), L"/imgdesc/Left"), y0 = meta(q.Get(), L"/imgdesc/Top"), wait = meta(q.Get(), L"/grctlext/Delay") * 10;
    undo = meta(q.Get(), L"/grctlext/Disposal");
    if (undo == 3) before = px;
    vector<uint32_t> o((size_t)fw * fh);
    wic->CreateFormatConverter(&c);
    if (SUCCEEDED(c->Initialize(one.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(c->CopyPixels(nullptr, fw * 4, (UINT)o.size() * 4, (BYTE*)o.data())))
        for (UINT y = 0; y < fh && y + y0 < h; ++y) for (UINT x = 0; x < fw && x + x0 < w; ++x) {
            uint32_t p = o[(size_t)y * fw + x], &t = px[(size_t)(y + y0) * w + x + x0], a = p >> 24;
            if (a == 255) t = p;
            else if (a) { uint32_t r = 0; for (int s = 0; s < 32; s += 8) r |= std::min(255u, (p >> s & 255) + (t >> s & 255) * (255 - a) / 255) << s; t = r; }
        }
    last = {(LONG)std::min((UINT)x0, w), (LONG)std::min((UINT)y0, h), (LONG)std::min(x0 + fw, w), (LONG)std::min(y0 + fh, h)};
    at = (at + 1) % n;
    if (n == 1) return shut(), 0;
    return wait < 20 ? 100 : wait; // like the browsers
}

// ================================================================ one screen
vector<HMONITOR> screens_all() {
    vector<HMONITOR> ms;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM l) -> BOOL {
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        auto& v = *(vector<HMONITOR>*)l;
        v.insert(mi.dwFlags & MONITORINFOF_PRIMARY ? v.begin() : v.end(), m);
        return TRUE;
    }, (LPARAM)&ms);
    return ms;
}
string live_key(HMONITOR m) {
    wstring n = mon_name(m);
    return "live.at." + utf8(n.substr(n.find_last_of(L'\\') + 1));
}
wstring live_file(const wstring& k) { return k.rfind(L"gif:", 0) == 0 || k.rfind(L"vid:", 0) == 0 || k.rfind(L"pic:", 0) == 0 ? k.substr(4) : L""; }
wstring live_of(HMONITOR m) { return cfg.b("live.on", true) ? cfg.s(live_key(m).c_str()) : L""; }

struct Sheet { // a picture GDI and Direct2D can both use
    HDC dc = nullptr;
    void* bits = nullptr;
    HBITMAP b = nullptr;
    int w = 0, h = 0;
    void size(int w_, int h_) {
        if (w_ <= w && h_ <= h) return;
        w_ = std::max(w, w_), h_ = std::max(h, h_), drop();
        BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w_, -h_, 1, 32, BI_RGB}};
        dc = CreateCompatibleDC(nullptr), b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0), SelectObject(dc, b), w = w_, h = h_;
    }
    void drop() { if (dc) DeleteDC(dc); if (b) DeleteObject(b); dc = nullptr, b = nullptr, w = h = 0; }
    ~Sheet() { drop(); }
};
// Everything that moved is painted in one go: the parts lie next to each other on this bench, with
// what is behind them, and go to the screen from there. Starting to paint costs more than painting.
struct Bench {
    ComPtr<IWICBitmap> b;
    ComPtr<ID2D1RenderTarget> t;
    int w = 0, h = 0;
    bool size(int w_, int h_) {
        if (t && w_ <= w && h_ <= h) return true;
        drop();
        auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
        if (FAILED(wic->CreateBitmap(w_, h_, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &b)) || FAILED(d2->CreateWicBitmapRenderTarget(b.Get(), p, &t))) return drop(), false;
        w = w_, h = h_;
        return true;
    }
    uint32_t* lock(ComPtr<IWICBitmapLock>& l, DWORD how, UINT& stride) {
        WICRect r{0, 0, w, h};
        UINT n;
        BYTE* p = nullptr;
        return SUCCEEDED(b->Lock(&r, how, &l)) && SUCCEEDED(l->GetStride(&stride)) && SUCCEEDED(l->GetDataPointer(&n, &p)) ? (stride /= 4, (uint32_t*)p) : nullptr;
    }
    void drop() { t.Reset(), b.Reset(), w = h = 0; }
};
static Bench bench;
static bool pointer(POINT& p) {
#ifdef BARQ_PROF // for tests: 1 a mouse that goes round on the main screen, 2 and 3 one that stays in a corner
    if (int n = (int)cfg.f("live.test", 0)) {
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY), &mi);
        auto& r = mi.rcMonitor;
        float t = GetTickCount64() % 1000000 / 1000.f, x = n == 1 ? .5f + .45f * sinf(t * 1.3f) : n == 2 ? .97f : .03f, y = n == 1 ? .5f + .4f * sinf(t * .9f) : n == 2 ? .8f : .2f;
        return p = {(LONG)(r.left + (r.right - r.left) * x), (LONG)(r.top + (r.bottom - r.top) * y)}, true;
    }
#endif
    return GetCursorPos(&p);
}
struct Desk {
    HMONITOR mon = nullptr;
    RECT r{};
    HWND h = nullptr;
    wstring kind;
    long long stamp = 0;                   // when the file of a wallpaper of layers was written
    std::unique_ptr<Scene> scene;
    Gif gif;
    std::unique_ptr<Film> film;
    Sheet back;
    ULONGLONG due = 0, last = 0;
    bool covered = false;
    int w() const { return r.right - r.left; }
    int hh() const { return r.bottom - r.top; }

    // Depth: what is painted is a little larger than the screen, and the screen looks at a part of it that the
    // mouse moves softly. Only the screen with the mouse on it moves; the others stay as they were left.
    int margin = 0;
    P2 look, want; // where it looks, from the middle, and where it wants to
    int ox = 0, oy = 0; // the same in whole dots
    P2 lamp{-1e5f, -1e5f}, lamp_was = lamp;
    bool pic = false;
    int vx() const { return margin + ox; }
    int vy() const { return margin + oy; }
    static bool deep_of(const wstring& k) { return k.rfind(L"pic:", 0) == 0 || (cfg.b("live.depth", false) && k.rfind(L"gif:", 0) && k.rfind(L"vid:", 0)); }
    POINT at(const Scene::Bit& b) const { // from the scene to the screen
        if (!margin) return {0, 0};
        P2 n = scene->near_(b);
        return {-vx() - lroundf(ox * n.x), -vy() - lroundf(oy * n.y)};
    }
    static bool in(const Scene::Bit& b, POINT a, RECT c) { return b.box.x + a.x < c.right && b.box.r() + a.x > c.left && b.box.y + a.y < c.bottom && b.box.b() + a.y > c.top; }
    bool gaze(POINT p, float dt) { // true: it looks somewhere else now
        if (!margin) return false;
        if (PtInRect(&r, p)) want = {(p.x - r.left - w() / 2.f) / (w() / 2.f) * margin, (p.y - r.top - hh() / 2.f) / (hh() / 2.f) * margin * .7f};
        float f = std::min(1.f, dt * 4.5f);
        look.x += (want.x - look.x) * f, look.y += (want.y - look.y) * f;
        auto whole = [](float now, float to, int was) { return std::abs(now - was) < .75f && std::abs(to - was) < 1 ? was : (int)lroundf(now); }; // the last bit is not worth a picture
        int x = std::clamp(whole(look.x, want.x, ox), -margin, margin), y = std::clamp(whole(look.y, want.y, oy), -margin, margin);
        bool other = x != ox || y != oy;
        ox = x, oy = y;
        return other;
    }
    RECT lamp_box(P2 q) const { int n = (int)(230 * scene->k); return {(int)q.x - n - 1, (int)q.y - n - 1, (int)q.x + n + 2, (int)q.y + n + 2}; }

    bool load() {
        if (kind.rfind(L"gif:", 0) == 0) { if (!gif.open(kind.substr(4))) return false; gif.next(); return true; }
        if (kind.rfind(L"vid:", 0) == 0) {
            film = std::make_unique<Film>();
            if (film->open(kind.substr(4)) && film->next(w(), hh(), 1)) return true;
            live_say(L"-film:" + kind.substr(4));
            return false;
        }
        if (deep_of(kind)) margin = std::max(10, (int)(std::min(hh() / 1080.f, w() / 900.f) * 26));
        if (kind.rfind(L"pic:", 0) == 0) {
            vector<uint32_t> px;
            if (!picture_read(kind.substr(4), w() + 2 * margin, hh() + 2 * margin, px)) return false;
            pic = true, back.size(w() + 2 * margin, hh() + 2 * margin), memcpy(back.bits, px.data(), px.size() * 4);
            return true;
        }
        scene = scene_make(kind, w() + 2 * margin, hh() + 2 * margin);
        if (!scene) return false;
        scene->live = true, scene->deep = margin > 0, back.size(w() + 2 * margin, hh() + 2 * margin), behind();
        return true;
    }
    void behind() {
        memset(back.bits, 0, (size_t)back.w * back.h * 4);
        pic_on(back.dc, w() + 2 * margin, hh() + 2 * margin, [&](Pic& p) { scene->back(p); });
    }
    void patch(HDC to, RECT c) { // paints this part of the screen
        RECT all{0, 0, w(), hh()};
        if (!IntersectRect(&c, &c, &all)) return;
        if (film) {
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w(), -hh(), 1, 32, BI_RGB}};
            if (film->px.size() == (size_t)w() * hh()) SetDIBitsToDevice(to, 0, 0, w(), hh(), 0, 0, 0, hh(), film->px.data(), &bi, DIB_RGB_COLORS);
            return;
        }
        if (pic) { BitBlt(to, c.left, c.top, c.right - c.left, c.bottom - c.top, back.dc, c.left + vx(), c.top + vy(), SRCCOPY); return; }
        if (!scene) {
            float k = std::max(w() / (float)gif.w, hh() / (float)gif.h), sw = w() / k, sh = hh() / k;
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), (LONG)gif.w, -(LONG)gif.h, 1, 32, BI_RGB}};
            SetStretchBltMode(to, k > .99f && k < 1.01f ? COLORONCOLOR : HALFTONE), SetBrushOrgEx(to, 0, 0, nullptr);
            StretchDIBits(to, 0, 0, w(), hh(), (int)((gif.w - sw) / 2), (int)((gif.h - sh) / 2), (int)sw, (int)sh, gif.px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
            return;
        }
        many(to, {c});
    }
    struct Spot { RECT c; int x, y; };
    void many(HDC to, vector<RECT> v) { // these parts of the screen
        if (scene->cuts()) {
            static vector<uint32_t> px;
            for (auto& c : v) {
                int cw = c.right - c.left, ch = c.bottom - c.top;
                if (px.size() < (size_t)cw * ch) px.resize((size_t)cw * ch);
                for (int y = 0; y < ch; ++y) memcpy(px.data() + (size_t)y * cw, (uint32_t*)back.bits + (size_t)(c.top + y + (margin ? vy() : 0)) * back.w + c.left + (margin ? vx() : 0), cw * 4);
                for (auto& b : scene->bits) if (POINT a = at(b); in(b, a, c)) scene->put(px.data(), {c.left - a.x, c.top - a.y, c.right - a.x, c.bottom - a.y}, b);
                BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), cw, -ch, 1, 32, BI_RGB}};
                SetDIBitsToDevice(to, c.left, c.top, cw, ch, 0, 0, 0, ch, px.data(), &bi, DIB_RGB_COLORS);
            }
            if (px.size() > 700000) px.clear(), px.shrink_to_fit(); // the whole screen is rare
            return;
        }
        const int TW = std::max(w(), 1024), TH = 640;
        if (!bench.size(TW, TH)) return;
        for (size_t i = 0; i < v.size(); ++i) while (v[i].bottom - v[i].top > TH) { RECT q = v[i]; q.bottom = q.top + TH, v[i].top = q.bottom, v.push_back(q); }
        std::sort(v.begin(), v.end(), [](RECT& a, RECT& b) { return a.bottom - a.top > b.bottom - b.top; });
        vector<Spot> s;
        int x = 0, y = 0, row = 0;
        for (auto& c : v) {
            int cw = c.right - c.left, ch = c.bottom - c.top;
            if (x + cw > TW) x = 0, y += row, row = 0;
            if (y + ch > TH) some(to, s), s.clear(), x = y = row = 0;
            s.push_back({c, x, y}), x += cw, row = std::max(row, ch);
        }
        some(to, s);
    }
    void some(HDC to, const vector<Spot>& s) {
        if (s.empty()) return;
        UINT n = 0;
        {
            PROF("1 behind");
            ComPtr<IWICBitmapLock> l;
            uint32_t* p = bench.lock(l, WICBitmapLockWrite, n);
            if (!p) return;
            for (auto& q : s) for (LONG y = q.c.top; y < q.c.bottom; ++y) memcpy(p + (size_t)(q.y + y - q.c.top) * n + q.x, (uint32_t*)back.bits + (size_t)(y + (margin ? vy() : 0)) * back.w + q.c.left + (margin ? vx() : 0), (q.c.right - q.c.left) * 4);
        }
        bench.t->BeginDraw(), bench.t->SetTransform(D2D1::Matrix3x2F::Identity());
        {
            PROF("2 scene");
            Pic p(bench.t.Get());
            for (auto& q : s) {
                RECT c = q.c;
                bench.t->PushAxisAlignedClip({(float)q.x, (float)q.y, (float)(q.x + c.right - c.left), (float)(q.y + c.bottom - c.top)}, D2D1_ANTIALIAS_MODE_ALIASED);
                p.push((float)(q.x - c.left), (float)(q.y - c.top));
                if (Col l = scene->lamp(); margin && l.a > 0) if (RECT z = lamp_box(lamp), cut; IntersectRect(&cut, &z, &c)) p.glow(lamp.x, lamp.y, 230 * scene->k, l);
                for (auto& b : scene->bits) if (POINT a = at(b); in(b, a, c)) {
                    if (margin) p.push((float)a.x, (float)a.y);
                    scene->draw(p, b);
                    if (margin) p.pop();
                }
                p.pop(), bench.t->PopAxisAlignedClip();
            }
        }
        { PROF("3 end"); if (FAILED(bench.t->EndDraw())) { bench.drop(); return; } }
        PROF("4 out");
        ComPtr<IWICBitmapLock> l;
        uint32_t* p = bench.lock(l, WICBitmapLockRead, n);
        if (!p) return;
        for (auto& q : s) {
            int cw = q.c.right - q.c.left, ch = q.c.bottom - q.c.top;
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), (LONG)n, -ch, 1, 32, BI_RGB}};
            SetDIBitsToDevice(to, q.c.left, q.c.top, cw, ch, q.x, 0, 0, ch, p + (size_t)q.y * n, &bi, DIB_RGB_COLORS);
        }
    }
    int step() { // the next picture; returns the time until the one after it
        PROF("step");
        HDC dc = GetDC(h);
        int wait = 0;
        if (film) {
            if ((wait = film->next(w(), hh(), (int)(1000 / std::clamp(cfg.f("live.fps", 15), 4.f, 60.f)) - 8)) > 0) patch(dc, {0, 0, w(), hh()});
        } else if (pic) {
            ULONGLONG now = GetTickCount64();
            POINT p{};
            pointer(p);
            bool moves = gaze(p, last ? std::min(.2f, (now - last) / 1000.f) : .03f);
            last = now;
            if (moves) patch(dc, {0, 0, w(), hh()});
            wait = moves || std::abs(want.x - look.x) + std::abs(want.y - look.y) > 1.5f ? (int)(1000 / std::clamp(cfg.f("live.fps", 15), 4.f, 30.f)) : 180; // nobody moves the mouse
        } else if (!scene) {
            if (gif.n > 1) wait = std::max((int)(1000 / cfg.f("live.fps", 15)), gif.next()), patch(dc, {0, 0, w(), hh()});
        } else {
            wait = (int)(1000 / std::clamp(cfg.f("live.fps", 15), 4.f, 60.f));
            ULONGLONG now = GetTickCount64();
            POINT p{(r.left + r.right) / 2, r.top + (r.bottom - r.top) / 3};
            if (cfg.b("live.mouse", true) || margin) pointer(p);
            float dt = last ? std::min(.2f, (now - last) / 1000.f) : .03f;
            bool moves = gaze(p, dt);
            scene->step(dt, {(float)(p.x - r.left + (margin ? vx() : 0)), (float)(p.y - r.top + (margin ? vy() : 0))});
            last = now;
            vector<RECT> v;
            RECT all{0, 0, w(), hh()};
            if (scene->stale) scene->stale = false, behind(), v.push_back(all);
            else if (moves) v.push_back(all);
            if (margin && scene->lamp().a > 0) {
                P2 to = PtInRect(&r, p) ? P2{(float)(p.x - r.left), (float)(p.y - r.top)} : lamp;
                if (lamp.x < -9e4f) lamp = to;
                P2 q{lamp.x + (to.x - lamp.x) * std::min(1.f, dt * 7), lamp.y + (to.y - lamp.y) * std::min(1.f, dt * 7)};
                if (std::abs(q.x - lamp_was.x) + std::abs(q.y - lamp_was.y) > 2) { if (RECT a = lamp_box(lamp_was), b = lamp_box(q), u; !moves) { UnionRect(&u, &a, &b); if (IntersectRect(&u, &u, &all)) v.push_back(u); } lamp = lamp_was = q; }
            }
            if (!v.empty() && EqualRect(&v[0], &all)) for (auto& b : scene->bits) b.dirty = false, b.was = b.box; // all of it is painted anyway
            auto add = [&](RECT q) { if (IntersectRect(&q, &q, &all)) v.push_back(q); };
            for (auto& b : scene->bits) {
                if (!b.dirty) continue;
                auto whole = [](Rc q) { return RECT{(int)floorf(q.x), (int)floorf(q.y), (int)ceilf(q.r()), (int)ceilf(q.b())}; };
                POINT a = at(b);
                auto there = [&](Rc q) { q.x += a.x, q.y += a.y; return whole(q); };
                RECT now_ = there(b.box), was = there(b.was), u;
                UnionRect(&u, &now_, &was);
                auto area = [](RECT q) { return (double)(q.right - q.left) * (q.bottom - q.top); };
                if (b.keep > 0 && EqualRect(&was, &now_)) u.bottom -= (int)b.keep, now_ = was = u;
                b.dirty = false, b.was = b.box;
                if (area(u) > 1.5 * (area(now_) + area(was))) add(was), add(now_); // it jumped
                else add(u);
            }
            if (scene->cuts()) for (bool more = true; more;) { // what overlaps is painted once, not twice
                more = false;
                auto area = [](RECT q) { return (double)(q.right - q.left) * (q.bottom - q.top); };
                for (size_t i = 0; i < v.size() && !more; ++i) for (size_t j = i + 1; j < v.size(); ++j) {
                    RECT u;
                    UnionRect(&u, &v[i], &v[j]);
                    if (area(u) > area(v[i]) + area(v[j])) continue;
                    v[i] = u, v.erase(v.begin() + j), more = true;
                    break;
                }
            }
            many(dc, v);
        }
        ReleaseDC(h, dc);
        return wait;
    }
    ~Desk() { if (h) SetWindowLongPtrW(h, GWLP_USERDATA, 0), DestroyWindow(h); }
};
static vector<std::unique_ptr<Desk>> desks;
static bool rest = false, dark = false, again = false; // rest: a game, a locked PC; dark: the screens are off
static DWORD parent_pid = 0;

static LRESULT CALLBACK desk_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    auto* d = (Desk*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        if (d) d->patch(dc, ps.rcPaint);
        EndPaint(h, &ps);
        return 0;
    }
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
#ifdef BARQ_PROF
    if (m == WM_APP + 77 && d) { // for tests: the whole picture as a file
        bool cut = d->scene && d->scene->cuts();
        float x0 = d->margin ? (float)d->vx() : 0, y0 = d->margin ? (float)d->vy() : 0;
        auto px = pic_pixels(d->w(), d->hh(), [&](Pic& p) {
            if (!d->scene) return;
            p.push(-x0, -y0), d->scene->back(p), p.pop();
            if (d->margin && d->scene->lamp().a > 0) p.glow(d->lamp.x, d->lamp.y, 230 * d->scene->k, d->scene->lamp());
            if (!cut) for (auto& b : d->scene->bits) { POINT a = d->at(b); p.push((float)a.x, (float)a.y), d->scene->draw(p, b), p.pop(); }
        });
        if (d->pic) for (int y = 0; y < d->hh(); ++y) memcpy(px.data() + (size_t)y * d->w(), (uint32_t*)d->back.bits + (size_t)(y + d->vy()) * d->back.w + d->vx(), d->w() * 4);
        if (d->film) px = d->film->px;
        if (cut) for (auto& b : d->scene->bits) { POINT a = d->at(b); d->scene->put(px.data(), {-a.x, -a.y, d->w() - a.x, d->hh() - a.y}, b); }
        { // what is really on the screen, put together from the parts, has to be the same
            Sheet s;
            s.size(d->w(), d->hh());
            HDC dc = GetDC(h);
            BitBlt(s.dc, 0, 0, d->w(), d->hh(), dc, 0, 0, SRCCOPY), GdiFlush(), ReleaseDC(h, dc);
            int off = 0;
            for (size_t i = 0; i < px.size() && s.bits; ++i) { uint32_t a = px[i], b = ((uint32_t*)s.bits)[i]; for (int c = 0; c < 24; c += 8) if (std::abs((int)(a >> c & 255) - (int)(b >> c & 255)) > 24) { ++off; break; } }
            write_file(data_dir() + L"\\same.txt", std::to_string(off) + " of " + std::to_string(px.size()) + " dots differ, looks at " + std::to_string(d->ox) + "," + std::to_string(d->oy));
        }
        BITMAPFILEHEADER f{0x4d42, (DWORD)(54 + px.size() * 4), 0, 0, 54};
        BITMAPINFOHEADER i{40, d->w(), -d->hh(), 1, 32};
        write_file(data_dir() + L"\\live.bmp", string((char*)&f, 14) + string((char*)&i, 40) + string((char*)px.data(), px.size() * 4));
        return 1;
    }
#endif
    return DefWindowProcW(h, m, w, l);
}
// Explorer keeps the wallpaper and the icons in windows of their own. Ours goes in between.
// Since Windows 11 24H2 all of that is inside Progman, before that it was a WorkerW next to it.
static bool nest(HWND& parent, HWND& above) {
    parent = above = nullptr;
    HWND p = FindWindowW(L"Progman", nullptr);
    if (!p) return true; // no Explorer, then we are the lowest window of all
    DWORD_PTR x;
    SendMessageTimeoutW(p, 0x052C, 0xD, 1, SMTO_ABORTIFHUNG, 1500, &x);
    if (GetWindowLongW(p, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) {
        above = FindWindowExW(p, nullptr, L"SHELLDLL_DefView", nullptr), parent = p;
        return above != nullptr;
    }
    EnumWindows([](HWND h, LPARAM l) -> BOOL {
        if (!FindWindowExW(h, nullptr, L"SHELLDLL_DefView", nullptr)) return TRUE;
        *(HWND*)l = FindWindowExW(nullptr, h, L"WorkerW", nullptr);
        return FALSE;
    }, (LPARAM)&parent);
    return parent != nullptr;
}
static void desk_place(Desk& d, HWND parent, HWND above) {
    RECT q = d.r;
    if (parent) MapWindowPoints(nullptr, parent, (POINT*)&q, 2);
    SetWindowPos(d.h, above ? above : HWND_BOTTOM, q.left, q.top, d.w(), d.hh(), SWP_NOACTIVATE | SWP_SHOWWINDOW);
}
static void desks_build() {
    vector<std::pair<HMONITOR, wstring>> want;
    for (HMONITOR m : screens_all()) if (auto k = live_of(m); !k.empty()) want.push_back({m, k});
    HWND parent = nullptr, above = nullptr;
    vector<std::unique_ptr<Desk>> now;
    bool ok = want.empty() || nest(parent, above);
    if (ok) for (auto& [m, k] : want) {
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        auto i = std::find_if(desks.begin(), desks.end(), [&](auto& d) { return d && d->mon == m && d->kind == k && d->stamp == made_stamp(k) && (d->margin > 0) == Desk::deep_of(k) && EqualRect(&d->r, &mi.rcMonitor) && IsWindow(d->h) && GetAncestor(d->h, GA_PARENT) == (parent ? parent : GetDesktopWindow()); });
        if (i != desks.end()) { now.push_back(std::move(*i)); continue; } // nothing new for this one
        auto d = std::make_unique<Desk>();
        d->mon = m, d->r = mi.rcMonitor, d->kind = k, d->stamp = made_stamp(k);
        if (!d->load()) continue;
        static ATOM cls = 0;
        if (!cls) {
            WNDCLASSW c{};
            c.lpfnWndProc = desk_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqWall", c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            cls = RegisterClassW(&c);
        }
        d->h = CreateWindowExW((parent ? 0 : WS_EX_TOOLWINDOW) | (above ? WS_EX_LAYERED : 0) | WS_EX_NOACTIVATE | WS_EX_NOPARENTNOTIFY, L"BarqWall", L"", parent ? WS_CHILD : WS_POPUP, 0, 0, 1, 1, parent, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!d->h) continue;
        if (above) SetLayeredWindowAttributes(d->h, 0, 255, LWA_ALPHA);
        SetWindowLongPtrW(d->h, GWLP_USERDATA, (LONG_PTR)d.get());
        desk_place(*d, parent, above);
        RedrawWindow(d->h, nullptr, nullptr, RDW_INVALIDATE | RDW_UPDATENOW);
        now.push_back(std::move(d));
    }
    desks = std::move(now);
    if (desks.empty()) bench.drop();
}

// ================================================================ is anybody looking?
static vector<std::pair<HWND, RECT>> open_now;
static void look_around() {
    open_now.clear();
    EnumWindows([](HWND h, LPARAM) -> BOOL {
        if (!IsWindowVisible(h) || IsIconic(h)) return TRUE;
        LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
        if (ex & WS_EX_TRANSPARENT) return TRUE;
        if (ex & WS_EX_LAYERED) { // see-through, or an overlay of the graphics driver
            BYTE a = 0;
            DWORD f = 0;
            if ((ex & WS_EX_TOOLWINDOW) || !GetLayeredWindowAttributes(h, nullptr, &a, &f) || ((f & LWA_ALPHA) && a < 252) || (f & LWA_COLORKEY)) return TRUE;
        }
        DWORD hidden = 0;
        if (SUCCEEDED(DwmGetWindowAttribute(h, DWMWA_CLOAKED, &hidden, sizeof hidden)) && hidden) return TRUE;
        wchar_t c[64]{};
        GetClassNameW(h, c, 64);
        for (const wchar_t* n : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"}) if (!wcscmp(c, n)) return TRUE;
        if (!wcscmp(c, L"BarqSurface") || !wcscmp(c, L"BarqWall")) return TRUE;
        RECT r;
        if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r)) && !GetWindowRect(h, &r)) return TRUE;
        if (r.right - r.left > 40 && r.bottom - r.top > 40) open_now.push_back({h, r});
        return TRUE;
    }, 0);
}
bool hidden_by(RECT screen, const vector<RECT>& over) { // less than a twelfth of it can still be seen
    HRGN a = CreateRectRgnIndirect(&screen);
    for (auto& r : over) { HRGN b = CreateRectRgnIndirect(&r); CombineRgn(a, a, b, RGN_DIFF), DeleteObject(b); }
    DWORD n = GetRegionData(a, 0, nullptr);
    vector<char> d(n);
    double left = 0;
    if (n && GetRegionData(a, n, (RGNDATA*)d.data())) {
        auto* g = (RGNDATA*)d.data();
        auto* q = (RECT*)g->Buffer;
        for (DWORD i = 0; i < g->rdh.nCount; ++i) left += (double)(q[i].right - q[i].left) * (q[i].bottom - q[i].top);
    }
    DeleteObject(a);
    return left * 12 < (double)(screen.right - screen.left) * (screen.bottom - screen.top);
}
static void slow() {
    look_around();
    vector<RECT> over;
    for (auto& o : open_now) over.push_back(o.second);
    SYSTEM_POWER_STATUS p{};
    bool save = cfg.b("live.bat", true) && GetSystemPowerStatus(&p) && p.ACLineStatus == 0;
    HWND parent = nullptr, above = nullptr;
    bool lost = false;
    for (auto& d : desks) {
        bool was = d->covered;
        d->covered = rest || dark || save || hidden_by(d->r, over);
        if (was && !d->covered) d->due = 0, d->last = 0;
        if (!IsWindow(d->h)) lost = true;
        else if (HWND a = GetParent(d->h); a && (GetWindowLongW(a, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP)) { // still right behind the icons?
            HWND v = FindWindowExW(a, nullptr, L"SHELLDLL_DefView", nullptr), up = GetWindow(d->h, GW_HWNDPREV);
            wchar_t c[32]{};
            if (up) GetClassNameW(up, c, 32);
            if (v && up != v && wcscmp(c, L"BarqWall")) desk_place(*d, a, v);
        }
    }
    static int tries = 0;
    if (lost || (desks.empty() && tries < 30 && std::any_of(cfg.v.begin(), cfg.v.end(), [](auto& e) { return e.first.rfind("live.at.", 0) == 0 && !e.second.empty(); }) && cfg.b("live.on", true))) { if (++tries % 3 == 0) desks_build(); }
    else tries = 0;
    pets_slow(open_now, rest || dark), snow_slow(rest || dark);
}

// ================================================================ the process
void language(); // main.cpp
static void live_load() {
    cfg.load(), language();
    desks_build(), pets_build(), snow_build();
}
#ifdef BARQ_PROF
void pets_test(int what);
#endif
static LRESULT CALLBACK live_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    static UINT explorer = RegisterWindowMessageW(L"TaskbarCreated");
    if (m == explorer || m == WM_DISPLAYCHANGE) { SetTimer(h, 2, m == explorer ? 2500 : 900, nullptr); return 0; }
    switch (m) {
    case WM_UICALL: { std::unique_ptr<std::function<void()>> f((std::function<void()>*)l); (*f)(); return 0; }
    case WM_TIMER: KillTimer(h, w); if (w == 2) desks_build(), pets_build(), snow_build(); if (w == 3) HeapCompact(GetProcessHeap(), 0), SetProcessWorkingSetSize(GetCurrentProcess(), (SIZE_T)-1, (SIZE_T)-1); return 0;
    case WM_APP + 61: live_load(), again = true, SetTimer(h, 3, 3000, nullptr); return 0;
    case WM_APP + 62: rest = w != 0, again = true; if (rest) SetTimer(h, 3, 500, nullptr); return 0;
    case WM_APP + 63: pets_say((int)w, (int)l); return 0;
    case WM_APP + 65: dance_hear(w != 0), again = true; return 0;
#ifdef BARQ_PROF
    case WM_APP + 64: pets_test((int)w); return 0; // for tests
#endif
    case WM_POWERBROADCAST:
        if (w == PBT_POWERSETTINGCHANGE) if (auto* s = (POWERBROADCAST_SETTING*)l; s->PowerSetting == GUID_CONSOLE_DISPLAY_STATE) dark = !*(DWORD*)s->Data && !cfg.b("test.here", false), again = true;
        return TRUE;
    case WM_CLOSE: case WM_ENDSESSION: if (m == WM_CLOSE || w) PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
void live_say(const wstring& s) {
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"BarqHost", nullptr));) {
        DWORD pid;
        GetWindowThreadProcessId(h, &pid);
        if (pid != parent_pid) continue;
        AllowSetForegroundWindow(pid);
        COPYDATASTRUCT c{0xBA59, (DWORD)s.size() * 2, (void*)s.data()};
        DWORD_PTR r;
        SendMessageTimeoutW(h, WM_COPYDATA, 0, (LPARAM)&c, SMTO_ABORTIFHUNG, 1500, &r);
    }
}
int live_main(DWORD parent) {
    HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, parent_pid = parent);
    if (!p) return 1;
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS); // everything else goes first
    PROCESS_POWER_THROTTLING_STATE eco{PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED, PROCESS_POWER_THROTTLING_EXECUTION_SPEED};
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &eco, sizeof eco);
    DWORD_PTR may = 0, sys = 0; // Direct2D would share these little pictures between all cores, and the sharing costs more than the painting
    if (GetProcessAffinityMask(GetCurrentProcess(), &may, &sys) && may) {
        DWORD_PTR one = may;
        while (one & (one - 1)) one &= one - 1; // the last one
        SetProcessAffinityMask(GetCurrentProcess(), one);
    }
    WNDCLASSW c{};
    c.lpfnWndProc = live_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqLive";
    RegisterClassW(&c);
    host = CreateWindowExW(WS_EX_TOOLWINDOW, L"BarqLive", L"Barq", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, c.hInstance, nullptr); // first the window, then the settings: so no news is missed
    RegisterPowerSettingNotification(host, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
    gfx_init();
    live_load();
    SetTimer(host, 3, 4000, nullptr);
    ULONGLONG slow_at = 0, pet_at = 0;
    for (bool run_ = true; run_;) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            if (m.message == WM_QUIT) { run_ = false; break; }
            TranslateMessage(&m), DispatchMessageW(&m);
        }
        if (!run_) break;
        ULONGLONG now = GetTickCount64();
        if (now >= slow_at || again) again = false, slow(), slow_at = now + 1000;
        ULONGLONG next = slow_at;
        for (auto& d : desks) {
            if (d->covered || !d->h) continue;
            if (now >= d->due) { int ms = d->step(); d->due = ms ? now + ms : ~0ull; }
            next = std::min(next, d->due);
        }
        if (pets_now || (pet_at && now >= pet_at)) { UINT ms = pets_tick(); pet_at = ms ? now + ms : 0; }
        if (pet_at) next = std::min(next, pet_at);
        next = std::min(next, snow_run(now));
        if (frame()) next = std::min(next, now + 10);
        now = GetTickCount64();
        if (MsgWaitForMultipleObjects(1, &p, FALSE, next > now ? (DWORD)(next - now) : 1, QS_ALLINPUT) == WAIT_OBJECT_0) break; // Barq has gone
    }
    desks.clear(), snow_end();
    while (!surfaces.empty()) delete surfaces.back();
#ifdef BARQ_PROF
    string o;
    for (auto& [k, v] : Prof::all) o += k + "  x" + std::to_string(v.first) + "  " + std::to_string(v.second) + " ms\n";
    write_file(data_dir() + L"\\live.txt", o);
#endif
    CloseHandle(p);
    return 0;
}

// ================================================================ on the side of Barq
static PROCESS_INFORMATION child{};
static wstring told; // the settings it knows
static bool resting_ = false;
static HWND live_window() {
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"BarqLive", nullptr));) {
        DWORD pid;
        GetWindowThreadProcessId(h, &pid);
        if (pid == child.dwProcessId) return h;
    }
    return nullptr;
}
void live_post(UINT m, WPARAM w, LPARAM l) { if (HWND h = child.hProcess ? live_window() : nullptr) PostMessageW(h, m, w, l); }
static bool wanted_live() {
    if (!snow_kind().empty()) return true;
    if (cfg.b("pet.on", false) && !cfg.list("pet.list", L"cat").empty()) return true;
    for (HMONITOR m : screens_all()) if (!live_of(m).empty()) return true;
    return false;
}
void live_end() {
    if (!child.hProcess) return;
    if (HWND h = live_window()) PostMessageW(h, WM_CLOSE, 0, 0);
    if (WaitForSingleObject(child.hProcess, 1500) == WAIT_TIMEOUT) TerminateProcess(child.hProcess, 0); // our own child
    CloseHandle(child.hProcess), CloseHandle(child.hThread), child = {}, told.clear();
}
static void live_start() {
    if (child.hProcess) CloseHandle(child.hProcess), CloseHandle(child.hThread), child = {};
    wstring c = L"\"" + exe_path() + L"\" --live " + std::to_wstring(GetCurrentProcessId()) + L" --data \"" + data_dir() + L"\"";
    STARTUPINFOW si{sizeof si};
    if (!CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &child)) child = {};
    resting_ = false;
}
void live_sync() { // the file with the settings has just been written
    if (demo || explorer_waits()) return; // its desktop comes first
    if (!wanted_live()) return live_end();
    wstring now;
    for (auto& [k, v] : cfg.v) if (k.rfind("live.", 0) == 0 || k.rfind("pet.", 0) == 0 || k.rfind("snow.", 0) == 0 || k == "general.lang" || k == "weather.lat" || k == "weather.lon") now += wide(k) + v + L"\n";
    bool runs = child.hProcess && WaitForSingleObject(child.hProcess, 0) == WAIT_TIMEOUT;
    if (!runs) live_start();
    else if (now != told) if (HWND h = live_window()) PostMessageW(h, WM_APP + 61, 0, 0);
    told = now;
}
void live_tick(bool r) {
    if (!child.hProcess) return;
    if (WaitForSingleObject(child.hProcess, 0) == WAIT_OBJECT_0) { // it should not have ended
        static int n = 0;
        if (++n <= 3) live_start();
        else CloseHandle(child.hProcess), CloseHandle(child.hThread), child = {};
        return;
    }
    if (r != resting_) if (HWND h = live_window()) PostMessageW(h, WM_APP + 62, r, 0), resting_ = r;
}

// ================================================================ the wallpaper of Windows
static string was_key(HMONITOR m) { return "wall.was." + live_key(m).substr(8); }
static void each_wall(HMONITOR m, const std::function<void(IDesktopWallpaper*, PCWSTR, HMONITOR)>& f) {
    ComPtr<IDesktopWallpaper> dw;
    UINT n = 0;
    if (FAILED(CoCreateInstance(CLSID_DesktopWallpaper, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&dw))) || FAILED(dw->GetMonitorDevicePathCount(&n))) return;
    for (UINT i = 0; i < n; ++i) {
        PWSTR who = nullptr;
        RECT r;
        if (SUCCEEDED(dw->GetMonitorDevicePathAt(i, &who)) && dw->GetMonitorRECT(who, &r) == S_OK) {
            HMONITOR q = MonitorFromRect(&r, MONITOR_DEFAULTTONULL);
            if (q && (!m || q == m)) f(dw.Get(), who, q);
        }
        CoTaskMemFree(who);
    }
}
wstring wall_now(HMONITOR m) {
    wstring o;
    each_wall(m, [&](IDesktopWallpaper* d, PCWSTR who, HMONITOR) { PWSTR p = nullptr; if (o.empty() && SUCCEEDED(d->GetWallpaper(who, &p)) && p) o = p; CoTaskMemFree(p); });
    return o;
}
void wall_set(HMONITOR m, const wstring& file) { // Windows takes a moment for this, so not on the UI thread
#ifdef BARQ_PROF
    return; // a test never touches the real wallpaper
#endif
    wstring fit = cfg.s("wall.fit", L"fill");
    bg([m, file, fit] {
        each_wall(m, [&](IDesktopWallpaper* d, PCWSTR who, HMONITOR q) {
            PWSTR p = nullptr;
            if (!file.empty() && SUCCEEDED(d->GetWallpaper(who, &p)) && p && *p && file != p) ui([k = was_key(q), old = wstring(p)] { if (!cfg.v.count(k)) cfg.keep(k.c_str(), old); }); // the one from before Barq
            CoTaskMemFree(p);
            if (!file.empty()) d->SetWallpaper(who, file.c_str());
            d->SetPosition(fit == L"fit" ? DWPOS_FIT : fit == L"center" ? DWPOS_CENTER : fit == L"stretch" ? DWPOS_STRETCH : DWPOS_FILL);
        });
        ui([] { settings_walls(); });
    });
}
bool wall_had(HMONITOR m) {
    for (HMONITOR q : screens_all()) if ((!m || q == m) && !cfg.s(was_key(q).c_str()).empty()) return true;
    return false;
}
void wall_back(HMONITOR m) {
    for (HMONITOR q : screens_all()) {
        if (m && q != m) continue;
        wstring old = cfg.s(was_key(q).c_str());
        if (!old.empty()) cfg.v.erase(was_key(q)), config_soon(), wall_set(q, old);
    }
}
bool selftest_live() {
    // a tiny GIF of two frames, written by Windows itself
    wstring f = data_dir() + L"\\t.gif";
    SHCreateDirectoryExW(nullptr, data_dir().c_str(), nullptr);
    {
        ComPtr<IWICStream> st;
        ComPtr<IWICBitmapEncoder> en;
        wic->CreateStream(&st);
        if (FAILED(st->InitializeFromFilename(f.c_str(), GENERIC_WRITE))) return false;
        wic->CreateEncoder(GUID_ContainerFormatGif, nullptr, &en), en->Initialize(st.Get(), WICBitmapEncoderNoCache);
        for (uint32_t c : {0xffff0000u, 0xff0000ffu}) {
            ComPtr<IWICBitmapFrameEncode> fr;
            ComPtr<IWICBitmap> b;
            vector<uint32_t> px(16 * 16, c);
            wic->CreateBitmapFromMemory(16, 16, GUID_WICPixelFormat32bppBGRA, 64, 1024, (BYTE*)px.data(), &b);
            en->CreateNewFrame(&fr, nullptr), fr->Initialize(nullptr), fr->SetSize(16, 16), fr->WriteSource(b.Get(), nullptr), fr->Commit();
        }
        en->Commit();
    }
    bool ok;
    {
        Gif g;
        ok = g.open(f) && g.n == 2 && g.w == 16 && g.next() >= 20;
        uint32_t a = ok ? g.px[40] : 0;
        ok = ok && g.next() >= 20 && g.px[40] != a && g.next() >= 20 && g.px[40] == a;
        ok = ok && MoveFileW(f.c_str(), (f + L"2").c_str()); // the file is not locked
    }
    DeleteFileW(f.c_str()), DeleteFileW((f + L"2").c_str());
    ok = ok && hidden_by({0, 0, 1000, 1000}, {{0, 30, 1000, 1000}}) && !hidden_by({0, 0, 1000, 1000}, {{0, 0, 500, 1000}}) && hidden_by({0, 0, 1000, 1000}, {{0, 0, 600, 1000}, {500, 0, 1000, 990}}) && !hidden_by({-1000, 0, 0, 1000}, {{0, 0, 600, 1000}});
    return ok;
}
