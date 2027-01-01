// A screenshot longer than the screen: Barq turns the wheel over the chosen part, looks until it stands still, and lays the
// pictures together where they fit. What stays in place while the rest moves (a header, a bar below) is there only once.
// It ends where the page ends, with Esc, or as soon as somebody moves the mouse.
#include "core.h"
#include <atomic>

namespace {
constexpr int PARTS = 8;
struct Shot { int w = 0, h = 0; vector<uint32_t> px; vector<uint64_t> part; vector<bool> flat; }; // of each row eight parts; flat: one colour, which fits everywhere
struct Roll { // the long picture while it grows
    int w = 0;
    size_t most = 0;
    vector<uint32_t> out;
    Shot last;
    int foot = 0;                          // so many rows of the last one are not in it yet
    bool first = true;
    int rows() const { return w ? (int)(out.size() / w) : 0; }
};
}
static void measure(Shot& s, int edge) { // edge: the bar at the side moves differently
    int w = std::max(PARTS, s.w - edge);
    s.part.assign((size_t)s.h * PARTS, 0), s.flat.assign((size_t)s.h * PARTS, true);
    for (int y = 0; y < s.h; ++y) for (int p = 0; p < PARTS; ++p) {
        const uint32_t* r = s.px.data() + (size_t)y * s.w;
        int a = w * p / PARTS, b = w * (p + 1) / PARTS;
        uint64_t q = 1469598103934665603ull;
        bool one = true;
        for (int x = a; x < b; ++x) { uint32_t c = r[x] & 0xffffff; q = (q ^ c) * 1099511628211ull, one &= c == (r[a] & 0xffffff); }
        s.part[(size_t)y * PARTS + p] = q, s.flat[(size_t)y * PARTS + p] = one;
    }
}
static float same(const Shot& a, const Shot& b) { // how much of the two is the same at the same place
    size_t n = 0;
    for (size_t i = 0; i < a.part.size(); ++i) n += a.part[i] == b.part[i];
    return a.part.empty() ? 0 : (float)n / a.part.size();
}
static bool row_same(const Shot& a, const Shot& b, int y) { for (int p = 0; p < PARTS; ++p) if (a.part[(size_t)y * PARTS + p] != b.part[(size_t)y * PARTS + p]) return false; return true; }
static int fits(const Shot& a, const Shot& b, int guess, int& foot) { // how far b is further down than a; 0: it is the same, -1: they do not go together
    int h = a.h, head = 0;
    foot = 0;
    while (head < h && row_same(a, b, head)) ++head;
    if (head == h) return 0;
    while (foot < h - head && row_same(a, b, h - 1 - foot)) ++foot;
    int best = -1, best_off = 1 << 30, weak = -1, weak_off = 1 << 30, weak_all = 0;
    float top = .6f;
    const int room = h - foot;
    for (int d = 1; d < room - head - 8; ++d) {
        int all = 0, good = 0, plain = 0, off = 0;
        for (int y = head; y + d < room; ++y) for (int p = 0; p < PARTS; ++p) {
            size_t i = (size_t)(y + d) * PARTS + p, j = (size_t)y * PARTS + p;
            bool eq = a.part[i] == b.part[j];
            if (a.flat[i] && b.flat[j]) { ++plain, off += !eq; continue; }
            ++all, good += eq;
        }
        if (all < 24) { // nothing but empty paper: only believed where the wheel says so as well
            int o = std::abs(d - guess);
            if (!guess || off * 20 > plain || good < all || (all < 3 ? o > 0 : o > guess / 2)) continue;
            if (all > weak_all || (all == weak_all && o < weak_off)) weak = d, weak_off = o, weak_all = all;
            continue;
        }
        float f = (float)good / all - (float)off / (all + plain);
        int o = guess ? std::abs(d - guess) : d;
        if (f > top + .002f || (f > top - .002f && best > 0 && o < best_off)) top = std::max(f, top), best = d, best_off = o;
    }
    if (best < 0) best = weak;
    if (best < 0 && same(a, b) > .93f) return 0; // only a small thing moves on a page that stands still
    return best;
}
static int add(Roll& r, Shot&& b, int guess) { // returns what fits() says
    if (r.first) { r.w = b.w, r.out = b.px, r.last = std::move(b), r.first = false; return 1; }
    int foot = 0, d = fits(r.last, b, guess, foot);
    if (d <= 0) return d;
    size_t have = (size_t)std::max(0, r.rows() - std::max(0, foot - r.foot)); // a bar that is there only now was taken for a part of the page
    r.out.resize(have * r.w);
    int from = std::max(0, b.h - std::max(foot, r.foot) - d), to = b.h - foot;
    if (to > from && r.out.size() + (size_t)(to - from) * r.w <= r.most) r.out.insert(r.out.end(), b.px.begin() + (size_t)from * b.w, b.px.begin() + (size_t)to * b.w);
    else return r.last = std::move(b), r.foot = foot, -2; // it is long enough
    return r.last = std::move(b), r.foot = foot, d;
}
static void close_(Roll& r) { // what stays below comes at the very end
    if (r.foot > 0) r.out.insert(r.out.end(), r.last.px.end() - (size_t)r.foot * r.w, r.last.px.end());
    r.foot = 0;
}

// ================================================================ taking it
namespace {
struct Job { RECT r{}; HWND on = nullptr; std::atomic<bool> stop{false}, drop{false}; std::atomic<int> high{0}; bool moved = false; };
struct TallBar : Surface {
    static constexpr float BW = 360, BH = 46, E = 14;
    TallBar() { rtl = ar, through = true; }
    void closed() override { dead = true; }
    void paint() override;
};
}
static std::shared_ptr<Job> job;
static TallBar* strip = nullptr;
void TallBar::paint() {
    Rc r{E, E, BW, BH};
    shadow(r, 16 * th.radius, E, .16f), glass(r, 16 * th.radius, .8f);
    fill({r.x + 18, r.cy() - 6, 12, 12}, 6, rgb(0xe5484d));
    text(job ? fmt(T(L"%d high  ·  move the mouse or press Esc to end", L"الطول %d  ·  حرّك الماوس أو Esc لما يكفي"), job->high.load()) : L"", {r.x + 42, r.y, r.w - 54, r.h - 1}, 13.5f, th.text, LEFT, 600);
}
static bool grab(const Job& j, Shot& s) {
    s.w = j.r.right - j.r.left, s.h = j.r.bottom - j.r.top;
    s.px.assign((size_t)s.w * s.h, 0);
    HDC sc = GetDC(nullptr), dc = CreateCompatibleDC(sc);
    BITMAPINFO i{{sizeof(BITMAPINFOHEADER), s.w, -s.h, 1, 32, BI_RGB}};
    void* p = nullptr;
    HBITMAP b = CreateDIBSection(sc, &i, DIB_RGB_COLORS, &p, nullptr, 0);
    bool ok = b != nullptr;
    if (b) {
        HGDIOBJ old = SelectObject(dc, b);
#ifdef BARQ_PROF
        if (j.on) PrintWindow(j.on, dc, PW_CLIENTONLY | 2); // a test on a desktop nobody sees
        else
#endif
        ok = BitBlt(dc, 0, 0, s.w, s.h, sc, j.r.left, j.r.top, SRCCOPY);
        GdiFlush();
        if (ok) memcpy(s.px.data(), p, s.px.size() * 4);
        SelectObject(dc, old), DeleteObject(b);
    }
    DeleteDC(dc), ReleaseDC(nullptr, sc);
    for (auto& x : s.px) x |= 0xff000000;
    measure(s, std::min(28, s.w / 8));
    return ok;
}
static void turn(const Job& j, int n) { // the wheel, so many notches down
    for (int i = 0; i < n; ++i) {
#ifdef BARQ_PROF
        if (j.on) { SendMessageW(j.on, WM_MOUSEWHEEL, MAKEWPARAM(0, (WORD)(short)-WHEEL_DELTA), 0); continue; }
#endif
        INPUT q{INPUT_MOUSE};
        q.mi.dwFlags = MOUSEEVENTF_WHEEL, q.mi.mouseData = (DWORD)-WHEEL_DELTA;
        SendInput(1, &q, sizeof q), Sleep(12);
    }
    (void)j;
}
static bool still(const Job& j, Shot& s, const std::function<bool()>& go) { // waits until nothing moves any more
    Sleep(110);
    Shot a;
    if (!grab(j, a)) return false;
    for (ULONGLONG t = GetTickCount64(); GetTickCount64() - t < 1500 && go();) {
        Sleep(70);
        Shot b;
        if (!grab(j, b)) return false;
        bool same_ = same(a, b) > .985f;
        a = std::move(b);
        if (same_) break;
    }
    s = std::move(a);
    return true;
}
static bool take(const std::shared_ptr<Job>& j, Roll& r) {
    POINT c{(j->r.left + j->r.right) / 2, (j->r.top + j->r.bottom) / 2}, was{};
    GetCursorPos(&was);
    if (!j->on) SetCursorPos(c.x, c.y), Sleep(60), GetCursorPos(&c);
    auto go = [&] {
        POINT p{};
        if (!j->on && (GetAsyncKeyState(VK_ESCAPE) & 0x8000)) j->stop = true;
        if (!j->on && GetCursorPos(&p) && std::abs(p.x - c.x) + std::abs(p.y - c.y) > 12) j->stop = j->moved = true;
        return !j->stop;
    };
    Shot s;
    r.most = 30000000;                     // dots; the picture stays below 30000 rows as well
    bool ok = still(*j, s, go) && add(r, std::move(s), 0) > 0;
    int h = j->r.bottom - j->r.top, step = 1, one = 0, bad = 0, same_ = 0;
    j->high = r.rows();
    while (ok && go() && r.rows() < 30000) {
        turn(*j, step);
        if (!still(*j, s, go)) { ok = false; break; }
        int d = add(r, std::move(s), one * step);
        if (d == -2) break;
        if (d == 0) { if (++same_ >= 2) break; Sleep(250); continue; } // maybe more of it is still on the way
        if (d < 0) { if (++bad >= 2) break; Sleep(300); step = 1; continue; }
        bad = same_ = 0, one = std::max(1, d / step), j->high = r.rows();
        step = std::clamp((int)(h * .55f / one), 1, 12);
    }
    close_(r);
    if (!j->on && !j->moved) SetCursorPos(was.x, was.y);
    return ok && r.rows() > 0;
}
static void done(const std::shared_ptr<Job>& j, bool ok, const wstring& f, int w, int h, bool copied) {
    if (job == j) job = nullptr;
    KillTimer(host, 480);
    if (strip) strip->hide(true), strip = nullptr;
    if (!ok) return note_say({L"", 0xE783, T(L"The long screenshot could not be saved", L"ما قدرت أحفظ اللقطة الطويلة"), shot_dir(), {0, 0, 0, 0}, true}, 4000);
    bool grew = h > j->r.bottom - j->r.top + 4;
    wstring sub = L"\u200E" + fmt(L"%d x %d", w, h) + L"\u200E" + (copied ? T(L"  ·  copied as well", L"  ·  وانتسخت كمان") : L"");
    if (!grew) sub = T(L"This part does not move with the wheel, so it is an ordinary one", L"هالجزء ما بيتحرك مع العجلة، فطلعت لقطة عادية");
    note_ask({L"", 0xE722, grew ? T(L"The long screenshot is ready", L"اللقطة الطويلة جاهزة") : T(L"It did not get longer", L"ما طلعت أطول"), sub}, 12000,
        {{T(L"Open", L"افتحها"), [f] { note_drop(), run(f); }, true}, {T(L"Folder", L"المجلد"), [f] { note_drop(), run(L"explorer.exe", L"/select,\"" + f + L"\""); }}}, [f] { note_drop(), run(f); });
}
static void begin(RECT r, HWND on) {
    if (job || r.right - r.left < 60 || r.bottom - r.top < 120) return;
    job = std::make_shared<Job>(), job->r = r, job->on = on;
    RECT in = r;
    HMONITOR m = MonitorFromRect(&in, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    RECT& q = mi.rcMonitor;
    strip = new TallBar, strip->create(true), strip->mon = m, strip->s = dpi_of(m);
    int bw = (int)((TallBar::BW + 2 * TallBar::E) * strip->s), bh = (int)((TallBar::BH + 2 * TallBar::E) * strip->s), y = r.bottom + bh <= q.bottom ? r.bottom : r.top - bh >= q.top ? r.top - bh : q.bottom - bh;
    strip->place(std::clamp((int)(r.left + r.right - bw) / 2, (int)q.left, std::max((int)q.left, (int)q.right - bw)), y, bw, bh);
    SetWindowDisplayAffinity(strip->h, 0x11); // it is not on the picture
    strip->show(true);
    SetTimer(host, 480, 200, [](HWND, UINT, UINT_PTR, DWORD) { if (strip) strip->touch(); });
    bg([j = job] {
        Roll roll;
        bool ok = take(j, roll);
        int w = roll.w, h = roll.rows();
        string png;
        wstring f;
        if (ok && !j->drop) {
            roll.last = {};
            png = png_bytes(roll.out, w, h), f = shot_name(L".png");
            SHCreateDirectoryExW(nullptr, shot_dir().c_str(), nullptr);
            ok = !png.empty() && write_file(f, png);
        }
        ui([=, px = std::move(roll.out)] {
            if (j->drop) { if (job == j) job = nullptr; return; }
            bool copied = ok && px.size() < 24000000 && !j->on && picture_copy(px, w, h, png);
            done(j, ok, f, w, h, copied);
        });
    });
}
void tall_open() {
    if (job) { job->stop = true; return; }
    if (play.on) return note_say({L"", 0xE7FC, T(L"Not while a game is open", L"مش وقت اللعب"), L"", {0, 0, 0, 0}, true}, 2500);
    shot_pick(T(L"Drag over the part that scrolls, without what stands around it  ·  Esc to cancel", L"اسحب فوق الجزء اللي بينزل بالعجلة، بدون اللي حواليه  ·  Esc للإلغاء"), [](RECT r) { begin(r, nullptr); });
}
void tall_end() { if (job) job->drop = job->stop = true; }

bool selftest_tall() {
    const int W = 200, H = 260, LONG = 1500, HEAD = 24, FOOT = 18;
    vector<uint32_t> page((size_t)W * LONG, 0xffffffff);
    unsigned seed = 7;
    auto rnd = [&] { return seed = seed * 1664525u + 1013904223u, seed >> 8; };
    for (int y = 0; y < LONG; ++y) if (y % 23 < 12 && !(y > 700 && y < 790)) for (int x = 10; x < W - 30; ++x) if (rnd() % 3 == 0) page[(size_t)y * W + x] = 0xff000000 | rnd(); // lines of text, and a gap
    int tick = 0;
    auto see = [&](int top) {
        Shot s;
        s.w = W, s.h = H, s.px.assign((size_t)W * H, 0);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            uint32_t c = y < HEAD ? 0xff203040 + (x * y) % 90 : y >= H - FOOT ? 0xff604020 + (x * 7 + y) % 50 : page[(size_t)(top + y - HEAD) * W + x];
            if (x >= W - 12 && y >= HEAD && y < H - FOOT) c = (y - HEAD) * LONG / (H - HEAD - FOOT) >= top ? 0xff888888 : 0xffdddddd; // the bar at the side
            s.px[(size_t)y * W + x] = c;
        }
        ++tick;
        measure(s, 25);
        return s;
    };
    Roll r;
    r.most = 1 << 30;
    bool ok = add(r, see(0), 0) > 0;
    const int seen = H - HEAD - FOOT, end = LONG - seen;
    int at = 0;
    for (int d : {40, 120, 120, 120, 77, 120, 120, 120, 120, 120, 120, 120, 120}) {
        int to = std::min(end, at + d), got = add(r, see(to), 120);
        ok &= got == to - at, at = to;
    }
    ok &= at == end && add(r, see(at), 120) == 0;
    close_(r);
    ok &= r.rows() == LONG + HEAD + FOOT;
    int wrong = 0;
    for (int y = 0; y < LONG && ok; ++y) for (int x = 0; x < W - 12; ++x) wrong += r.out[(size_t)(y + HEAD) * W + x] != page[(size_t)y * W + x];
    ok &= !wrong;
    Shot other = see(0);
    for (auto& c : other.px) c = 0xff000000 | rnd();
    measure(other, 25);
    int f = 0;
    return ok && fits(see(0), other, 0, f) < 0;
}
#ifdef BARQ_PROF
void test_tall(int l) { // l: a window of a test, which is scrolled and looked at from inside
    HWND h = (HWND)(INT_PTR)l;
    RECT r{};
    if (IsWindow(h) && GetClientRect(h, &r)) begin(r, h);
}
#endif
