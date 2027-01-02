// Painting. Direct2D in software into small bitmaps: no graphics driver is loaded into the
// process, which alone saves some 50 MB, and nothing is painted while nothing changes.
#include "core.h"

ComPtr<ID2D1Factory> d2;
static ComPtr<IDWriteFactory> dw;
static ComPtr<ID2D1DCRenderTarget> rt;
static ComPtr<ID2D1SolidColorBrush> br;
static ComPtr<ID2D1StrokeStyle> round_caps;
static const wchar_t* icon_font = L"Segoe Fluent Icons";
ComPtr<IWICImagingFactory> wic;
vector<Surface*> surfaces;
Theme th;

static D2D1_COLOR_F cf(Col c) { return {c.r, c.g, c.b, c.a}; }
static D2D1_RECT_F rf(Rc r) { return {r.x, r.y, r.r(), r.b()}; }
static ID2D1SolidColorBrush* ink(Col c) { br->SetColor(cf(c)); return br.Get(); }

float dpi_of(HMONITOR m) {
    UINT x = 96, y = 96;
    using F = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static F f = (F)GetProcAddress(LoadLibraryW(L"shcore.dll"), "GetDpiForMonitor");
    if (f) f(m, 0, &x, &y);
    return x / 96.f;
}

void gfx_init() {
    D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, IID_PPV_ARGS(&d2));
    DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), (IUnknown**)dw.GetAddressOf());
    CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
    auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);
    d2->CreateDCRenderTarget(&p, &rt);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->CreateSolidColorBrush(D2D1::ColorF(0), &br);
    d2->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_LINE_JOIN_ROUND), nullptr, 0, &round_caps);
    ComPtr<IDWriteFontCollection> fonts;
    UINT32 i;
    BOOL there = FALSE;
    dw->GetSystemFontCollection(&fonts);
    if (fonts) fonts->FindFamilyName(icon_font, &i, &there);
    if (!there) icon_font = L"Segoe MDL2 Assets"; // Windows 10
}

// ---------------------------------------------------------------- colours
static float lum(Col c) { return .2126f * c.r + .7152f * c.g + .0722f * c.b; }
void theme_update() {
    wstring style = cfg.s("look.style", L"glass"), acc = cfg.s("look.accent", L"auto");
    bool sky = cfg.b("look.time", false);
    if (cfg.b("look.auto", false)) style = day_light() ? L"light" : style == L"light" ? L"glass" : style; // the style that was chosen is the one for the night
    th.light = style == L"light", th.neon = style == L"neon", th.blur = style != L"black";
    Col hue = sky ? sky_colour() : rgb(0);
    th.accent = acc == L"auto" ? sky ? hue : wall_accent : rgb(wcstoul(acc.c_str(), nullptr, 16));
    season_theme();
    if (th.light && lum(th.accent) > .45f) th.accent = mix(th.accent, rgb(0), .35f);
    if (!th.light && lum(th.accent) < .22f) th.accent = mix(th.accent, rgb(0xffffff), .3f);
    th.on_accent = lum(th.accent) > .42f ? rgb(0x0c0c12) : rgb(0xffffff);
    song_theme();
    th.radius = cfg.f("look.radius", 1);
    float g = cfg.f("look.glass", .5f); // how much shines through
    if (th.light) {
        th.text = rgb(0x15151c, .95f), th.dim = rgb(0x15151c, .62f), th.line = rgb(0, .10f);
        th.fill = rgb(0, .055f), th.fill2 = rgb(0, .10f);
        th.tint = mix(rgb(0xffffff), sky ? hue : th.accent, sky ? .13f : .05f), th.tint.a = .92f - .45f * g;
    } else {
        th.text = rgb(0xffffff, .96f), th.dim = rgb(0xffffff, .62f), th.line = rgb(0xffffff, .11f);
        th.fill = rgb(0xffffff, .07f), th.fill2 = rgb(0xffffff, .13f);
        th.tint = mix(rgb(0x0a0a10), sky ? hue : th.accent, sky ? .20f : th.neon ? .10f : .07f), th.tint.a = .92f - .56f * g;
        if (!th.blur) th.tint = rgb(0x08080b, .97f);
    }
}

// ---------------------------------------------------------------- text
static IDWriteTextFormat* format(float size, int weight, int align, bool rtl, int flags, int face) {
    size = size >= 1 ? std::min(size, 2000.f) : 1; // also for one that is no number
    static std::unordered_map<uint64_t, ComPtr<IDWriteTextFormat>> cache;
    uint64_t k = (uint64_t)(size * 8) | (uint64_t)weight << 16 | (uint64_t)align << 28 | (uint64_t)rtl << 32 | (uint64_t)flags << 34 | (uint64_t)face << 40;
    auto& f = cache[k];
    if (!f) {
        const wchar_t* fam = face == 1 ? icon_font : face == 2 ? L"Segoe UI Emoji" : size >= 20 ? L"Segoe UI Variable Display" : L"Segoe UI Variable Text";
        dw->CreateTextFormat(fam, nullptr, (DWRITE_FONT_WEIGHT)weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, ar ? L"ar" : L"en", &f);
        if (rtl) f->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
        auto lead = rtl ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING;
        auto trail = rtl ? DWRITE_TEXT_ALIGNMENT_LEADING : DWRITE_TEXT_ALIGNMENT_TRAILING;
        f->SetTextAlignment(align == CENTER ? DWRITE_TEXT_ALIGNMENT_CENTER : align == LEFT ? lead : trail);
        f->SetParagraphAlignment(flags & TF_TOP ? DWRITE_PARAGRAPH_ALIGNMENT_NEAR : DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetWordWrapping(flags & TF_WRAP ? DWRITE_WORD_WRAPPING_WRAP : DWRITE_WORD_WRAPPING_NO_WRAP);
        if (!face) {
            ComPtr<IDWriteInlineObject> dots;
            dw->CreateEllipsisTrimmingSign(f.Get(), &dots);
            DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER};
            f->SetTrimming(&t, dots.Get());
        }
    }
    return f.Get();
}
// Working out where each letter goes costs more than painting it, and most words are the same in the next picture. So
// what was worked out is kept for a while: the ready lines, and how wide they are. Only the UI thread comes here.
namespace {
struct TextKey {
    const void* f; float w, h; wstring t;
    bool operator==(const TextKey& o) const { return f == o.f && w == o.w && h == o.h && t == o.t; }
};
struct TextHash { size_t operator()(const TextKey& k) const { return std::hash<wstring>()(k.t) ^ std::hash<const void*>()(k.f) * 31 ^ std::hash<float>()(k.w) * 131 ^ std::hash<float>()(k.h) * 1031; } };
struct Ready { ComPtr<IDWriteTextLayout> l; ULONGLONG used = 0; };
struct Wide { float w; ULONGLONG used; };
}
static std::unordered_map<TextKey, Ready, TextHash> lines_;
static std::unordered_map<TextKey, Wide, TextHash> widths_;
namespace { struct Emo { ComPtr<ID2D1Bitmap> b; ULONGLONG used = 0; }; }
static std::map<std::tuple<wstring, int, int, unsigned>, Emo> emojis_; // by its text, size, how large the screen shows it, and colour
constexpr size_t MOST_LINES = 600;
// The glass and the shadow behind a panel are the dearest part of it and stay the same from one picture to the next. Whoever
// asks for the same one a second time gets it painted once more, into a picture that is kept.
struct Plate { ComPtr<ID2D1Bitmap> b; ULONGLONG used = 0; int x = 0, y = 0, w = 0, h = 0; };
static std::map<vector<float>, Plate> plates_;
void plates_drop() { plates_.clear(); }
static Plate* plate(vector<float> key, Rc area, const std::function<void(ID2D1RenderTarget*)>& f) { // null: paint it yourself
    D2D1::Matrix3x2F at;
    rt->GetTransform(&at);
    if (at._12 || at._21 || at._11 <= 0 || at._22 <= 0 || std::any_of(key.begin(), key.end(), [](float f) { return !std::isfinite(f); })) return nullptr;
    int x = (int)floorf(area.x * at._11 + at._31) - 1, y = (int)floorf(area.y * at._22 + at._32) - 1, w = (int)ceilf(area.r() * at._11 + at._31) + 1 - x, h = (int)ceilf(area.b() * at._22 + at._32) + 1 - y;
    if (w <= 0 || h <= 0 || (long long)w * h > 1000000) return nullptr;
    key.insert(key.end(), {at._11, at._22, at._31, at._32});
    ULONGLONG now = GetTickCount64();
    auto i = plates_.find(key);
    if (i == plates_.end()) { // something that grows or moves is never asked for twice
        if (plates_.size() > 60) std::erase_if(plates_, [&](auto& e) { return !e.second.b || now - e.second.used > 3000; });
        if (plates_.size() <= 60) plates_[std::move(key)].used = now;
        return nullptr;
    }
    Plate& q = i->second;
    q.used = now;
    if (!q.b) {
        ComPtr<ID2D1BitmapRenderTarget> o;
        D2D1_SIZE_F dip{(float)w, (float)h};
        D2D1_SIZE_U dots{(UINT32)w, (UINT32)h};
        if (FAILED(rt->CreateCompatibleRenderTarget(&dip, &dots, nullptr, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &o))) return nullptr;
        at._31 -= x, at._32 -= y;
        o->BeginDraw(), o->Clear(D2D1::ColorF(0, 0, 0, 0)), o->SetTransform(at);
        f(o.Get());
        if (FAILED(o->EndDraw()) || FAILED(o->GetBitmap(&q.b))) return q.b.Reset(), nullptr;
        q.x = x, q.y = y, q.w = w, q.h = h;
    }
    return &q;
}
static void plate_put(const Plate& q, int x, int y, int w, int h) { // a part of it, dot onto dot
    w = std::min(w, q.w - x), h = std::min(h, q.h - y);
    if (w <= 0 || h <= 0) return;
    D2D1::Matrix3x2F at;
    rt->GetTransform(&at), rt->SetTransform(D2D1::Matrix3x2F::Identity());
    D2D1_RECT_F to{(float)q.x + x, (float)q.y + y, (float)q.x + x + w, (float)q.y + y + h}, of{(float)x, (float)y, (float)x + w, (float)y + h};
    rt->DrawBitmap(q.b.Get(), &to, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR, &of);
    rt->SetTransform(at);
}
void text_trim(ULONGLONG age) { // forgets what was not painted for so many milliseconds
    ULONGLONG now = GetTickCount64();
    std::erase_if(lines_, [&](auto& e) { return now - e.second.used >= age; });
    std::erase_if(widths_, [&](auto& e) { return now - e.second.used >= age; });
    std::erase_if(emojis_, [&](auto& e) { return now - e.second.used >= age; });
    std::erase_if(plates_, [&](auto& e) { return now - e.second.used >= (e.second.w * e.second.h > 200000 ? std::min<ULONGLONG>(age, 1000) : age); });
}
static void write(const wchar_t* t, size_t n, IDWriteTextFormat* f, Rc r, ID2D1Brush* b, D2D1_DRAW_TEXT_OPTIONS o) {
    if (gathering) return;
    if (n > 300) return rt->DrawTextW(t, (UINT32)n, f, rf(r), b, o); // long ones are rare and large
    if (lines_.size() >= MOST_LINES) { text_trim(1500); if (lines_.size() >= MOST_LINES) lines_.clear(); }
    auto& e = lines_[{f, std::max(0.f, r.w), std::max(0.f, r.h), wstring(t, n)}];
    if (!e.l && FAILED(dw->CreateTextLayout(t, (UINT32)n, f, std::max(0.f, r.w), std::max(0.f, r.h), &e.l))) return;
    e.used = GetTickCount64();
    rt->DrawTextLayout({r.x, r.y}, e.l.Get(), b, o);
}
void Surface::text(const wstring& t, Rc r, float size, Col c, int align, int weight, int flags) {
    if (t.empty() || r.w <= 1 || gathering) return;
    if (rtl && align != CENTER) align = align == LEFT ? RIGHT : LEFT;
    write(t.c_str(), t.size(), format(size, weight, align, rtl, flags, 0), m(r), ink(c), D2D1_DRAW_TEXT_OPTIONS_CLIP | D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}
float Surface::tw(const wstring& t, float size, int weight) {
    if (t.empty() || gathering) return 0;
    auto* f = format(size, weight, LEFT, false, 0, 0);
    if (widths_.size() >= 2 * MOST_LINES) { text_trim(1500); if (widths_.size() >= 2 * MOST_LINES) widths_.clear(); }
    auto& e = widths_.try_emplace({f, 0, 0, t}, Wide{-1, 0}).first->second;
    e.used = GetTickCount64();
    if (e.w >= 0) return e.w;
    ComPtr<IDWriteTextLayout> l;
    dw->CreateTextLayout(t.c_str(), (UINT32)t.size(), f, 4000, 100, &l);
    DWRITE_TEXT_METRICS mt{};
    if (l) l->GetMetrics(&mt);
    return e.w = std::ceil(mt.widthIncludingTrailingWhitespace) + 1;
}
void Surface::glyph(wchar_t g, Rc r, float size, Col c) {
    r = m(r);
    write(&g, 1, format(size, 400, CENTER, false, 0, 1), {r.x - 20, r.y - 20, r.w + 40, r.h + 40}, ink(c), D2D1_DRAW_TEXT_OPTIONS_NONE);
}
void Surface::emoji(const wchar_t* e, Rc r, float size) {
    if (gathering) return;
    r = m(r);
    // Its many layers of colour take longer than all the rest of the bar, so it is painted once and kept as a picture.
    D2D1::Matrix3x2F at;
    rt->GetTransform(&at);
    if (size <= 64 && at._12 == 0 && at._21 == 0 && at._11 == at._22 && at._11 > 0) {
        const float k = at._11;
        const int n = 2 * (int)std::ceil(size * k * .95f) + 2; // points of the screen, the middle in the middle
        Col c = th.text;
        auto& q = emojis_[{e, (int)std::lround(size * 16), (int)std::lround(k * 1000), (unsigned)(c.r * 255) << 16 | (unsigned)(c.g * 255) << 8 | (unsigned)(c.b * 255)}];
        if (!q.b) {
            ComPtr<ID2D1BitmapRenderTarget> o;
            ComPtr<ID2D1SolidColorBrush> b;
            D2D1_SIZE_F dip{(float)n, (float)n};
            D2D1_SIZE_U px_{(UINT32)n, (UINT32)n};
            if (SUCCEEDED(rt->CreateCompatibleRenderTarget(&dip, &px_, nullptr, D2D1_COMPATIBLE_RENDER_TARGET_OPTIONS_NONE, &o)) && SUCCEEDED(o->CreateSolidColorBrush(cf(c), &b))) {
                o->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
                o->BeginDraw(), o->Clear(D2D1::ColorF(0, 0, 0, 0)), o->SetTransform(D2D1::Matrix3x2F::Scale(k, k));
                float z = n / k;
                o->DrawTextW(e, (UINT32)wcslen(e), format(size, 400, CENTER, false, 0, 2), {0, 0, z, z}, b.Get(), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
                if (SUCCEEDED(o->EndDraw())) o->GetBitmap(&q.b);
            }
        }
        q.used = GetTickCount64();
        if (q.b) {
            float x = std::round(r.cx() * k + at._31 - n / 2.f), y = std::round(r.cy() * k + at._32 - n / 2.f);
            rt->SetTransform(D2D1::Matrix3x2F::Identity());
            rt->DrawBitmap(q.b.Get(), D2D1_RECT_F{x, y, x + n, y + n}, 1, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
            rt->SetTransform(at);
            return;
        }
    }
    write(e, wcslen(e), format(size, 400, CENTER, false, 0, 2), {r.x - 20, r.y - 20, r.w + 40, r.h + 40}, ink(th.text), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
}

// ---------------------------------------------------------------- shapes
void Surface::fill(Rc r, float rad, Col c) {
    r = m(r);
    rad = std::min({rad, r.w / 2, r.h / 2});
    if (r.w <= 0 || r.h <= 0 || c.a <= 0) return;
    if (rad <= 0) rt->FillRectangle(rf(r), ink(c));
    else rt->FillRoundedRectangle({rf(r), rad, rad}, ink(c));
}
void Surface::stroke(Rc r, float rad, Col c, float w) {
    r = m(r).in(w / 2);
    rad = std::min({rad - w / 2, r.w / 2, r.h / 2});
    if (r.w <= 0 || r.h <= 0) return;
    rt->DrawRoundedRectangle({rf(r), rad, rad}, ink(c), w);
}
void Surface::shadow(Rc r, float rad, float size, float a) {
    if (!cfg.b("look.shadow", true)) return;
    r = m(r);
    auto rim = [&](ID2D1RenderTarget* to) {
        ComPtr<ID2D1SolidColorBrush> c;
        if (FAILED(to->CreateSolidColorBrush(D2D1::ColorF(0), &c))) return;
        for (float d = 1; d < size; d += 2) { // only the rim is painted
            float k = 1 - d / size;
            Rc o = r.in(-d);
            o.y += size * .18f;
            c->SetColor(cf(rgb(0, a * k * k)));
            to->DrawRoundedRectangle({rf(o), rad + d, rad + d}, c.Get(), 2.2f);
        }
    };
    const float low = size * .18f, out = size + 2;
    Plate* q = plate({1, r.x, r.y, r.w, r.h, rad, size, a}, {r.x - out, r.y - out + low, r.w + 2 * out, r.h + 2 * out}, rim);
    if (!q) return rim(rt.Get());
    D2D1::Matrix3x2F at;
    rt->GetTransform(&at);
    int e = std::min((int)ceilf((out + rad + low + 3) * at._11) + 2, std::min(q->w, q->h) / 2); // nothing of it is in the middle
    plate_put(*q, 0, 0, q->w, e), plate_put(*q, 0, q->h - e, q->w, e);
    plate_put(*q, 0, e, e, q->h - 2 * e), plate_put(*q, q->w - e, e, e, q->h - 2 * e);
}
void Surface::glass(Rc r, float rad, float solid) {
    Rc q = m(r);
    rad = std::min({rad, q.w / 2, q.h / 2});
    if (q.w <= 0 || q.h <= 0) return;
    Wall* w = th.blur ? wall_of(mon) : nullptr;
    MONITORINFO mi{sizeof mi};
    if (w && w->bmp) GetMonitorInfoW(mon, &mi);
    Col t = th.tint;
    t.a += (1 - t.a) * solid;
    auto paint_ = [&](ID2D1RenderTarget* to) {
        if (w && w->bmp) {
            // What is behind a bar is the wallpaper, so a small blurred copy of it is the glass.
            float sx = (mi.rcMonitor.right - mi.rcMonitor.left) / s / w->w, sy = (mi.rcMonitor.bottom - mi.rcMonitor.top) / s / w->h;
            if (demo) sx = 1920.f / w->w, sy = 1080.f / w->h, mi.rcMonitor = {};
            ComPtr<ID2D1BitmapBrush> bb;
            to->CreateBitmapBrush(w->bmp.Get(), D2D1::BitmapBrushProperties(D2D1_EXTEND_MODE_CLAMP, D2D1_EXTEND_MODE_CLAMP),
                                  D2D1::BrushProperties(1, D2D1::Matrix3x2F::Scale(sx, sy) * D2D1::Matrix3x2F::Translation((mi.rcMonitor.left - px) / s, (mi.rcMonitor.top - py) / s)), &bb);
            if (bb) to->FillRoundedRectangle({rf(q), rad, rad}, bb.Get());
        }
        ComPtr<ID2D1SolidColorBrush> c;
        if (SUCCEEDED(to->CreateSolidColorBrush(cf(t), &c))) to->FillRoundedRectangle({rf(q), rad, rad}, c.Get());
        // Light falls on the upper edge.
        ComPtr<ID2D1GradientStopCollection> gs;
        Col a = th.neon ? fade(th.accent, .95f) : rgb(0xffffff, th.light ? .8f : .30f), b = th.neon ? rgb(0x3ad7ff, .55f) : rgb(0xffffff, th.light ? .25f : .06f);
        D2D1_GRADIENT_STOP st[2] = {{0, cf(a)}, {1, cf(b)}};
        to->CreateGradientStopCollection(st, 2, &gs);
        ComPtr<ID2D1LinearGradientBrush> lg;
        to->CreateLinearGradientBrush({{q.x, q.y}, {th.neon ? q.r() : q.x, q.y + std::min(q.h, 90.f)}}, gs.Get(), &lg);
        Rc e = q.in(.5f);
        if (lg) to->DrawRoundedRectangle({rf(e), rad - .5f, rad - .5f}, lg.Get(), th.neon ? 1.4f : 1.f);
    };
    Plate* k = plate({2, q.x, q.y, q.w, q.h, rad, t.r, t.g, t.b, t.a, th.accent.r, th.accent.g, th.accent.b, (float)(th.neon * 2 + th.light), (float)(w && w->bmp), s,
                      (float)(mi.rcMonitor.left - px), (float)(mi.rcMonitor.top - py), (float)mi.rcMonitor.right, (float)mi.rcMonitor.bottom, (float)demo}, q, paint_);
    k ? plate_put(*k, 0, 0, k->w, k->h) : paint_(rt.Get());
}
void Surface::img(ID2D1Bitmap* b, Rc r, float rad, float a) {
    if (!b) return;
    r = m(r);
    if (rad <= 0) {
        rt->DrawBitmap(b, rf(r), a, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
        return;
    }
    auto z = b->GetSize();
    float k = std::max(r.w / z.width, r.h / z.height);
    ComPtr<ID2D1BitmapBrush> bb;
    rt->CreateBitmapBrush(b, D2D1::BitmapBrushProperties(), D2D1::BrushProperties(a, D2D1::Matrix3x2F::Scale(k, k) * D2D1::Matrix3x2F::Translation(r.cx() - z.width * k / 2, r.cy() - z.height * k / 2)), &bb);
    if (bb) rt->FillRoundedRectangle({rf(r), rad, rad}, bb.Get());
}
// ---------------------------------------------------------------- by hand
Pic::Pic(ID2D1RenderTarget* t_) : t(t_) { t->GetTransform(&start); if (t == rt.Get()) b = br; else t->CreateSolidColorBrush(D2D1::ColorF(0), &b); }
ID2D1SolidColorBrush* Pic::ink(Col c) { b->SetColor(cf(c)); return b.Get(); }
Pic::~Pic() { t->SetTransform(start); }
void Pic::push(float x, float y, float sx, float sy, float deg) {
    D2D1::Matrix3x2F now;
    t->GetTransform(&now);
    stack.push_back(now);
    auto m = D2D1::Matrix3x2F::Scale(sx, sy) * D2D1::Matrix3x2F::Rotation(deg) * D2D1::Matrix3x2F::Translation(x, y);
    t->SetTransform(m * now);
}
void Pic::pop() { t->SetTransform(stack.back()), stack.pop_back(); }
void Pic::rect(Rc r, Col c, float rad) {
    if (rad > 0) t->FillRoundedRectangle({rf(r), rad, rad}, ink(c));
    else t->FillRectangle(rf(r), ink(c));
}
void Pic::ell(float x, float y, float rx, float ry, Col c, float deg) {
    if (deg) push(x, y, 1, 1, deg), t->FillEllipse({{0, 0}, rx, ry}, ink(c)), pop();
    else t->FillEllipse({{x, y}, rx, ry}, ink(c));
}
void Pic::sky(Rc r, Col a, Col b) {
    ComPtr<ID2D1GradientStopCollection> gs;
    ComPtr<ID2D1LinearGradientBrush> g;
    D2D1_GRADIENT_STOP st[2] = {{0, cf(a)}, {1, cf(b)}};
    t->CreateGradientStopCollection(st, 2, &gs);
    t->CreateLinearGradientBrush({{r.x, r.y}, {r.x, r.b()}}, gs.Get(), &g);
    if (g) t->FillRectangle(rf(r), g.Get());
}
void Pic::glow(float x, float y, float r, Col c) {
    ComPtr<ID2D1GradientStopCollection> gs;
    ComPtr<ID2D1RadialGradientBrush> g;
    D2D1_GRADIENT_STOP st[3] = {{0, cf(c)}, {.5f, cf(fade(c, .35f))}, {1, cf(fade(c, 0))}};
    t->CreateGradientStopCollection(st, 3, &gs);
    t->CreateRadialGradientBrush({{x, y}, {0, 0}, r, r}, gs.Get(), &g);
    if (g) t->FillEllipse({{x, y}, r, r}, g.Get());
}
void Pic::line(float x1, float y1, float x2, float y2, float w, Col c) { t->DrawLine({x1, y1}, {x2, y2}, ink(c), w, round_caps.Get()); }
static ComPtr<ID2D1PathGeometry> path_of(const vector<P2>& p, bool closed, bool round) {
    ComPtr<ID2D1PathGeometry> g;
    ComPtr<ID2D1GeometrySink> k;
    int n = (int)p.size();
    if (n < 2) return g;
    d2->CreatePathGeometry(&g), g->Open(&k);
    auto at = [&](int i) { return closed ? p[(i + n) % n] : p[std::clamp(i, 0, n - 1)]; };
    k->BeginFigure({p[0].x, p[0].y}, closed ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
    for (int i = 0; i < (closed ? n : n - 1); ++i) {
        P2 a = at(i - 1), b = at(i), c = at(i + 1), d = at(i + 2);
        if (round) k->AddBezier({{b.x + (c.x - a.x) / 6, b.y + (c.y - a.y) / 6}, {c.x - (d.x - b.x) / 6, c.y - (d.y - b.y) / 6}, {c.x, c.y}});
        else k->AddLine({c.x, c.y});
    }
    k->EndFigure(closed ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN), k->Close();
    return g;
}
void Pic::shape(const vector<P2>& p, Col c, bool round) { if (auto g = path_of(p, true, round)) t->FillGeometry(g.Get(), ink(c)); }
void Pic::curve(const vector<P2>& p, float w, Col c, bool round) { if (auto g = path_of(p, false, round)) t->DrawGeometry(g.Get(), ink(c), w, round_caps.Get()); }
void Pic::img(ID2D1Bitmap* b, Rc r, float a) { if (b) t->DrawBitmap(b, rf(r), a, D2D1_BITMAP_INTERPOLATION_MODE_LINEAR); }
void pic_on(HDC dc, int w, int h, const std::function<void(Pic&)>& f) {
    RECT rc{0, 0, w, h};
    { PROF("bind"); if (FAILED(rt->BindDC(dc, &rc))) return; }
    { PROF("begin"); rt->BeginDraw(), rt->SetTransform(D2D1::Matrix3x2F::Identity()); }
    { PROF("draw"); Pic p(rt.Get()); f(p); }
    { PROF("end"); rt->EndDraw(), GdiFlush(); }
}
vector<uint32_t> pic_pixels(int w, int h, const std::function<void(Pic&)>& f) {
    BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB}};
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    vector<uint32_t> o((size_t)w * h);
    if (b) {
        HGDIOBJ old = SelectObject(dc, b);
        pic_on(dc, w, h, f);
        memcpy(o.data(), bits, o.size() * 4);
        SelectObject(dc, old), DeleteObject(b);
    }
    DeleteDC(dc);
    return o;
}
void Surface::pic(Rc r, float units, const std::function<void(Pic&)>& f) {
    r = m(r);
    rt->PushAxisAlignedClip(rf(r), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    { Pic p(rt.Get()); p.push(r.x, r.y, r.w / units, r.w / units), f(p); }
    rt->PopAxisAlignedClip();
}
void Surface::ring(float cx, float cy, float rad, float w, float v, Col c, Col back) {
    if (rtl) cx = W() - cx;
    rt->DrawEllipse({{cx, cy}, rad, rad}, ink(back), w);
    v = std::clamp(v, 0.f, 1.f);
    if (v <= .001f) return;
    if (v >= .999f) { rt->DrawEllipse({{cx, cy}, rad, rad}, ink(c), w); return; }
    ComPtr<ID2D1PathGeometry> g;
    ComPtr<ID2D1GeometrySink> k;
    d2->CreatePathGeometry(&g);
    g->Open(&k);
    float an = v * 6.2831853f;
    k->BeginFigure({cx, cy - rad}, D2D1_FIGURE_BEGIN_HOLLOW);
    k->AddArc({{cx + rad * sinf(an), cy - rad * cosf(an)}, {rad, rad}, 0, D2D1_SWEEP_DIRECTION_CLOCKWISE, v > .5f ? D2D1_ARC_SIZE_LARGE : D2D1_ARC_SIZE_SMALL});
    k->EndFigure(D2D1_FIGURE_END_OPEN);
    k->Close();
    rt->DrawGeometry(g.Get(), ink(c), w, round_caps.Get());
}
void Surface::line(float x1, float y1, float x2, float y2, Col c, float w) {
    if (rtl) x1 = W() - x1, x2 = W() - x2;
    rt->DrawLine({x1, y1}, {x2, y2}, ink(c), w, round_caps.Get());
}
void Surface::spark(Rc r, const float* v, int n, Col c) {
    r = m(r);
    ComPtr<ID2D1PathGeometry> g, f;
    ComPtr<ID2D1GeometrySink> k, j;
    d2->CreatePathGeometry(&g), d2->CreatePathGeometry(&f);
    g->Open(&k), f->Open(&j);
    auto pt = [&](int i) { return D2D1_POINT_2F{r.x + r.w * i / (n - 1), r.b() - r.h * std::clamp(v[i], 0.f, 1.f)}; };
    k->BeginFigure(pt(0), D2D1_FIGURE_BEGIN_HOLLOW);
    j->BeginFigure({r.x, r.b()}, D2D1_FIGURE_BEGIN_FILLED);
    j->AddLine(pt(0));
    for (int i = 1; i < n; ++i) {
        auto a = pt(i - 1), b = pt(i);
        float mx_ = (a.x + b.x) / 2;
        D2D1_BEZIER_SEGMENT z{{mx_, a.y}, {mx_, b.y}, b};
        k->AddBezier(z), j->AddBezier(z);
    }
    j->AddLine({r.r(), r.b()});
    k->EndFigure(D2D1_FIGURE_END_OPEN), j->EndFigure(D2D1_FIGURE_END_CLOSED);
    k->Close(), j->Close();
    rt->FillGeometry(f.Get(), ink(fade(c, .18f)));
    rt->DrawGeometry(g.Get(), ink(c), 1.5f, round_caps.Get());
}
void Surface::clip(Rc r) { rt->PushAxisAlignedClip(rf(m(r)), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE); }
void Surface::unclip() { rt->PopAxisAlignedClip(); }

// ---------------------------------------------------------------- controls
void Surface::hit(uint64_t i, Rc r, Fn fn, int want, const wstring& tip) { hits.push_back({i, m(r), std::move(fn), want, tip}); }
void Surface::toggle(uint64_t i, Rc r, bool on, std::function<void(bool)> fn) {
    float t = to(i, on ? 1.f : 0.f, 24, .8f), c = std::clamp(t, 0.f, 1.f);
    fill(r, r.h / 2, mix(th.fill2, th.accent, c));
    float d = r.h - 6;
    fill({r.x + 3 + (r.w - r.h) * t, r.y + 3, d, d}, d / 2, mix(th.text, th.on_accent, c));
    hit(i, r.in(-6), [=](const Ev&) { fn(!on); });
}
void Surface::dots(float x, float cy, int n, int at) {
    float y = cy - (n * 9 + 6) / 2.f;
    for (int i = 0; i < n; ++i) {
        float o = to(id("dots", i), i == at ? 1.f : 0.f, 24), h_ = 5 + 8 * o;
        fill({x, y, 5, h_}, 2.5f, mix(fade(th.dim, .7f), th.accent, o));
        y += h_ + 4;
    }
}
void Surface::slider(uint64_t i, Rc r, float v, std::function<void(float)> fn, wchar_t icon) {
    v = std::clamp(v, 0.f, 1.f);
    float x = held == i ? v : to(i, v, 30), rad = r.h / 2 * std::min(1.f, th.radius);
    fill(r, rad, th.fill2);
    if (icon) { // a thick one, as in quick settings
        clip({r.x, r.y, std::max(r.h, r.w * x), r.h});
        fill(r, rad, th.accent);
        unclip();
        glyph(icon, {r.x, r.y, r.h, r.h}, 15, th.on_accent);
    } else {
        fill({r.x, r.y, std::max(r.h, r.w * x), r.h}, rad, th.accent);
        float k = r.h / 2 + 4 + 2 * hov(i), kx = r.x + std::clamp(r.w * x, r.h / 2, r.w - r.h / 2);
        fill({kx - k, r.cy() - k, 2 * k, 2 * k}, k, th.light ? rgb(0xffffff) : rgb(0xf4f4f8));
        stroke({kx - k, r.cy() - k, 2 * k, 2 * k}, k, rgb(0, .15f));
    }
    hit(i, icon ? r : r.in(0, -8), [=](const Ev& e) {
        if (e.kind == WHEEL) fn(std::clamp(v + e.wheel * .04f, 0.f, 1.f));
        else fn(std::clamp(e.fx, 0.f, 1.f));
    }, DOWN | DRAG | WHEEL);
}
void Surface::button(uint64_t i, Rc r, wchar_t icon, const wstring& label, std::function<void()> fn, bool primary) {
    if (row_heard && label.size() > 1) row_heard(LK_BUTTON, label, L"", r);
    float o = hov(i);
    Col b = primary ? mix(th.accent, rgb(0xffffff, th.accent.a), .12f * o) : mix(th.fill, th.fill2, o);
    Col c = primary ? th.on_accent : th.text;
    fill(r, 10 * th.radius, b);
    float w = label.empty() ? 0 : tw(label, 13, 600), all = w + (icon ? 16 : 0) + (icon && w ? 8 : 0), x = r.cx() - all / 2;
    if (icon) glyph(icon, {x, r.y, 16, r.h}, 14, c), x += 24;
    if (w) text(label, {x, r.y, w + 4, r.h}, 13, c, LEFT, 600);
    hit(i, r, [=](const Ev&) { fn(); });
}
void Surface::iconbtn(uint64_t i, Rc r, wchar_t icon, std::function<void()> fn, const wstring& tip, float size) {
    fill(r, std::min(r.h / 2, 9 * th.radius), fade(th.fill2, hov(i)));
    glyph(icon, r, size, mix(th.dim, th.text, hov(i)));
    hit(i, r, [=](const Ev&) { fn(); }, CLICK, tip);
}
void Surface::segs(uint64_t i, Rc r, const vector<wstring>& l, int cur, std::function<void(int)> fn) {
    if (row_heard) for (auto& t : l) row_heard(LK_EXTRA, t, L"", r);
    fill(r, 10 * th.radius, th.fill);
    float w = r.w / l.size(), x = to(i, (float)cur, 22, .85f);
    if (cur >= 0) fill(Rc{r.x + w * x, r.y, w, r.h}.in(3), 8 * th.radius, th.fill2);
    for (int n = 0; n < (int)l.size(); ++n) {
        Rc c{r.x + w * n, r.y, w, r.h};
        text(l[n], c.in(6, 0), 12.5f, n == cur ? th.text : mix(th.dim, th.text, hov(id("seg", i + n))), CENTER, n == cur ? 600 : 400);
        hit(id("seg", i + n), c, [=](const Ev&) { fn(n); });
    }
}
// ---------------------------------------------------------------- text that is typed
static bool rtl_text(const wstring& t) { // the first letter decides
    for (wchar_t c : t) {
        if ((c >= 0x590 && c <= 0x8ff) || (c >= 0xfb1d && c <= 0xfefc)) return true;
        if (iswalpha(c)) return false;
    }
    return ar;
}
static ComPtr<IDWriteTextLayout> layout_of(const Edit& e0) {
    Edit dots;
    if (e0.mask) dots = e0, dots.t.assign(e0.t.size(), L'\u25CF');
    const Edit& e = e0.mask ? dots : e0;
    ComPtr<IDWriteTextLayout> l;
    bool r = rtl_text(e.t);
    if (e.multi) {
        dw->CreateTextLayout(e.t.c_str(), (UINT32)e.t.size(), format(e.size, 400, r ? RIGHT : LEFT, r, TF_WRAP | TF_TOP, 0), std::max(20.f, e.at.w), 1e6f, &l);
        return l;
    }
    DWRITE_TEXT_METRICS tm{}; // one line: as wide as it needs to be
    if (SUCCEEDED(dw->CreateTextLayout(e.t.c_str(), (UINT32)e.t.size(), format(e.size, 400, e.right ? RIGHT : LEFT, r, TF_TOP, 0), 1e5f, 1e3f, &l)) && l)
        l->GetMetrics(&tm), l->SetMaxWidth(std::max(std::max(20.f, e.at.w), tm.widthIncludingTrailingWhitespace + 3));
    return l;
}
static void edit_draw(const Edit& e, IDWriteTextLayout* l, bool on, float ox, float oy, Col c) { // what is marked, the text, the caret
    if (on && e.a != e.c) {
        UINT32 from = (UINT32)std::min(e.a, e.c), len = (UINT32)std::max(e.a, e.c) - from, n = 0;
        l->HitTestTextRange(from, len, ox, oy, nullptr, 0, &n);
        vector<DWRITE_HIT_TEST_METRICS> v(n);
        if (n && SUCCEEDED(l->HitTestTextRange(from, len, ox, oy, v.data(), n, &n)))
            for (auto& q : v) rt->FillRectangle({q.left, q.top, q.left + std::max(4.f, q.width), q.top + q.height}, ink(fade(th.accent, .4f)));
    }
    if (!e.t.empty()) rt->DrawTextLayout({ox, oy}, l, ink(c), D2D1_DRAW_TEXT_OPTIONS_ENABLE_COLOR_FONT);
    if (!on) return;
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS k{};
    l->HitTestTextPosition((UINT32)e.c, FALSE, &x, &y, &k);
    float cx = std::clamp(ox + x, e.at.x + 1, e.at.r() - 1), cy = oy + y;
    rt->DrawLine({cx, cy + 1}, {cx, cy + k.height - 1}, ink(th.accent), 1.6f, round_caps.Get());
}
void Surface::edit_mouse(Edit& e, const Ev& ev) {
    static Edit* who = nullptr;
    static ULONGLONG last = 0;
    static POINT was{};
    static int n = 0; // clicks one after the other at the same place
    auto l = layout_of(e);
    BOOL after, in;
    DWRITE_HIT_TEST_METRICS k{};
    focus = &e;
    if (!l || FAILED(l->HitTestPoint(mx - e.at.x + (e.multi ? 0 : e.shift), e.multi ? my - e.at.y + e.shift : 4, &after, &in, &k))) return;
    size_t to_ = std::min(e.t.size(), (size_t)k.textPosition + (after ? k.length : 0));
    if (ev.kind != DOWN) { if (!e.word) e.c = to_; return; }
    ULONGLONG now = GetTickCount64();
    n = who == &e && now - last < GetDoubleClickTime() && std::abs(ev.screen.x - was.x) + std::abs(ev.screen.y - was.y) < 8 ? n + 1 : 1;
    who = &e, last = now, was = ev.screen, e.word = n > 1;
    if (n == 1) { e.c = to_; if (GetKeyState(VK_SHIFT) >= 0) e.a = to_; return; }
    auto end = [&](wchar_t c) { return c == L'\n' || (n == 2 && c == L' '); }; // twice: the word, three times: the line
    size_t a = std::min((size_t)k.textPosition, e.t.size()), b = a;
    while (a > 0 && !end(e.t[a - 1])) --a;
    while (b < e.t.size() && !end(e.t[b])) ++b;
    e.a = a, e.c = b;
}
void Surface::field(uint64_t i, Rc r, Edit& e, const wstring& hint, wchar_t icon) {
    bool on = focus == &e;
    fill(r, 12 * th.radius, mix(th.fill, th.fill2, on ? .7f : hov(i)));
    if (on) stroke(r, 12 * th.radius, fade(th.accent, .7f), 1.2f);
    Rc t = r.in(12, 0);
    if (icon) glyph(icon, {t.x, t.y, 18, t.h}, 15, th.dim), t.x += 28, t.w -= 28;
    if (e.t.empty()) text(hint, t, 14, th.dim);
    else t.w -= 24;
    e.multi = false, e.right = rtl, e.size = 14, e.at = m(t);
    e.c = std::min(e.c, e.t.size()), e.a = std::min(e.a, e.t.size());
    Edit* p = &e;
    hit(i, r, [this, p](const Ev& ev) {
        if (ev.kind != RCLICK) return edit_mouse(*p, ev);
        focus = p;
        vector<std::pair<int, wstring>> v;
        if (p->a != p->c && !p->mask) v.push_back({1, T(L"Cut", L"قص")}), v.push_back({2, T(L"Copy", L"نسخ")});
        if (IsClipboardFormatAvailable(CF_UNICODETEXT)) v.push_back({3, T(L"Paste", L"لصق")});
        if (!p->t.empty()) v.push_back({4, T(L"Select all", L"تحديد الكل")});
        if (v.empty()) return;
        int c = popup(h, ev.screen, v);
        if (c == 1 || c == 2) edit_copy(*p, c == 1);
        if (c == 3) edit_paste(*p);
        if (c == 4) p->a = 0, p->c = p->t.size();
        touch();
    }, DOWN | DRAG | RCLICK);
    if (!e.t.empty()) iconbtn(i ^ 0x7e, {r.r() - 34, r.cy() - 13, 26, 26}, 0xE711, [this, p] { p->put(L""), focus = p; if (p->changed) p->changed(); }, T(L"Clear", L"امسح"), 10);
    auto l = layout_of(e);
    if (!l) return;
    float x = 0, y = 0, over = std::max(0.f, l->GetMaxWidth() - e.at.w);
    DWRITE_HIT_TEST_METRICS k{};
    l->HitTestTextPosition((UINT32)e.c, FALSE, &x, &y, &k);
    e.shift = on ? std::min(std::max(0.f, x - 2), std::max(e.shift, x + 3 - e.at.w)) : rtl ? over : 0;
    e.shift = std::clamp(e.shift, 0.f, over);
    clip(t);
    edit_draw(e, l.Get(), on, e.at.x - e.shift, r.cy() - k.height / 2, th.text);
    unclip();
}
void Surface::area(uint64_t i, Rc r, Edit& e, const wstring& hint, float size, Col c) {
    e.multi = true, e.size = size, e.at = m(r);
    e.c = std::min(e.c, e.t.size()), e.a = std::min(e.a, e.t.size());
    auto l = layout_of(e);
    if (!l) return;
    bool on = focus == &e;
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS k{};
    DWRITE_TEXT_METRICS tm{};
    l->HitTestTextPosition((UINT32)e.c, FALSE, &x, &y, &k), l->GetMetrics(&tm);
    if (on) e.shift = std::min(y, std::max(e.shift, y + k.height - e.at.h));
    e.shift = std::clamp(e.shift, 0.f, std::max(0.f, tm.height - e.at.h));
    clip(r);
    if (e.t.empty()) text(hint, r, size, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
    edit_draw(e, l.Get(), on, e.at.x, e.at.y - e.shift, c);
    unclip();
    Edit* p = &e;
    hit(i, r, [this, p](const Ev& ev) {
        if (ev.kind == WHEEL) { p->shift -= ev.wheel * 44.f; if (focus == p) focus = nullptr; return; }
        edit_mouse(*p, ev);
    }, DOWN | DRAG | WHEEL);
}
static void edit_mark(Edit& e) { // for Ctrl+Z
    if (!e.undo.empty() && e.undo.back() == e.t) return;
    e.undo.push_back(e.t);
    if (e.undo.size() > 40) e.undo.erase(e.undo.begin());
}
static bool edit_cut(Edit& e) {
    if (e.a == e.c) return false;
    size_t from = std::min(e.a, e.c), to = std::max(e.a, e.c);
    edit_mark(e), e.t.erase(from, to - from), e.a = e.c = from;
    return true;
}
void Surface::edit_put(Edit& e, const wstring& all) {
    if (!edit_cut(e) && (all.size() > 1 || all == L" " || all == L"\n")) edit_mark(e);
    size_t most = e.multi ? 20000 : 500;
    wstring s_ = all.substr(0, most - std::min(most, e.t.size()));
    e.c = std::min(e.c, e.t.size());
    e.t.insert(e.c, s_), e.c += s_.size(), e.a = e.c;
    if (e.changed) e.changed();
    touch();
}
void Surface::edit_copy(Edit& e, bool cut) {
    if (e.mask) return;
    if (e.a == e.c) return;
    wstring o;
    for (wchar_t x : e.t.substr(std::min(e.a, e.c), std::max(e.a, e.c) - std::min(e.a, e.c))) { if (x == L'\n') o += L'\r'; o += x; }
    clip_use(o, false);
    if (cut && edit_cut(e) && e.changed) e.changed();
}
void Surface::edit_paste(Edit& e) {
    if (!OpenClipboard(h)) return;
    wstring t;
    if (HANDLE d = GetClipboardData(CF_UNICODETEXT)) if (auto* p = (const wchar_t*)GlobalLock(d)) t = p, GlobalUnlock(d);
    CloseClipboard();
    if (e.multi) std::erase_if(t, [](wchar_t x) { return x < 32 && x != L'\n' && x != L'\t'; });
    else for (auto& x : t = trim(t)) if (x < 32) x = L' ';
    if (!t.empty()) edit_put(e, t);
}
void Surface::edit_key(Edit& e, WPARAM w) {
    bool ctrl = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_MENU) >= 0, shift = GetKeyState(VK_SHIFT) < 0, ch = false;
    size_t &c = e.c, n = e.t.size();
    c = std::min(c, n), e.a = std::min(e.a, n);
    auto low = [&](size_t i) { return i < n && e.t[i] >= 0xdc00 && e.t[i] <= 0xdfff; }; // the second half of an emoji
    auto space = [&](size_t i) { return e.t[i] == L' ' || e.t[i] == L'\n'; };
    auto back = [&](size_t i, bool word) {
        if (!i) return i;
        if (word) { while (i && space(i - 1)) --i; while (i && !space(i - 1)) --i; return i; }
        return low(i - 1) && i > 1 ? i - 2 : i - 1;
    };
    auto fwd = [&](size_t i, bool word) {
        if (i >= n) return n;
        if (word) { while (i < n && !space(i)) ++i; while (i < n && space(i)) ++i; return i; }
        return low(i + 1) ? i + 2 : i + 1;
    };
    auto moved = [&] { if (!shift) e.a = c; };
    if (w == VK_LEFT || w == VK_RIGHT) {
        bool f = (w == VK_RIGHT) != rtl_text(e.t);
        if (e.a != c && !shift) c = f ? std::max(e.a, c) : std::min(e.a, c);
        else c = f ? fwd(c, ctrl) : back(c, ctrl);
        moved();
    } else if (w == VK_UP || w == VK_DOWN) {
        if (auto l = layout_of(e); l && e.multi) {
            float x, y;
            BOOL after, in;
            DWRITE_HIT_TEST_METRICS k{};
            l->HitTestTextPosition((UINT32)c, FALSE, &x, &y, &k);
            float to_y = w == VK_UP ? y - k.height / 2 : y + k.height * 1.5f;
            if (to_y < 0) c = 0;
            else l->HitTestPoint(x, to_y, &after, &in, &k), c = std::min(n, (size_t)k.textPosition + (after ? k.length : 0));
            moved();
        }
    } else if (w == VK_HOME || w == VK_END) {
        if (ctrl || !e.multi) c = w == VK_HOME ? 0 : n;
        else if (auto l = layout_of(e)) {
            UINT32 lines = 0;
            l->GetLineMetrics(nullptr, 0, &lines);
            vector<DWRITE_LINE_METRICS> v(lines);
            if (lines && SUCCEEDED(l->GetLineMetrics(v.data(), lines, &lines))) {
                size_t from = 0;
                for (size_t i = 0; i < v.size(); ++i) {
                    if (c < from + v[i].length || i + 1 == v.size()) { c = w == VK_HOME ? from : from + v[i].length - (i + 1 == v.size() ? 0 : std::max(1u, v[i].newlineLength)); break; }
                    from += v[i].length;
                }
            }
        }
        moved();
    } else if (w == VK_BACK) {
        if (edit_cut(e)) ch = true;
        else if (c) { size_t f = back(c, ctrl); if (ctrl) edit_mark(e); e.t.erase(f, c - f), c = e.a = f, ch = true; }
    } else if (w == VK_DELETE) {
        if (edit_cut(e)) ch = true;
        else if (c < n) { size_t f = fwd(c, ctrl); if (ctrl) edit_mark(e); e.t.erase(c, f - c), ch = true; }
    } else if (w == VK_RETURN) {
        if (e.multi) edit_put(e, L"\n");
        else if (e.enter) e.enter();
    }
    else if (w == VK_ESCAPE) focus = nullptr;
    else if (ctrl && w == 'A') e.a = 0, c = n;
    else if (ctrl && (w == 'C' || w == 'X')) edit_copy(e, w == 'X');
    else if (ctrl && w == 'V') edit_paste(e);
    else if (ctrl && w == 'Z' && !e.undo.empty()) e.t = e.undo.back(), e.undo.pop_back(), e.a = c = e.t.size(), ch = true;
    if (ch && e.changed) e.changed();
    touch();
}

// ---------------------------------------------------------------- windows
float Surface::to(uint64_t key, float target, float speed, float damp) {
    static bool motion = true;
    static ULONGLONG seen = 0;
    if (ULONGLONG n = GetTickCount64(); n - seen > 500) seen = n, motion = cfg.b("look.motion", true) && !demo;
    auto [it, fresh] = springs.try_emplace(key, Spring{target, 0});
    Spring& p = it->second;
    if (fresh || !motion) { p = {target, 0}; return target; }
    float eps = std::abs(target) > 2 || std::abs(p.x) > 2 ? .12f : .004f;
    if (std::abs(p.x - target) < eps && std::abs(p.v) < eps * 20) { p = {target, 0}; return target; }
    for (int n = 0; n < 4; ++n) {
        float d = dt / 4;
        p.v += (-2 * damp * speed * p.v - speed * speed * (p.x - target)) * d;
        p.x += p.v * d;
    }
    wants = true;
    return p.x;
}
Surface::~Surface() {
    carry_lost(this);
    if (h) SetWindowLongPtrW(h, GWLP_USERDATA, 0), DestroyWindow(h);
    if (mem) DeleteDC(mem);
    if (bmp) DeleteObject(bmp);
    std::erase(surfaces, this);
}
void Surface::create(bool topmost, const wchar_t* title) {
    static ATOM cls = 0;
    if (!cls) {
        WNDCLASSW c{};
        c.style = CS_DBLCLKS;
        c.lpfnWndProc = proc;
        c.hInstance = GetModuleHandleW(nullptr);
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        c.hIcon = LoadIconW(c.hInstance, MAKEINTRESOURCEW(1));
        c.lpszClassName = L"BarqSurface";
        cls = RegisterClassW(&c);
    }
    surfaces.push_back(this);
    if (demo) return;
    DWORD ex = WS_EX_LAYERED | WS_EX_TOOLWINDOW | (topmost ? WS_EX_TOPMOST : 0) | (focusable ? 0 : WS_EX_NOACTIVATE) | (through ? WS_EX_TRANSPARENT : 0);
    h = CreateWindowExW(ex, L"BarqSurface", title, WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)this);
}
void Surface::place(int x, int y, int w, int hh) {
    px = x, py = y;
    if (w != pw || hh != ph) dirty = true;
    pw = std::max(1, w), ph = std::max(1, hh);
    if (shown && !dirty) push();
    dirty = true;
}
void Surface::show(bool animated) {
    closing = false;
    if (shown && !moving) return;
    if (!shown) {
        open = {animated && cfg.b("look.motion", true) ? 0.f : 1.f, 0};
        alpha = open.x, offy = 0;
        shown = true, dirty = true;
        last = GetTickCount64();
        render();
        if (h) ShowWindow(h, focusable && !quiet ? SW_SHOW : SW_SHOWNOACTIVATE);
    }
    moving = open.x < 1;
}
void Surface::hide(bool animated) {
    if (!shown || closing) return;
    if (animated && cfg.b("look.motion", true)) { closing = moving = true; return; }
    shown = moving = closing = false;
    hot = 0;
    if (h) ShowWindow(h, SW_HIDE);
    if (mem) DeleteDC(mem), mem = nullptr; // nothing is kept for a window nobody sees
    if (bmp) DeleteObject(bmp), bmp = nullptr;
    bw = bh = 0;
    closed();
}
void Surface::render() {
    PROF("render " + string(typeid(*this).name()));
    before();
    if (!mem || bw != pw || bh != ph) {
        if (mem) DeleteDC(mem);
        if (bmp) DeleteObject(bmp);
        BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), pw, -ph, 1, 32, BI_RGB}};
        void* bits;
        mem = CreateCompatibleDC(nullptr);
        bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        SelectObject(mem, bmp);
        bw = pw, bh = ph;
    }
    ULONGLONG now = GetTickCount64();
    dt = std::min(.034f, std::max(.004f, (now - last) / 1000.f));
    last = now;
    RECT rc{0, 0, pw, ph};
    if (FAILED(rt->BindDC(mem, &rc))) return;
    dirty = wants = false;
    hits.clear();
    rt->BeginDraw();
    rt->SetTransform(D2D1::Matrix3x2F::Scale(s, s));
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));
    { PROF("paint " + string(typeid(*this).name())); paint(); }
    { PROF("raster " + string(typeid(*this).name())); rt->EndDraw(); }
    painted();
    push();
}
unsigned* Surface::raw() {
    BITMAP b{};
    GdiFlush();
    return bmp && bw == pw && bh == ph && GetObjectW(bmp, sizeof b, &b) ? (unsigned*)b.bmBits : nullptr;
}
void Surface::push(const RECT* part) {
    if (!h || !mem || (focusable && IsIconic(h))) return; // put away: it is drawn again when it comes back
    PROF("push");
    POINT src{}, dst{px, py + (int)std::lround(offy * s)};
    float a = alpha;
    if (stays) {
        a *= oled_faint(mon);
        if (P2 o = lays_itself ? P2{} : oled_shift(mon); o.x || o.y) dst.x += std::lround(o.x), dst.y += std::lround(o.y);
    }
    SIZE z{pw, ph};
    BLENDFUNCTION bf{AC_SRC_OVER, 0, (BYTE)std::lround(std::clamp(a, 0.f, 1.f) * 255), AC_SRC_ALPHA};
    if (part) {
        UPDATELAYEREDWINDOWINFO i{sizeof i, nullptr, &dst, &z, mem, &src, 0, &bf, ULW_ALPHA, part};
        UpdateLayeredWindowIndirect(h, &i);
        return;
    }
    UpdateLayeredWindow(h, nullptr, &dst, &z, mem, &src, 0, &bf, ULW_ALPHA);
}
bool Surface::step(float d) {
    if (dead) return false;
    if (!shown) return false;
    if (moving) { // opening and closing only move the finished picture
        float t = closing ? 0.f : 1.f, sp = closing ? 34.f : 24.f;
        for (int n = 0; n < 4; ++n) {
            open.v += (-2 * sp * open.v - sp * sp * (open.x - t)) * d / 4;
            open.x += open.v * d / 4;
        }
        if (std::abs(open.x - t) < .01f) open = {t, 0}, moving = false;
        alpha = open.x;
        offy = (1 - open.x) * (py * 2 > GetSystemMetrics(SM_CYSCREEN) * .8f ? 14.f : -14.f);
        if (!moving && closing) { closing = false; hide(false); return false; }
        if (!dirty && !wants) push();
    }
    if (dirty || wants) render();
    return moving || wants || dirty;
}
bool frame() {
    static ULONGLONG prev = 0;
    ULONGLONG now = GetTickCount64();
    float d = std::min(.034f, std::max(.004f, (now - prev) / 1000.f));
    prev = now;
    bool more = false;
    for (size_t i = 0; i < surfaces.size(); ++i) more |= surfaces[i]->step(d);
    for (size_t i = 0; i < surfaces.size();)
        if (surfaces[i]->dead) delete surfaces[i]; // takes itself off the list
        else ++i;
    return more;
}
void touch_all() { for (auto* s : surfaces) s->touch(); }

void Surface::event(int kind, int wheel_) {
    // Pressing belongs to what is on top, even if it only waits for the whole click. Otherwise the
    // part of the window behind a button starts to drag, and the click never arrives.
    uint64_t want = held && (kind & (DOWN | DRAG | UP)) ? held : 0;
    for (size_t n = hits.size(); n-- > 0;) {
        Hit& t = hits[n];
        if (want ? t.id != want : !t.r.has(mx, my)) continue;
        if (!(t.want & kind)) { if (want) return; continue; }
        Ev e;
        e.kind = kind, e.wheel = wheel_, e.x = rtl ? W() - mx : mx, e.y = my;
        e.fx = (mx - t.r.x) / std::max(1.f, t.r.w), e.fy = (my - t.r.y) / std::max(1.f, t.r.h);
        if (rtl) e.fx = 1 - e.fx;
        GetCursorPos(&e.screen);
        e.rect = {px + (int)(t.r.x * s), py + (int)(t.r.y * s), px + (int)(t.r.r() * s), py + (int)(t.r.b() * s)};
        Fn f = t.fn; // the list may be built anew inside
        touch();
        if (f) f(e);
        return;
    }
    if (kind == WHEEL) wheel(wheel_), touch();
}

LRESULT CALLBACK Surface::proc(HWND h, UINT msg, WPARAM w, LPARAM l) {
    auto* s = (Surface*)GetWindowLongPtrW(h, GWLP_USERDATA);
    if (!s) return DefWindowProcW(h, msg, w, l);
    bool done = false;
    LRESULT res = s->message(msg, w, l, done);
    if (done) return res;
    if (carry_msg(s, msg, l)) return 0;
    auto at = [&] { s->mx = GET_X_LPARAM(l) / s->s, s->my = GET_Y_LPARAM(l) / s->s; };
    auto find = [&]() -> Hit* {
        for (size_t n = s->hits.size(); n-- > 0;)
            if (s->hits[n].r.has(s->mx, s->my)) return &s->hits[n];
        return nullptr;
    };
#ifdef BARQ_PROF
    if (msg == WM_APP + 77 && (!s->shown || !s->mem)) return 0;
    if (msg == WM_APP + 77) { // for tests: the picture of this window as a file
        BITMAP b{};
        DIBSECTION d{};
        GetObjectW(GetCurrentObject(s->mem, OBJ_BITMAP), sizeof d, &d);
        b = d.dsBm;
        BITMAPFILEHEADER f{0x4d42, (DWORD)(54 + b.bmWidth * b.bmHeight * 4), 0, 0, 54};
        BITMAPINFOHEADER i{40, b.bmWidth, d.dsBmih.biHeight, 1, 32};
        string o((char*)&f, 14);
        o.append((char*)&i, 40).append((char*)b.bmBits, (size_t)b.bmWidth * b.bmHeight * 4);
        write_file(data_dir() + fmt(L"\\s%lld.bmp", (long long)h), o);
        return 1;
    }
#endif
    if (msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST && !IsWindowEnabled(h)) return 0; // a dialog of Windows is open in front of it
    switch (msg) {
    case WM_MOUSEACTIVATE: return s->focusable ? MA_ACTIVATE : MA_NOACTIVATE;
    case WM_MOUSEMOVE: {
        at();
        if (!s->tracking) {
            TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h};
            TrackMouseEvent(&t);
            s->tracking = true;
        }
        Hit* f = find();
        uint64_t now = f ? f->id : 0;
        if (now != s->hot) {
            s->hot = now, s->touch();
            if (f && !f->tip.empty()) {
                RECT r{s->px + (int)(f->r.x * s->s), s->py + (int)(f->r.y * s->s), s->px + (int)(f->r.r() * s->s), s->py + (int)(f->r.b() * s->s)};
                MONITORINFO mi{sizeof mi};
                GetMonitorInfoW(s->mon, &mi);
                tip_show(f->tip, r, r.top > (mi.rcMonitor.top + mi.rcMonitor.bottom) / 2);
            } else tip_hide();
        }
        if (s->held) s->event(DRAG);
        return 0;
    }
    case WM_MOUSELEAVE:
#ifdef BARQ_PROF
        extern bool test_hold;
        if (test_hold) return 0; // for tests: the real mouse is somewhere else
#endif
        s->tracking = false;
        if (!s->held) s->mx = s->my = -1e6f, s->hot = 0;
        s->left(), s->touch(), tip_hide();
        return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
        at(), tip_hide();
        Hit* f = find();
        s->held = f ? f->id : 0;
        if (f) SetCapture(h);
        else if (s->focus) s->focus = nullptr, s->touch();
        s->event(DOWN);
        return 0;
    }
    case WM_LBUTTONUP: {
        at();
        uint64_t was = s->held;
        if (was) s->event(UP);
        s->held = 0;
        ReleaseCapture();
        Hit* f = find();
        // what is pressed and dragged, like a slider, keeps the click to itself: it is not for what lies behind
        if (f && f->id == was && ((f->want & CLICK) || !(f->want & DOWN))) s->event(CLICK);
        return 0;
    }
    case WM_CAPTURECHANGED: s->held = 0; return 0;
    case WM_RBUTTONUP: at(), tip_hide(), s->event(RCLICK); return 0;
    case WM_MBUTTONUP: at(), s->event(MCLICK); return 0;
    case WM_MOUSEWHEEL: s->event(WHEEL, GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1); return 0;
    case WM_CHAR:
        if (Edit* e = s->focus; e && w >= 32 && w != 127) s->edit_put(*e, wstring(1, (wchar_t)w));
        return 0;
    case WM_KEYDOWN: {
        if (s->key(w)) { s->touch(); return 0; }
        if (w == VK_ESCAPE && s->panel) { s->hide(true); return 0; }
        if (s->focus) s->edit_key(*s->focus, w);
        return 0;
    }
    case WM_ACTIVATE:
        if (LOWORD(w) == WA_INACTIVE && s->panel) s->hide(true);
        return 0;
    case WM_CLOSE: s->hide(true); return 0;
    }
    return DefWindowProcW(h, msg, w, l);
}

LRESULT Window::message(UINT m, WPARAM, LPARAM l, bool&) {
    if (m == WM_MOVE && !IsIconic(h)) px = (short)LOWORD(l), py = (short)HIWORD(l), mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), touch();
    return 0;
}
void Window::start(int w, int h_, const wchar_t* title) {
    create(false, title);
    SetWindowLongW(h, GWL_EXSTYLE, (GetWindowLongW(h, GWL_EXSTYLE) & ~WS_EX_TOOLWINDOW) | WS_EX_APPWINDOW);
    POINT p;
    GetCursorPos(&p);
    mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), s = dpi_of(mon);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    RECT r = mi.rcWork;
    s = std::min(s, std::max(.6f, (r.right - r.left - 8) / (float)w)); // an upright screen is narrow: everything a little smaller, nothing cut off
    w = std::min((int)(w * s), (int)(r.right - r.left)), h_ = std::min((int)(h_ * s), (int)(r.bottom - r.top));
    place((r.left + r.right - w) / 2, (r.top + r.bottom - h_) / 2, w, h_);
}

// ---------------------------------------------------------------- the label beside the mouse
struct Tip : Surface {
    wstring t;
    void paint() override {
        glass({6, 6, W() - 12, H() - 12}, 9 * th.radius, .35f);
        text(t, {6, 6, W() - 12, H() - 13}, 12.5f, th.text, CENTER, 500);
    }
};
static Tip* tip = nullptr;
void tip_show(const wstring& t, RECT r, bool above) {
    if (demo) return;
    if (!tip) tip = new Tip, tip->through = true, tip->create(true);
    tip->mon = MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST);
    tip->s = dpi_of(tip->mon), tip->t = t;
    int w = (int)((std::min(420.f, tip->tw(t, 12.5f, 500)) + 38) * tip->s), h = (int)(42 * tip->s);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(tip->mon, &mi);
    int x = std::clamp((int)(r.left + r.right) / 2 - w / 2, (int)mi.rcMonitor.left, (int)mi.rcMonitor.right - w);
    tip->place(x, above ? r.top - h : r.bottom, w, h);
    tip->show();
    SetWindowPos(tip->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}
void tip_hide() { if (tip) tip->hide(); }

// ---------------------------------------------------------------- pictures
ComPtr<ID2D1Bitmap> make_bitmap(const void* px, int w, int h) {
    ComPtr<ID2D1Bitmap> b;
    if (rt) rt->CreateBitmap({(UINT)w, (UINT)h}, px, w * 4, D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED)), &b);
    return b;
}
ComPtr<ID2D1Bitmap> decode_image(const string& bytes, int max_size, Col* mean) {
    ComPtr<IWICStream> st;
    ComPtr<IWICBitmapDecoder> de;
    ComPtr<IWICBitmapFrameDecode> f;
    ComPtr<IWICFormatConverter> c;
    ComPtr<IWICBitmapScaler> sc;
    if (bytes.empty() || FAILED(wic->CreateStream(&st)) || FAILED(st->InitializeFromMemory((BYTE*)bytes.data(), (DWORD)bytes.size()))) return {};
    if (FAILED(wic->CreateDecoderFromStream(st.Get(), nullptr, WICDecodeMetadataCacheOnDemand, &de)) || FAILED(de->GetFrame(0, &f))) return {};
    UINT w, h;
    f->GetSize(&w, &h);
    if (!w || !h) return {};
    float k = std::min(1.f, (float)max_size / std::max(w, h));
    w = std::max(1u, (UINT)(w * k)), h = std::max(1u, (UINT)(h * k));
    wic->CreateBitmapScaler(&sc);
    wic->CreateFormatConverter(&c);
    if (FAILED(sc->Initialize(f.Get(), w, h, WICBitmapInterpolationModeFant)) || FAILED(c->Initialize(sc.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom))) return {};
    vector<uint32_t> px(w * h);
    if (FAILED(c->CopyPixels(nullptr, w * 4, (UINT)px.size() * 4, (BYTE*)px.data()))) return {};
    if (mean) {
        double r = 0, g = 0, b = 0, n = 0;
        for (uint32_t p : px) {
            float R = ((p >> 16) & 255) / 255.f, G = ((p >> 8) & 255) / 255.f, B = (p & 255) / 255.f;
            float q = std::max({R, G, B}) - std::min({R, G, B}) + .02f;
            r += R * q, g += G * q, b += B * q, n += q;
        }
        *mean = {(float)(r / n), (float)(g / n), (float)(b / n), 1};
    }
    return make_bitmap(px.data(), w, h);
}

// Sample pictures for the README: painted by the program itself, never taken from a real screen.
vector<uint32_t> demo_wall(int, int); // wall.cpp
void save_shot(const wstring& file, vector<Surface*> list, int w, int h, const vector<uint32_t>* back) {
    vector<uint32_t> out((size_t)w * h);
    out = back ? *back : demo_wall(w, h);
    for (auto* s : list) {
        s->shown = true, s->alpha = 1;
        s->render(), s->render(); // the second time with everything in its place
        GdiFlush();
        DIBSECTION ds{};
        GetObjectW(s->bmp, sizeof ds, &ds);
        auto* src = (uint32_t*)ds.dsBm.bmBits;
        for (int y = 0; y < s->ph; ++y)
            for (int x = 0; x < s->pw; ++x) {
                int X = s->px + x, Y = s->py + y;
                if (X < 0 || Y < 0 || X >= w || Y >= h) continue;
                uint32_t a = src[y * s->pw + x], &b = out[(size_t)Y * w + X];
                uint32_t k = 255 - (a >> 24), o = 0xff000000;
                for (int c = 0; c < 24; c += 8) o |= std::min(255u, ((a >> c) & 255) + ((b >> c) & 255) * k / 255) << c;
                b = o;
            }
    }
    ComPtr<IWICStream> st;
    ComPtr<IWICBitmapEncoder> en;
    ComPtr<IWICBitmapFrameEncode> fr;
    wic->CreateStream(&st);
    if (FAILED(st->InitializeFromFilename(file.c_str(), GENERIC_WRITE))) return;
    wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &en);
    en->Initialize(st.Get(), WICBitmapEncoderNoCache);
    en->CreateNewFrame(&fr, nullptr);
    fr->Initialize(nullptr);
    fr->SetSize(w, h);
    WICPixelFormatGUID pf = GUID_WICPixelFormat32bppBGRA;
    fr->SetPixelFormat(&pf);
    fr->WritePixels(h, w * 4, (UINT)out.size() * 4, (BYTE*)out.data());
    fr->Commit(), en->Commit();
}
void Surface::trim_hits(size_t from, Rc area) {
    area = m(area);
    for (size_t i = from; i < hits.size();) {
        Rc& r = hits[i].r;
        float a = std::max(r.x, area.x), b = std::max(r.y, area.y), c = std::min(r.r(), area.r()), d = std::min(r.b(), area.b());
        if (c <= a || d <= b) { hits.erase(hits.begin() + i); continue; }
        r = {a, b, c - a, d - b}, ++i;
    }
}
