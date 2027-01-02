// Pictures that stay above all windows: a part of a screenshot, what is in the clipboard, or a file. Drag moves one, the wheel sizes it,
// Ctrl and the wheel make it see-through. Nothing is painted while nobody touches them. Only if it is wanted (float.keep) they are
// written into the data folder, to be back after a restart, and taken out of it when they are closed.
#include "core.h"
#include <commdlg.h>

static constexpr size_t MOST = 8;                 // at once
static constexpr double DOTS = 3e6, ALL_DOTS = 12e6; // so many are kept for showing: of one, of all together
static constexpr size_t KEEP = 24 << 20;          // a file up to this size stays in memory as it was; a larger one is read again from its place
static const wchar_t* const exts[] = {L".jpg", L".jpeg", L".jfif", L".png", L".bmp", L".gif", L".tif", L".tiff", L".webp", L".heic", L".heif", L".ico"};

namespace {
struct Shown { vector<uint32_t> px; int w = 0, h = 0, ow = 0, oh = 0; }; // ow, oh: the size of the picture itself
struct Float;
struct Hook : Surface { // where one takes hold again of a picture that clicks go through
    Float* of;
    explicit Hook(Float* f) : of(f) { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override;
};
}
static vector<Float*> all;
static void list_save();
static wstring dir_() { return data_dir() + L"\\floats"; }
static wstring store_(int n) { return dir_() + fmt(L"\\%d.pic", n); }

bool float_can(const wstring& f) {
    size_t d = f.find_last_of(L".\\");
    if (d == wstring::npos || f[d] != L'.') return false;
    wstring e = lower(f.substr(d));
    return std::any_of(std::begin(exts), std::end(exts), [&](auto* x) { return e == x; });
}
// The picture upright and not larger than so many dots. Not on the UI thread, so with a factory of its own.
static bool read_(const string& bytes, double dots, Shown& o) {
    ComPtr<IWICImagingFactory> f;
    ComPtr<IWICStream> st;
    ComPtr<IWICBitmapDecoder> d;
    ComPtr<IWICBitmapFrameDecode> fr;
    ComPtr<IWICBitmapScaler> sc;
    ComPtr<IWICFormatConverter> c;
    UINT w = 0, h = 0, turn = 1;
    if (bytes.empty() || FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f))) || FAILED(f->CreateStream(&st)) || FAILED(st->InitializeFromMemory((BYTE*)bytes.data(), (DWORD)bytes.size())) ||
        FAILED(f->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &d)) || FAILED(d->GetFrame(0, &fr)) || FAILED(fr->GetSize(&w, &h)) || !w || !h || (double)w * h > 3e8) return false;
    ComPtr<IWICMetadataQueryReader> q;
    PROPVARIANT v;
    PropVariantInit(&v);
    GUID g{};
    d->GetContainerFormat(&g);
    if (g != GUID_ContainerFormatHeif && SUCCEEDED(fr->GetMetadataQueryReader(&q)) && SUCCEEDED(q->GetMetadataByName(L"System.Photo.Orientation", &v)) && v.vt == VT_UI2 && v.uiVal >= 1 && v.uiVal <= 8) turn = v.uiVal; // how the camera was held
    PropVariantClear(&v);
    double k = std::min(1., std::sqrt(dots / ((double)w * h)));
    UINT sw = std::max(1u, (UINT)(w * k)), sh = std::max(1u, (UINT)(h * k));
    if (sw > 32000 || sh > 32000) return false;
    vector<uint32_t> px((size_t)sw * sh);
    if (FAILED(f->CreateBitmapScaler(&sc)) || FAILED(f->CreateFormatConverter(&c)) || FAILED(sc->Initialize(fr.Get(), sw, sh, WICBitmapInterpolationModeFant)) ||
        FAILED(c->Initialize(sc.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) || FAILED(c->CopyPixels(nullptr, sw * 4, (UINT)px.size() * 4, (BYTE*)px.data()))) return false;
    if (turn == 1) { o = {std::move(px), (int)sw, (int)sh, (int)w, (int)h}; return true; }
    bool side = turn >= 5;
    int nw = side ? sh : sw, nh = side ? sw : sh, W = sw, H = sh;
    o = {vector<uint32_t>((size_t)sw * sh), nw, nh, (int)(side ? h : w), (int)(side ? w : h)};
    for (int y = 0; y < nh; ++y) for (int x = 0; x < nw; ++x) {
        int a = x, b = y;
        switch (turn) { case 2: a = W - 1 - x; break; case 3: a = W - 1 - x, b = H - 1 - y; break; case 4: b = H - 1 - y; break; case 5: a = y, b = x; break; case 6: a = y, b = H - 1 - x; break; case 7: a = W - 1 - y, b = H - 1 - x; break; case 8: a = W - 1 - y, b = x; break; }
        o.px[(size_t)y * nw + x] = px[(size_t)b * W + a];
    }
    return true;
}
static void half(Shown& s) { // half as wide: a picture shown much smaller stays fine this way
    int w = std::max(1, s.w / 2), h = std::max(1, s.h / 2);
    vector<uint32_t> o((size_t)w * h);
    for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) {
        int x1 = std::min(x * 2 + 1, s.w - 1), y1 = std::min(y * 2 + 1, s.h - 1);
        uint32_t a = s.px[(size_t)y * 2 * s.w + x * 2], b = s.px[(size_t)y * 2 * s.w + x1], c = s.px[(size_t)y1 * s.w + x * 2], d = s.px[(size_t)y1 * s.w + x1];
        uint32_t rb = ((a & 0xff00ff) + (b & 0xff00ff) + (c & 0xff00ff) + (d & 0xff00ff) + 0x20002) >> 2 & 0xff00ff, ag = ((a >> 8 & 0xff00ff) + (b >> 8 & 0xff00ff) + (c >> 8 & 0xff00ff) + (d >> 8 & 0xff00ff) + 0x20002) >> 2 & 0xff00ff;
        o[(size_t)y * w + x] = ag << 8 | rb;
    }
    s.px = std::move(o), s.w = w, s.h = h;
}
static RECT inside(int x, int y, int w, int h, const RECT& m) { // stays on its screen as a whole
    x = std::clamp(x, (int)m.left, std::max((int)m.left, (int)m.right - w)), y = std::clamp(y, (int)m.top, std::max((int)m.top, (int)m.bottom - h));
    return {x, y, x + w, y + h};
}
static int wide_ok(double want, int ow, int oh, const RECT& m, float s) { // how wide it may be shown: never larger than the screen, never lost
    double most = std::min<double>(m.right - m.left, (m.bottom - m.top) * (double)ow / oh), least = std::min(most, std::max(44. * s, 44. * s * ow / oh));
    return (int)std::lround(std::clamp(want, least, most));
}
static RECT screen_of(HMONITOR m) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); return mi.rcMonitor; }

namespace {
struct Float : Surface {
    Shown pic;
    string bytes;                          // the picture as it came
    wstring path;                          // or where it is
    std::shared_ptr<vector<uint32_t>> raw; // while the bytes are still being made
    ComPtr<ID2D1Bitmap> bmp_;
    int level = -1, n = 0;                 // n: its number in the data folder
    float see = 1;
    bool free_ = false, away = false, moved = false;
    POINT grab{};
    Hook* hook = nullptr;

    Float() { rtl = false; }
    void closed() override {
        if (away) return;
        dead = true;
        if (hook) hook->hide(false), hook = nullptr;
        std::erase(all, this);
        if (n) DeleteFileW(store_(n).c_str());
        list_save();
    }
    void put_(int x, int y, int w) {
        RECT m = screen_of(mon);
        w = wide_ok(w, pic.ow, pic.oh, m, s);
        int h_ = std::max(1, (int)std::lround((double)w * pic.oh / pic.ow));
        RECT r = inside(x, y, w, h_, m);
        place(r.left, r.top, w, h_), hook_at();
    }
    void hook_at() {
        if (!hook) return;
        int z = (int)(30 * s);
        hook->mon = mon, hook->s = s, hook->place(px + pw - z - (int)(6 * s), py + (int)(6 * s), z, z);
    }
    void pass(bool on) { // clicks go through it, or no longer
        free_ = on;
        LONG ex = GetWindowLongW(h, GWL_EXSTYLE);
        SetWindowLongW(h, GWL_EXSTYLE, on ? ex | WS_EX_TRANSPARENT : ex & ~WS_EX_TRANSPARENT);
        mx = my = -1e6f, hot = 0, touch();
        if (on && !hook) hook = new Hook(this), hook->create(true), hook_at(), hook->show(true);
        if (!on && hook) hook->hide(false), hook = nullptr;
        list_save();
    }
    void take() { SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); if (hook) SetWindowPos(hook->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    void leave(bool on) { // while a game fills its screen
        if (on == away) return;
        if (on) { away = true, hide(false); if (hook) ShowWindow(hook->h, SW_HIDE); return; }
        away = false, show(false), take();
        if (hook) ShowWindow(hook->h, SW_SHOWNOACTIVATE), take();
    }
    void size_(int d, POINT at) { // the place under the mouse stays under it
        double fx = pw ? (double)(at.x - px) / pw : .5, fy = ph ? (double)(at.y - py) / ph : .5;
        if (fx < 0 || fx > 1 || fy < 0 || fy > 1) fx = fy = .5;
        int w = wide_ok(pw * std::pow(1.1, d), pic.ow, pic.oh, screen_of(mon), s), h_ = (int)std::lround((double)w * pic.oh / pic.ow), ax = px + (int)(fx * pw), ay = py + (int)(fy * ph);
        put_(ax - (int)(fx * w), ay - (int)(fy * h_), w), list_save();
    }
    void pale(float v) { see = std::clamp(v, .15f, 1.f), touch(), list_save(); }
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        auto alone = [&] { for (size_t i = hits.size(); i-- > 0;) if (hits[i].r.has(GET_X_LPARAM(l) / s, GET_Y_LPARAM(l) / s)) return hits[i].id == id("flbody"); return false; };
        if (m == WM_LBUTTONDBLCLK && alone()) return done = true, hide(true), 0;
        if (m == WM_MOUSEWHEEL) {
            int d = GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1;
            if (LOWORD(w) & MK_CONTROL) pale(see + d * .1f); else size_(d, {GET_X_LPARAM(l), GET_Y_LPARAM(l)});
            return done = true, 0;
        }
        return 0;
    }
    void menu(POINT p);
    void full(std::function<void(vector<uint32_t>, int, int)> f) { // the picture in its own size
        if (raw) return f(*raw, pic.ow, pic.oh);
        bg([b = bytes, p = path, f] {
            auto o = std::make_shared<Shown>();
            bool ok = read_(b.empty() ? read_file(p) : b, 4e7, *o);
            ui([=] { if (ok) f(std::move(o->px), o->w, o->h); else note_say({L"", 0xE7BA, T(L"The picture is no longer there", L"الصورة ما عادت موجودة"), T(L"Its file was moved or deleted", L"ملفها انتقل أو انحذف"), {0, 0, 0, 0}, true}, 4000); });
        });
    }
    void paint() override {
        Rc r{0, 0, W(), H()};
        int want = 0;
        for (int w = pic.w; w / 2 >= pw && want < 6; w /= 2) ++want;
        if (want != level || !bmp_) {
            Shown t;
            if (want) { t = pic; for (int i = 0; i < want; ++i) half(t); }
            Shown& u = want ? t : pic;
            bmp_ = make_bitmap(u.px.data(), u.w, u.h), level = want;
        }
        float rad = std::min(8.f, std::min(r.w, r.h) / 6) * th.radius;
        img(bmp_.Get(), r, rad, see), stroke(r.in(.5f), std::max(0.f, rad - .5f), rgb(0xffffff, .28f * see), 1);
        hit(id("flbody"), r, [this](const Ev& e) {
            if (e.kind == RCLICK) return menu(e.screen);
            POINT q = mouse_of(*this);
            if (e.kind == DOWN) grab = {q.x - px, q.y - py}, moved = false;
            if (e.kind == DRAG) {
                int x = q.x - grab.x, y = q.y - grab.y;
                if (!moved && std::abs(x - px) + std::abs(y - py) < 4) return;
                moved = true;
                if (HMONITOR m = MonitorFromPoint(q, MONITOR_DEFAULTTONEAREST); m != mon) mon = m;
                put_(x, y, pw);
            }
            if (e.kind == UP && moved) if (float k = dpi_of(mon); k != s) { s = k, put_(px, py, pw); } 
            if (e.kind == UP && moved) list_save();
        }, DOWN | DRAG | UP | RCLICK);
        float o = to(id("flover"), hot && !free_ ? 1.f : 0.f, 26);
        if (o < .02f) return;
        auto knob = [&](uint64_t k, Rc c, wchar_t g, std::function<void()> f, const wstring& tip) {
            fill(c, c.h / 2, rgb(0x101014, (.62f + .3f * hov(k)) * o)), glyph(g, c, c.h * .42f, rgb(0xffffff, o));
            hit(k, c, [f](const Ev&) { f(); }, CLICK, tip);
        };
        const float z = std::min({26.f, r.w * .4f, r.h * .4f});
        knob(id("flx"), {r.r() - z - 6, 6, z, z}, 0xE711, [this] { hide(true); }, T(L"Close, or a double click", L"سكّرها، أو كبستين"));
        if (r.w < 120 || r.h < 90) return;
        knob(id("flfree"), {r.r() - 2 * z - 12, 6, z, z}, 0xE962, [this] { pass(true); }, T(L"Clicks go through it; the button that stays takes hold of it again", L"الكبسات بتمر من خلالها، والزر اللي بيضل بيرجّع تمسكها"));
        Rc b{8, r.b() - 32, std::min(170.f, r.w - 16), 24};
        fill(b, 12, rgb(0x101014, .7f * o)), glyph(0xE7B3, {b.x + 7, b.y, 14, b.h}, 11, rgb(0xffffff, o));
        Rc t{b.x + 28, b.cy() - 2, b.w - 42, 4};
        float v = (see - .15f) / .85f;
        fill(t, 2, rgb(0xffffff, .3f * o)), fill({t.x, t.y, std::max(4.f, t.w * v), t.h}, 2, fade(th.accent, o)), fill({t.x + t.w * v - 6, t.cy() - 6, 12, 12}, 6, rgb(0xffffff, o));
        hit(id("flsee"), {t.x - 6, b.y, t.w + 12, b.h}, [this, t](const Ev& e) { if (e.kind & (DOWN | DRAG)) pale(.15f + .85f * std::clamp((e.x - t.x) / t.w, 0.f, 1.f)); }, DOWN | DRAG, T(L"How see-through. Also Ctrl and the wheel.", L"قديش شفافة. وكمان Ctrl مع العجلة."));
    }
};
void Hook::paint() {
    Rc r{1, 1, W() - 2, H() - 2};
    fill(r, r.h / 2, mix(rgb(0x101014, .8f), th.accent, hov(id("hook")))), stroke(r.in(.5f), r.h / 2, rgb(0xffffff, .5f), 1), glyph(0xE718, r, 13, rgb(0xffffff));
    hit(id("hook"), r, [this](const Ev&) { if (of) of->pass(false); }, CLICK, T(L"Clicks go through this picture. Click here to take hold of it again.", L"الكبسات بتمر من خلال هالصورة. اكبس هون لترجع تمسكها."));
}
}
static void copy_(Float* f) {
    f->full([](vector<uint32_t> px, int w, int h) {
        for (auto& p : px) if (uint32_t a = p >> 24; a < 255) { // what is see-through gets white behind it
            uint32_t o = 255 - a;
            p = 0xff000000 | (std::min(255u, (p >> 16 & 255) + o) << 16) | (std::min(255u, (p >> 8 & 255) + o) << 8) | std::min(255u, (p & 255) + o);
        }
        bg([px = std::move(px), w, h]() mutable { string png = png_bytes(px, w, h); ui([px = std::move(px), png = std::move(png), w, h] { bool ok = picture_copy(px, w, h, png); note_say({L"", 0xE8C8, ok ? T(L"Picture copied", L"انتسخت الصورة") : T(L"The clipboard is busy", L"الحافظة مشغولة"), fmt(L"\u200E%d × %d\u200E", w, h), {0, 0, 0, 0}, true}, 2500); }); });
    });
}
static void save_(Float* f) {
    if (f->raw) return; // a moment later
    size_t d = f->path.find_last_of(L'.');
    wstring to = shot_name(d == wstring::npos ? L".png" : f->path.substr(d).c_str());
    bg([b = f->bytes, p = f->path, to] {
        bool ok = b.empty() ? CopyFileW(p.c_str(), to.c_str(), TRUE) != 0 : write_file(to, b);
        ui([=] { note_say({L"", 0xE74E, ok ? T(L"Picture saved", L"انحفظت الصورة") : T(L"It could not be saved", L"ما قدرت أحفظها"), ok ? shelf_name(to) : L"", {0, 0, 0, 0}, true}, 4000); });
    });
}
static void close_all() { for (auto* f : vector<Float*>(all)) { if (f->away) f->away = false, f->closed(); else f->hide(false); } }
void Float::menu(POINT p) {
    vector<std::pair<int, wstring>> v{{1, T(L"Copy", L"انسخها")}, {2, T(L"Save with the screenshots", L"احفظها مع اللقطات")}, {3, T(L"Original size", L"حجمها الأصلي")}, {4, T(L"Clicks go through it", L"الكبسات تمر من خلالها")}, {0, L""}, {5, T(L"Close  (double click)", L"سكّرها  (كبستين)")}};
    if (all.size() > 1) v.push_back({6, T(L"Close all of them", L"سكّرهم كلهم")});
    int c = popup(h, p, v);
    if (c == 1) copy_(this);
    if (c == 2) save_(this);
    if (c == 3) put_(px + pw / 2 - pic.ow / 2, py + ph / 2 - pic.oh / 2, pic.ow), list_save();
    if (c == 4) pass(true);
    if (c == 5) hide(true);
    if (c == 6) close_all();
}

// ================================================================ new ones
static double room() { double had = 0; for (auto* f : all) had += (double)f->pic.w * f->pic.h; return std::clamp(ALL_DOTS - had, 8e5, DOTS); }
static bool full_() {
    if (all.size() < MOST) return false;
    note_say({L"", 0xE8B9, fmt(T(L"%d pictures float already", L"في %d صور طافية أصلاً"), (int)all.size()), T(L"Close one first", L"سكّر وحدة أول"), {0, 0, 0, 0}, true}, 3500);
    return true;
}
namespace { struct Where { int x, y, w; float see = 1; bool free_ = false; int n = 0; }; }
static Float* add(Shown p, string bytes, const wstring& path, const Where* at) {
    if (p.px.empty() || all.size() >= MOST) return nullptr;
    auto* f = new Float;
    POINT q;
    GetCursorPos(&q);
    if (at) q = {at->x + 4, at->y + 4};
    f->mon = MonitorFromPoint(q, MONITOR_DEFAULTTONEAREST), f->s = dpi_of(f->mon), f->pic = std::move(p), f->bytes = std::move(bytes), f->path = path;
    f->create(true, L"Barq picture"), all.push_back(f);
    RECT m = screen_of(f->mon);
    if (at) f->see = std::clamp(at->see, .15f, 1.f), f->n = at->n, f->put_(at->x, at->y, at->w);
    else { // in the middle, not larger than a good half of the screen; each a little beside the one before
        int step = (int)(26 * f->s) * (int)(all.size() - 1);
        double w = std::min({(double)f->pic.ow, (m.right - m.left) * .55, (m.bottom - m.top) * .55 * f->pic.ow / f->pic.oh});
        f->put_((int)((m.left + m.right - w) / 2) + step, (int)((m.top + m.bottom - w * f->pic.oh / f->pic.ow) / 2) + step, (int)w);
    }
    f->show(!at);
    if (at && at->free_) f->pass(true);
    return f;
}
static void store(Float* f) { // the picture beside the settings, only while that is wanted
    if (f->n || !cfg.b("float.keep", false) || f->raw || (f->bytes.empty() && f->path.empty())) return;
    int n = 1;
    while (n < 1000 && (PathFileExistsW(store_(n).c_str()) || std::any_of(all.begin(), all.end(), [&](auto* x) { return x->n == n; }))) ++n;
    f->n = n, SHCreateDirectoryExW(nullptr, dir_().c_str(), nullptr);
    if (f->bytes.empty() ? !CopyFileW(f->path.c_str(), store_(n).c_str(), TRUE) : !write_file(store_(n), f->bytes)) f->n = 0;
}
static wstring list_text() {
    wstring o;
    for (auto* f : all) if (f->n) o += fmt(L"%d|%d|%d|%d|%.2f|%d\n", f->n, f->px, f->py, f->pw, f->see, f->free_);
    return o;
}
static vector<Where> list_read(const wstring& s) {
    vector<Where> v;
    for (auto& l : split(s, L'\n')) {
        Where w{};
        int fr = 0;
        if (v.size() >= MOST || swscanf_s(trim(l).c_str(), L"%d|%d|%d|%d|%f|%d", &w.n, &w.x, &w.y, &w.w, &w.see, &fr) != 6 || w.n < 1 || w.n > 1000 || w.w < 1 || w.w > 32000 || std::abs(w.x) > 100000 || std::abs(w.y) > 100000 || !(w.see >= 0 && w.see <= 1)) continue;
        if (std::any_of(v.begin(), v.end(), [&](auto& x) { return x.n == w.n; })) continue;
        w.free_ = fr == 1, v.push_back(w);
    }
    return v;
}
static bool loads = false;
static void list_now() {
    if (loads) return;
    if (!cfg.b("float.keep", false)) return;
    for (auto* f : all) store(f);
    wstring t = list_text();
    if (t.empty()) DeleteFileW((dir_() + L"\\list.txt").c_str()), RemoveDirectoryW(dir_().c_str());
    else write_file(dir_() + L"\\list.txt", utf8(t));
}
static void list_save() { if (cfg.b("float.keep", false) && host) SetTimer(host, 360, 700, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), list_now(); }); }
static void sweep(const vector<Where>& but) { // pictures nobody will ask for again
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((dir_() + L"\\*.pic").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return;
    do if (int n = _wtoi(d.cFileName); n > 0 && fmt(L"%d.pic", n) == d.cFileName && std::none_of(but.begin(), but.end(), [&](auto& w) { return w.n == n; })) DeleteFileW(store_(n).c_str()); while (FindNextFileW(h, &d));
    FindClose(h);
}
static void take_file(const wstring& path, const Where* at) {
    bg([path, has = at != nullptr, w = at ? *at : Where{}, dots = at ? DOTS / 2 : room()] {
        string b = read_file(path);
        auto o = std::make_shared<Shown>();
        bool ok = read_(b, dots, *o);
        if (b.size() > KEEP) b.clear(), b.shrink_to_fit();
        ui([=, b = std::move(b)]() mutable {
            if (ok) { add(std::move(*o), std::move(b), path, has ? &w : nullptr), list_save(); return; }
            if (!has) note_say({L"", 0xE7BA, T(L"This picture can not be read", L"هالصورة ما بتنقرأ"), shelf_name(path), {0, 0, 0, 0}, true}, 4000);
        });
    });
}
void float_file(const wstring& f) { if (!full_()) take_file(f, nullptr); }
void float_pixels(vector<uint32_t> px, int w, int h, const RECT* at) {
    if (px.empty() || w < 1 || h < 1 || full_()) return;
    for (auto& p : px) p |= 0xff000000;
    RECT r = at ? *at : RECT{};
    bg([=, px = std::move(px), has = at != nullptr, dots = room()]() mutable {
        string png = png_bytes(px, w, h); // small, and as good as the picture
        Shown o{std::move(px), w, h, w, h};
        while ((double)o.w * o.h > dots) half(o);
        ui([=, o = std::move(o), png = std::move(png)]() mutable { Where q{r.left, r.top, r.right - r.left}; if (add(std::move(o), std::move(png), L"", has ? &q : nullptr)) list_save(); });
    });
}
bool float_clip_there() { return IsClipboardFormatAvailable(CF_DIB) || IsClipboardFormatAvailable(CF_BITMAP); }
vector<uint32_t> clip_pixels(int& w, int& h) { // Windows makes one out of whatever kind it is
    vector<uint32_t> px;
    w = h = 0;
    if (!OpenClipboard(host)) return px;
    if (auto hb = (HBITMAP)GetClipboardData(CF_BITMAP)) {
        BITMAP m{};
        if (GetObjectW(hb, sizeof m, &m) && m.bmWidth > 0 && m.bmHeight > 0 && (double)m.bmWidth * m.bmHeight < 1.5e8) {
            w = m.bmWidth, h = m.bmHeight, px.resize((size_t)w * h);
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
            HDC dc = GetDC(nullptr);
            if (GetDIBits(dc, hb, 0, h, px.data(), &bi, DIB_RGB_COLORS) != h) px.clear();
            ReleaseDC(nullptr, dc);
        }
    }
    CloseClipboard();
    return px;
}
void float_clip() {
    if (full_()) return;
    static UINT png = RegisterClipboardFormatW(L"PNG");
    string b;
    vector<uint32_t> px;
    int w = 0, h = 0;
    if (!OpenClipboard(host)) return;
    if (HANDLE g = GetClipboardData(png)) if (auto* p = GlobalLock(g)) { if (size_t n = GlobalSize(g); n < KEEP * 2) b.assign((char*)p, n); GlobalUnlock(g); }
    if (b.empty()) if (auto hb = (HBITMAP)GetClipboardData(CF_BITMAP)) { // Windows makes one out of whatever kind it is
        BITMAP m{};
        if (GetObjectW(hb, sizeof m, &m) && m.bmWidth > 0 && m.bmHeight > 0 && (double)m.bmWidth * m.bmHeight < 1.5e8) {
            w = m.bmWidth, h = m.bmHeight, px.resize((size_t)w * h);
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
            HDC dc = GetDC(nullptr);
            if (GetDIBits(dc, hb, 0, h, px.data(), &bi, DIB_RGB_COLORS) != h) px.clear();
            ReleaseDC(nullptr, dc);
        }
    }
    CloseClipboard();
    if (!px.empty()) return float_pixels(std::move(px), w, h, nullptr);
    if (b.empty()) { note_say({L"", 0xE8B9, T(L"There is no picture in the clipboard", L"ما في صورة بالحافظة"), L"", {0, 0, 0, 0}, true}, 3000); return; }
    bg([b = std::move(b), dots = room()]() mutable {
        auto o = std::make_shared<Shown>();
        bool ok = read_(b, dots, *o);
        ui([=, b = std::move(b)]() mutable { if (ok && add(std::move(*o), std::move(b), L"", nullptr)) list_save(); });
    });
}
static void ask(HWND h) {
    wchar_t f[MAX_PATH * 2]{};
    OPENFILENAMEW o{sizeof o, h};
    wstring filter = wstring(T(L"Pictures", L"صور")) + L'\0' + L"*.jpg;*.jpeg;*.jfif;*.png;*.bmp;*.gif;*.tif;*.tiff;*.webp;*.heic;*.heif;*.ico" + L'\0';
    o.lpstrFilter = filter.c_str(), o.lpstrFile = f, o.nMaxFile = _countof(f), o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&o)) float_file(f);
}
void floats_menu() {
    POINT p;
    GetCursorPos(&p);
    vector<std::pair<int, wstring>> v;
    if (float_clip_there()) v.push_back({1, T(L"Float the picture from the clipboard", L"طوّف الصورة اللي بالحافظة")});
    v.push_back({2, T(L"Float a picture from a file...", L"طوّف صورة من ملف...")});
    if (std::any_of(all.begin(), all.end(), [](auto* f) { return f->free_; })) v.push_back({0, L""}), v.push_back({3, T(L"Take hold of all of them again", L"خلّيني أمسكهم كلهم من جديد")});
    if (!all.empty()) v.push_back({4, fmt(T(L"Close all of them (%d)", L"سكّرهم كلهم (%d)"), (int)all.size())});
    int c = popup(host, p, v);
    if (c == 1) float_clip();
    if (c == 2) ask(host);
    if (c == 3) for (auto* f : all) if (f->free_) f->pass(false);
    if (c == 4) close_all();
}

// ================================================================ all the time
static bool game_on(HMONITOR m) {
    if (!full_screen(m)) return false;
    QUERY_USER_NOTIFICATION_STATE q{};
    return play.on || (SUCCEEDED(SHQueryUserNotificationState(&q)) && q == QUNS_RUNNING_D3D_FULL_SCREEN);
}
#ifdef BARQ_PROF
static int test_game = -1;
#endif
void floats_tick() {
    if (all.empty()) return;
    std::map<HMONITOR, bool> g;
    for (auto* f : vector<Float*>(all)) {
        if (HMONITOR m = MonitorFromPoint({f->px + f->pw / 2, f->py + f->ph / 2}, MONITOR_DEFAULTTONEAREST); m != f->mon) f->mon = m, f->s = dpi_of(m), f->put_(f->px, f->py, f->pw); // a screen went away
        if (!g.count(f->mon)) g[f->mon] = game_on(f->mon);
        bool on = g[f->mon];
#ifdef BARQ_PROF
        if (test_game >= 0) on = test_game == 1;
#endif
        f->leave(on);
    }
}
void floats_init() {
    auto v = cfg.b("float.keep", false) ? list_read(wide(read_file(dir_() + L"\\list.txt"))) : vector<Where>{};
    sweep(v);
    if (v.empty()) return;
    loads = true; // the list is not written again before all of them are back
    for (auto& w : v) take_file(store_(w.n), &w);
    SetTimer(host, 361, 6000, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), loads = false, list_save(); });
}
void floats_changed() {
    if (demo) return;
    if (cfg.b("float.keep", false)) return list_save();
    for (auto* f : all) { // nothing of them stays behind; the ones that are open live on in memory
        if (f->n && f->bytes.empty()) f->bytes = read_file(store_(f->n));
        f->n = 0;
    }
    sweep({}), DeleteFileW((dir_() + L"\\list.txt").c_str()), RemoveDirectoryW(dir_().c_str());
}
void floats_end() { list_now(); for (auto* f : vector<Float*>(all)) { f->away = true; if (f->hook) f->hook->hide(false), f->hook = nullptr; f->hide(false); } }
void float_rows(Surface& u, Rows& s) {
    s.head(T(L"Floating pictures", L"صور طافية"));
    Rc r = s.row(T(L"A picture above all windows", L"صورة فوق كل النوافذ"), T(L"Wheel: size. Ctrl and wheel: see-through. Double click: away.", L"العجلة: الحجم. Ctrl مع العجلة: الشفافية. كبستين: بتروح."), 58, 270, 0xE840);
    HWND h = u.h;
    u.button(id("flask"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"From a file", L"من ملف"), [h] { ask(h); }, true);
    u.button(id("flclip"), {r.r() - 254, r.cy() - 18, 120, 36}, 0, T(L"From clipboard", L"من الحافظة"), [] { float_clip(); });
    s.sw(T(L"Bring them back after a restart", L"رجّعهم بعد إعادة التشغيل"), T(L"Then the pictures are kept in the settings folder until you close them", L"ساعتها الصور بتنحفظ بمجلد الإعدادات لحد ما تسكّرها"), "float.keep", false);
    if (!all.empty()) {
        r = s.row(fmt(ar ? all.size() == 1 ? L"صورة وحدة طافية هسا" : L"صور طافية هسا: %d" : all.size() == 1 ? L"One picture floats now" : L"%d pictures float now", (int)all.size()), T(L"They leave while a game fills their screen", L"بتختفي طول ما في لعبة مالية شاشتها"), 58, 150);
        u.button(id("flall"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Close all", L"سكّر الكل"), close_all);
    }
}
#ifdef BARQ_PROF
void test_floats(int n) {
    if (n == 0) float_file(data_dir() + L"\\pic.png");
    else if (n == 1) { if (!all.empty()) all.back()->pass(true); }
    else if (n == 2) floats_menu();
    else if (n == 3) { string o; for (auto* f : all) o += utf8(fmt(L"n %d at %d,%d %dx%d of %dx%d (kept %dx%d) see %.2f free %d away %d shown %d bytes %d\n", f->n, f->px, f->py, f->pw, f->ph, f->pic.ow, f->pic.oh, f->pic.w, f->pic.h, f->see, f->free_, f->away, f->shown, (int)f->bytes.size())); write_file(data_dir() + L"\\floats_now.txt", o + utf8(fmt(L"all %d\n", (int)all.size()))); }
    else if (n == 4 || n == 5) test_game = n == 4, floats_tick();
    else if (n == 6) close_all();
    else if (n == 7) cfg.set("float.keep", false);
    else if (n == 8 && !all.empty()) all.back()->put_(all.back()->px, all.back()->py, all.back()->pic.ow);
    else if (n == 9) { auto px = demo_wall(5000, 3000); float_pixels(std::move(px), 5000, 3000, nullptr); }
    else if (n == 10 && !all.empty()) copy_(all.front());
    else if (n == 11) float_clip();
    else if (n == 12 && !all.empty()) save_(all.front());
    else if (n >= 1000 && !all.empty()) all.back()->pass(false);
}
#endif

bool selftest_floats() {
    bool ok = float_can(L"C:\\a\\b.PNG") && float_can(L"x.jpeg") && !float_can(L"C:\\a.png\\b") && !float_can(L"b.exe") && !float_can(L"png");
    RECT m{-1920, 0, 0, 1080};
    RECT a = inside(-5000, -5, 400, 300, m), b = inside(-100, 1000, 400, 300, m), c = inside(-1000, 0, 4000, 300, m);
    ok &= a.left == -1920 && a.top == 0 && b.left == -400 && b.top == 780 && c.left == -1920;
    ok &= wide_ok(100000, 4000, 3000, m, 1) == 1440 && wide_ok(1, 4000, 3000, m, 1) >= 44 && wide_ok(5, 10, 9000, m, 1) >= 1 && wide_ok(500, 1000, 1000, m, 1) == 500 && wide_ok(50, 30000, 10, m, 1) == 1920;
    // small pieces: a size, a mean of four, never beyond the edge
    Shown s{{0xff000000, 0xffffffff, 0xff123456, 0xff000000, 0xffffffff, 0xff123456, 0xffff0000, 0xffff0000, 0xff123456}, 3, 3, 3, 3};
    half(s);
    ok &= s.w == 1 && s.h == 1 && s.px.size() == 1 && s.px[0] == 0xff808080;
    half(s), ok &= s.w == 1 && s.h == 1;
    // through a file and back, scaled where it is large
    vector<uint32_t> px(400 * 100);
    for (int i = 0; i < 400 * 100; ++i) px[i] = i % 400 < 200 ? 0xffff0000 : 0xff0000ff;
    string png = png_bytes(px, 400, 100);
    Shown o;
    ok &= read_(png, 1e6, o) && o.w == 400 && o.px == px && read_(png, 10000, o) && o.w == 200 && o.h == 50 && o.ow == 400 && (o.px[5] & 0xffffff) == 0xff0000;
    ok &= !read_("", 1e6, o) && !read_("this is no picture", 1e6, o) && !read_(png.substr(0, 40), 1e6, o);
    auto v = list_read(L"3|10|-20|300|0.50|1\n3|1|1|1|1|0\nx\n0|1|1|1|1|0\n4|1|1|99999|1|0\n5|1|1|100|nan|0\n6|1|1|100|1.00|0\n");
    return ok && v.size() == 2 && v[0].free_ && v[0].y == -20 && v[0].see == .5f && v[1].n == 6;
}
