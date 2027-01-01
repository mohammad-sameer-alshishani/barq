// Snow or rain in front of everything, clicks go through it. It lives in the process of the characters.
// One picture as large as the screen would have to go to Windows for every step. Instead only the few dots
// around each flake are painted and handed over, so a step costs about as much as moving the mouse.
#include "core.h"

HWND dock_of(HMONITOR m, RECT* r); // pets.cpp
static float rnd(float a = 0, float b = 1) {
    static unsigned seed = GetTickCount() | 1;
    seed = seed * 1664525u + 1013904223u;
    return a + (b - a) * ((seed >> 8) & 0xffff) / 65535.f;
}
static RECT both(RECT a, RECT b) { RECT u; UnionRect(&u, &a, &b); return u; }
static int area(RECT r) { return (r.right - r.left) * (r.bottom - r.top); }

struct Flake { float x, y, z, turn, spin; RECT box{}; }; // z: how near it is, 0 to 1
struct Sky {
    int w = 0, h = 0;
    float s = 1, wind = 0;
    bool rain = false;
    uint32_t* px = nullptr; // premultiplied
    vector<Flake> v;
    vector<RECT> todo;      // what looks different now
    // what lies on the dock
    float left = 0, right = 0, top = 0, cell = 4;
    vector<float> pile;

    static uint32_t over(uint32_t under, uint32_t p) { // p in front
        uint32_t k = 255 - (p >> 24), o = 0;
        for (int c = 0; c < 32; c += 8) o |= std::min(255u, (p >> c & 255) + (under >> c & 255) * k / 255) << c;
        return o;
    }
    static uint32_t dot(float white, float dark, unsigned rgb_ = 0xffffff) { // a light dot with a breath of shade, or it would be lost on a white window
        white = std::clamp(white, 0.f, 1.f), dark = std::clamp(dark, 0.f, 1.f) * (1 - white);
        uint32_t a = (uint32_t)((white + dark) * 255 + .5f), o = a << 24;
        for (int c = 0; c < 24; c += 8) o |= (uint32_t)((rgb_ >> c & 255) * white + .5f) << c;
        return o;
    }
    float size(const Flake& f) const { return rain ? (13 + 15 * f.z) * s : (1.3f + 3.4f * f.z * f.z) * s; }
    float speed(const Flake& f) const { return (rain ? 620 + 420 * f.z : 30 + 58 * f.z) * s; }
    float drift(const Flake& f) const { return rain ? wind * 260 * s : (wind * 70 * (.45f + f.z) + sinf(f.turn) * 13) * s; }
    void start(int n) {
        v.resize(n);
        for (auto& f : v) f = {rnd(0, (float)w), rnd(-(float)h * (rain ? .3f : 1), 0), rnd(), rnd(0, 6.28f), rnd(.5f, 1.4f)}; // it begins from above
    }
    void clear(RECT r) { for (int y = r.top; y < r.bottom; ++y) memset(px + (size_t)y * w + r.left, 0, (r.right - r.left) * 4); }
    RECT cut(float x0, float y0, float x1, float y1) const {
        RECT r{std::max(0, (int)floorf(x0)), std::max(0, (int)floorf(y0)), std::min(w, (int)ceilf(x1)), std::min(h, (int)ceilf(y1))};
        return r.right > r.left && r.bottom > r.top ? r : RECT{};
    }
    void draw(Flake& f) {
        float r = size(f);
        if (rain) {
            float dx = drift(f) / speed(f) * r, a = .22f + .30f * f.z, wide_ = (.55f + .35f * f.z) * s; // from (x, y) back up to where it came from
            f.box = cut(std::min(f.x, f.x - dx) - wide_ - 1, f.y - r, std::max(f.x, f.x - dx) + wide_ + 1, f.y);
            for (int y = f.box.top; y < f.box.bottom; ++y) {
                float t = (f.y - y - .5f) / r, cx = f.x - dx * t, fade_ = a * (1 - t * .8f);
                for (int x = std::max(f.box.left, (LONG)(cx - wide_ - 1.5f)); x < std::min(f.box.right, (LONG)(cx + wide_ + 2)); ++x)
                    if (float c = std::clamp(wide_ + .5f - std::abs(x + .5f - cx), 0.f, 1.f); c > .02f) { uint32_t& p = px[(size_t)y * w + x]; p = over(p, dot(c * fade_, c * .10f, 0xcfe4ff)); }
            }
            return;
        }
        float e = r + 1.6f * s, a = .55f + .4f * f.z;
        bool star = r > 3.2f * s; // the nearest ones have six arms
        f.box = cut(f.x - e, f.y - e, f.x + e, f.y + e);
        float cs[3], sn[3];
        if (star) for (int i = 0; i < 3; ++i) cs[i] = cosf(f.turn * .35f + i * 1.0472f), sn[i] = sinf(f.turn * .35f + i * 1.0472f);
        for (int y = f.box.top; y < f.box.bottom; ++y) for (int x = f.box.left; x < f.box.right; ++x) {
            float X = x + .5f - f.x, Y = y + .5f - f.y, d = sqrtf(X * X + Y * Y), c = std::clamp(r + .5f - d, 0.f, 1.f), dark = std::clamp((e - d) / (1.6f * s), 0.f, 1.f) * .16f;
            if (star) {
                float q = 9;
                for (int i = 0; i < 3; ++i) q = std::min(q, std::abs(X * sn[i] - Y * cs[i]));
                c *= std::max(std::clamp(.75f * s + .5f - q, 0.f, 1.f), std::clamp(r * .36f + .5f - d, 0.f, 1.f)), dark *= .8f;
            }
            if (c + dark > .02f) { uint32_t& p = px[(size_t)y * w + x]; p = over(p, dot(c * a, dark)); }
        }
    }
    // ------------------------------------------------------------ on the edge of the dock
    float glint_x = 0, glint = 0; // something sparkles there for a moment
    float upper() const { return top - 14 * s; }
    float lower() const { return top + 4 * s; }
    float most(size_t i) const { // hills and hollows, as the wind would have left them, and flat towards the ends
        float p = i * cell / s, n = (pile.size() - 1) * cell / s, e = std::clamp(std::min(p, n - p) / 34, 0.f, 1.f);
        float hill = 6.1f + 3.1f * sinf(p / 24 + .7f) + 2.1f * sinf(p / 13.7f + 2.4f) + .9f * sinf(p / 6.1f);
        return std::max(2.2f, hill) * s * e * e * (3 - 2 * e);
    }
    RECT heap(float x0, float x1) const { return cut(std::max(left, x0), upper(), std::min(right, x1), lower()); }
    void dock(bool there, float l, float r, float t) {
        l += 12 * s, r -= 12 * s;
        if (there && !rain && r - l > 60 * s && l == left && r == right && t == top) return;
        if (!pile.empty()) { RECT q = heap(left, right); clear(q), todo.push_back(q); }
        pile.clear(), left = right = top = glint = 0;
        if (there && !rain && r - l > 60 * s) left = l, right = r, top = t, cell = 4 * s, pile.assign((size_t)((r - l) / cell) + 1, 0.f);
    }
    float high(float x) const {
        float i = std::clamp((x - left) / cell, 0.f, pile.size() - 1.f);
        size_t a = (size_t)i, b = std::min(a + 1, pile.size() - 1);
        float f = i - a;
        return pile[a] + (pile[b] - pile[a]) * f * f * (3 - 2 * f);
    }
    void heap_draw(RECT q) {
        clear(q);
        for (int x = q.left; x < q.right; ++x) {
            float h_ = high(x + .5f), t = top - h_, p = (x + .5f - left) / s;
            if (h_ < .3f) continue;
            float edge = top + std::min(1.f, h_ / (4 * s)) * s * std::max(0.f, 1.3f + 1.2f * sinf(p / 8.3f + 1) + .8f * sinf(p / 3.9f)); // it hangs over a little
            float lit = std::clamp(.5f + (high(x + .5f + 3 * s) - high(x + .5f - 3 * s)) / (7 * s), 0.f, 1.f); // the light comes from the left
            for (int y = std::max(q.top, (LONG)floorf(t)); y < q.bottom && y < edge + 1; ++y) {
                float c = std::clamp(y + 1 - t, 0.f, 1.f) * std::clamp(edge - y, 0.f, 1.f);
                if (c < .02f) continue;
                float d = std::clamp((y + .5f - t) / (11 * s), 0.f, 1.f), sh = std::clamp(d * .75f + (1 - lit) * .42f * std::min(1.f, .35f + d * 2), 0.f, 1.f);
                if (glint > 0) { float a = x + .5f - glint_x, b = y + .5f - (top - high(glint_x) + 2 * s), k = std::max(0.f, 1 - (std::abs(a) + std::abs(b) + 2 * std::min(std::abs(a), std::abs(b))) / (3.2f * s)); sh *= 1 - k * sinf(std::min(1.f, glint) * 3.1416f); }
                px[(size_t)y * w + x] = dot(c * .97f, 0, (uint32_t)(255 - 58 * sh) << 16 | (uint32_t)(255 - 36 * sh) << 8 | (uint32_t)(255 - 8 * sh));
            }
        }
    }
    bool settle(Flake& f, float was_y) { // true: it lies there now
        if (pile.empty() || f.x <= left || f.x >= right || was_y > top || f.y < top - high(f.x)) return false;
        int at = (int)((f.x - left) / cell), n = (int)pile.size();
        float r = size(f);
        for (int i = -3; i <= 3; ++i) if (at + i >= 0 && at + i < n) { // the fuller a place is the less stays there
            float &q = pile[at + i], m = most(at + i);
            q = std::max(q, std::min(m, q + r * .5f * expf(-i * i * .28f) * std::max(0.f, 1.15f - q / std::max(.1f, m))));
        }
        for (int i = std::max(1, at - 5); i <= std::min(n - 2, at + 5); ++i) pile[i] += ((pile[i - 1] + pile[i + 1]) / 2 - pile[i]) * .12f; // and it slides into a soft shape
        RECT q = heap(left + (at - 9) * cell, left + (at + 10) * cell);
        if (area(q)) heap_draw(q), todo.push_back(q);
        return true;
    }
    void sparkle(float d) {
        if (pile.empty() || rain) return;
        if (glint <= 0) { if (rnd() < d * .22f) if (float x = rnd(left + 20 * s, right - 20 * s); high(x) > 4 * s) glint_x = x, glint = 1; return; }
        glint -= d * 1.5f;
        if (RECT q = heap(glint_x - 5 * s, glint_x + 5 * s); area(q)) heap_draw(q), todo.push_back(q);
    }
    // ------------------------------------------------------------ a step
    void step(float d) {
        vector<RECT> was(v.size());
        bool lies = false;
        for (size_t i = 0; i < v.size(); ++i) if (was[i] = v[i].box; area(was[i])) {
            clear(was[i]);
            if (!pile.empty() && was[i].bottom > upper() && was[i].top < lower()) lies = true;
        }
        if (lies) for (auto& q : was) if (area(q) && q.bottom > upper() && q.top < lower()) if (RECT z = heap((float)q.left, (float)q.right); area(z)) heap_draw(z); // some of the heap went with it
        for (auto& f : v) {
            float y = f.y;
            f.turn += f.spin * d, f.y += speed(f) * d, f.x += drift(f) * d;
            float e = size(f) + 3 * s;
            if (settle(f, y) || f.y - e > h) f.y = -e - rnd(0, h * (rain ? .15f : .06f)), f.x = rnd(-std::max(0.f, wind) * w * .4f, w + std::max(0.f, -wind) * w * .4f), f.z = rnd();
            if (!rain && f.x < -e) f.x += w + 2 * e;
            if (!rain && f.x > w + e) f.x -= w + 2 * e;
        }
        sparkle(d);
        for (size_t i = 0; i < v.size(); ++i) {
            draw(v[i]);
            RECT a = was[i], b = v[i].box, u = both(a, b);
            if (!area(u)) continue;
            if (area(u) > 1.6f * (area(a) + area(b))) { if (area(a)) todo.push_back(a); if (area(b)) todo.push_back(b); }
            else todo.push_back(u);
        }
    }
};
static void merge(vector<RECT>& v) { // neighbours go together: the call costs more than the dots
    std::sort(v.begin(), v.end(), [](const RECT& a, const RECT& b) { return a.top < b.top; });
    for (size_t i = 0; i < v.size(); ++i) for (size_t j = i + 1; j < v.size() && j < i + 24;) {
        RECT u = both(v[i], v[j]);
        if (area(u) <= area(v[i]) + area(v[j]) + 700) v[i] = u, v.erase(v.begin() + j), j = i + 1;
        else ++j;
    }
}

// ================================================================ on a screen
struct Snow {
    HMONITOR mon = nullptr;
    RECT r{};
    HWND h = nullptr;
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    Sky sky;
    ULONGLONG at = 0, looked = 0;
    void look_dock() {
        RECT d;
        bool there = cfg.b("snow.pile", true) && dock_of(mon, &d) && d.top < r.bottom - 8 && d.top > r.top + 200;
        sky.dock(there, (float)(d.left - r.left), (float)(d.right - r.left), (float)(d.top - r.top));
#ifdef BARQ_PROF
        if (float k = cfg.f("test.heap", 0); k > 0 && !sky.pile.empty() && sky.pile[sky.pile.size() / 2] < 1) { // as after a long time
            for (size_t i = 0; i < sky.pile.size(); ++i) sky.pile[i] = sky.most(i) * k;
            RECT q = sky.heap(sky.left, sky.right);
            sky.heap_draw(q), sky.todo.push_back(q);
        }
#endif
    }
    bool open() {
        int w = r.right - r.left, hh = r.bottom - r.top;
        BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), w, -hh, 1, 32, BI_RGB}};
        dc = CreateCompatibleDC(nullptr), bmp = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, (void**)&sky.px, nullptr, 0);
        if (!bmp) return false;
        SelectObject(dc, bmp), sky.w = w, sky.h = hh;
        static ATOM cls = 0;
        if (!cls) {
            WNDCLASSW c{};
            c.lpfnWndProc = proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqSnow";
            cls = RegisterClassW(&c);
        }
        h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"BarqSnow", L"", WS_POPUP, r.left, r.top, w, hh, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!h) return false;
        SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)this);
        out(nullptr), ShowWindow(h, SW_SHOWNOACTIVATE);
        return true;
    }
    void out(const RECT* part) {
        POINT to{r.left, r.top}, from{};
        SIZE z{sky.w, sky.h};
        BLENDFUNCTION b{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UPDATELAYEREDWINDOWINFO u{sizeof u, nullptr, &to, &z, dc, &from, 0, &b, ULW_ALPHA, part};
        UpdateLayeredWindowIndirect(h, &u);
    }
    void step(ULONGLONG now) {
        PROF("snow");
        if (now - looked > 700) looked = now, look_dock();
        { PROF("snow paint"); sky.step(at ? std::min(.15f, (now - at) / 1000.f) : .05f); }
        at = now, merge(sky.todo), GdiFlush();
        { PROF("snow out"); for (auto& q : sky.todo) out(&q); }
        sky.todo.clear();
    }
    ~Snow() { if (h) SetWindowLongPtrW(h, GWLP_USERDATA, 0), DestroyWindow(h); if (dc) DeleteDC(dc); if (bmp) DeleteObject(bmp); }
    static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
        if (m == WM_NCHITTEST) return HTTRANSPARENT;
#ifdef BARQ_PROF
        if (auto* q = (Snow*)GetWindowLongPtrW(h, GWLP_USERDATA); q && m == WM_APP + 77) { // for tests: what is in the air now
            BITMAPFILEHEADER f{0x4d42, (DWORD)(54 + (size_t)q->sky.w * q->sky.h * 4), 0, 0, 54};
            BITMAPINFOHEADER i{40, q->sky.w, -q->sky.h, 1, 32};
            write_file(data_dir() + fmt(L"\\s%lld.bmp", (long long)h), string((char*)&f, 14) + string((char*)&i, 40) + string((char*)q->sky.px, (size_t)q->sky.w * q->sky.h * 4));
            return 1;
        }
#endif
        return DefWindowProcW(h, m, w, l);
    }
};
static vector<std::unique_ptr<Snow>> snows;
static wstring kind;    // "snow:2", "rain:1" or nothing
static ULONGLONG next_at = ~0ull;
static vector<HMONITOR> boards_now() { // where a screen shows itself as a board
    vector<HMONITOR> v;
    for (HWND h = nullptr; (h = FindWindowExW(nullptr, h, L"BarqSurface", L"Barq board"));) if (IsWindowVisible(h)) v.push_back(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST));
    std::sort(v.begin(), v.end());
    return v;
}
static vector<HMONITOR> boarded;

wstring snow_kind() { // what falls now, as the settings say
    if (!cfg.b("snow.on", false)) return L"";
    wstring w = cfg.s("snow.what", L"snow");
    return w == L"auto" ? cfg.s("snow.now") : w + fmt(L":%d", std::clamp((int)cfg.f("snow.much", 2), 1, 3));
}
void snow_build() {
    kind = snow_kind();
    vector<HMONITOR> ms = kind.empty() ? vector<HMONITOR>{} : screens_all();
    wstring where = cfg.s("snow.screen", L"main");
    if (where == L"main" && ms.size() > 1) ms.resize(1);
    if (where == L"side" && ms.size() > 1) ms.erase(ms.begin());
    if (where == L"board") boarded = boards_now(), std::erase_if(ms, [](HMONITOR m) { return std::find(boarded.begin(), boarded.end(), m) == boarded.end(); });
    std::erase_if(snows, [&](auto& q) { // what is right already goes on falling
        MONITORINFO mi{sizeof mi};
        return std::find(ms.begin(), ms.end(), q->mon) == ms.end() || !GetMonitorInfoW(q->mon, &mi) || !EqualRect(&mi.rcMonitor, &q->r);
    });
    bool rain = kind.rfind(L"rain", 0) == 0;
    int much = kind.empty() ? 1 : std::clamp(kind.back() - L'0', 1, 3);
    for (HMONITOR m : ms) {
        auto i = std::find_if(snows.begin(), snows.end(), [&](auto& q) { return q->mon == m; });
        if (i == snows.end()) {
            auto q = std::make_unique<Snow>();
            MONITORINFO mi{sizeof mi};
            GetMonitorInfoW(m, &mi), q->mon = m, q->r = mi.rcMonitor, q->sky.s = dpi_of(m), q->sky.rain = rain;
            if (!q->open()) continue;
            snows.push_back(std::move(q)), i = snows.end() - 1;
        }
        Sky& k = (*i)->sky;
        int n = (int)((rain ? 34 : 24) * (much == 1 ? 1.f : much == 2 ? 2.f : rain ? 2.7f : 3.6f) * k.w * k.h / (1920 * 1080 * k.s * k.s));
        k.wind = std::clamp(cfg.f("snow.wind", .15f), -1.f, 1.f);
        if (k.rain != rain || k.v.size() != (size_t)n) for (auto& f : k.v) if (area(f.box)) k.clear(f.box), k.todo.push_back(f.box);
        if (k.rain != rain) k.dock(false, 0, 0, 0);
        if (k.rain != rain || k.v.size() != (size_t)n) k.rain = rain, k.start(n);
        (*i)->looked = 0;
    }
    next_at = snows.empty() ? ~0ull : 0;
}
void snow_slow(bool rest) { // once a second: is it wanted, and does anybody look?
    if (kind.empty() && snows.empty()) return;
    SYSTEM_POWER_STATUS p{};
    rest = rest || (cfg.b("snow.bat", true) && GetSystemPowerStatus(&p) && p.ACLineStatus == 0);
    if (rest && !snows.empty()) { snows.clear(), next_at = ~0ull; return; } // nothing is kept meanwhile
    if (!rest && (cfg.s("snow.screen", L"main") == L"board" ? boards_now() != boarded || (snows.empty() && !boarded.empty()) : snows.empty())) snow_build();
    for (auto& q : snows) {
        bool gone = full_screen(q->mon), seen = IsWindowVisible(q->h);
        if (gone == seen) ShowWindow(q->h, gone ? SW_HIDE : SW_SHOWNOACTIVATE);
        if (!gone) SetWindowPos(q->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), next_at = std::min(next_at, GetTickCount64());
    }
}
ULONGLONG snow_run(ULONGLONG now) { // returns when it wants to go on
    if (now < next_at) return next_at;
    bool any = false;
    for (auto& q : snows) if (IsWindowVisible(q->h)) q->step(now), any = true;
    return next_at = any ? now + (kind.rfind(L"rain", 0) == 0 ? 50 : 66) : ~0ull;
}
void snow_end() { snows.clear(); }

bool selftest_snow() {
    bool ok = true;
    for (int rain = 0; rain < 2; ++rain) for (float wind : {0.f, .8f, -1.f}) {
        Sky k;
        vector<uint32_t> px(640 * 400);
        k.w = 640, k.h = 400, k.px = px.data(), k.wind = wind, k.rain = rain != 0, k.start(40);
        for (auto& f : k.v) f.y += 200;
        k.dock(true, 100, 540, 330);
        vector<uint32_t> screen(640 * 400); // what Windows would show: only what was handed over
        int most = 0;
        for (int i = 0; i < 900; ++i) {
            k.step(.066f), merge(k.todo);
            if (i % 60 == 0) most = std::max(most, (int)std::count_if(px.begin(), px.end(), [](uint32_t p) { return p >> 24; }));
            for (auto& q : k.todo) for (int y = q.top; y < q.bottom; ++y) for (int x = q.left; x < q.right; ++x) screen[y * 640 + x] = px[y * 640 + x];
            k.todo.clear();
        }
        ok &= screen == px && most > 60;
        ok &= rain ? k.pile.empty() : *std::max_element(k.pile.begin(), k.pile.end()) > 3 && *std::max_element(k.pile.begin(), k.pile.end()) < 14;
        for (auto& f : k.v) if (area(f.box)) k.clear(f.box);
        k.dock(false, 0, 0, 0);
        ok &= std::all_of(px.begin(), px.end(), [](uint32_t p) { return !p; }); // nothing is left behind
    }
    return ok;
}
