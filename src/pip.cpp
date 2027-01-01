// Any window as a small live picture that stays above the others. Windows itself (DWM) keeps the picture fresh, as in Alt+Tab:
// Barq paints nothing while it runs. Drag moves it, the wheel sizes it, Ctrl and the wheel make it see-through, a click goes back.
#include "core.h"

static constexpr size_t MOST = 4;
static constexpr float HEAD = 30;
static constexpr int HK_PIP = 440;
static bool key_free_ = true;

static RECT screen_of(HMONITOR m) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi); return mi.rcMonitor; }
static RECT inside(RECT r, const RECT& m) { // stays on its screen as a whole
    int w = r.right - r.left, h = r.bottom - r.top;
    int x = std::clamp((int)r.left, (int)m.left, std::max((int)m.left, (int)m.right - w)), y = std::clamp((int)r.top, (int)m.top, std::max((int)m.top, (int)m.bottom - h));
    return {x, y, x + w, y + h};
}
static int wide_ok(double want, double shape, const RECT& m, float s) { // never larger than most of the screen, never lost; shape: width by height
    double most = std::min<double>((m.right - m.left) * .9, (m.bottom - m.top) * .9 * shape), least = std::min(most, std::max(120. * s, 70. * s * shape));
    return (int)std::lround(std::clamp(want, least, most));
}

// ---------------------------------------------------------------- browsers that stop when they are covered
// Chrome, Edge and all that is built like them stop painting as soon as nothing of their window can be seen, and the small picture
// would stand still. So while there is one, a covered window is moved until a single line of it looks out under the bar, where
// no other window stands. It gets its place back when it is seen again. Nothing in the browser itself is changed.
namespace { struct Lift { HWND h; WINDOWPLACEMENT was; RECT at; bool big; ULONGLONG when; }; }
static vector<Lift> lifts;
static RECT frame_of(HWND h) { RECT r{}; if (FAILED(DwmGetWindowAttribute(h, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r))) GetWindowRect(h, &r); return r; }
static bool covers(HWND a) { // as the browsers see it: a window one can see through hides nothing
    if (!IsWindowVisible(a) || IsIconic(a)) return false;
    LONG ex = GetWindowLongW(a, GWL_EXSTYLE);
    if (ex & WS_EX_TRANSPARENT) return false;
    BYTE alpha = 255;
    DWORD f = 0, cloaked = 0;
    if (ex & WS_EX_LAYERED && (!GetLayeredWindowAttributes(a, nullptr, &alpha, &f) || (f & LWA_ALPHA && alpha < 255) || f & LWA_COLORKEY)) return false;
    return !(SUCCEEDED(DwmGetWindowAttribute(a, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) && cloaked);
}
static bool seen(HWND h, const RECT& r) { // is any of this part of the window to be seen?
    HRGN left = CreateRectRgn(0, 0, 0, 0), one = CreateRectRgn(0, 0, 0, 0);
    for (HMONITOR m : screens_all()) if (RECT s = screen_of(m), c; IntersectRect(&c, &s, &r)) SetRectRgn(one, c.left, c.top, c.right, c.bottom), CombineRgn(left, left, one, RGN_OR);
    RECT b;
    bool any = GetRgnBox(left, &b) != NULLREGION;
    int n = 0;
    for (HWND a = GetWindow(h, GW_HWNDPREV); a && any && ++n < 600; a = GetWindow(a, GW_HWNDPREV)) {
        if (!covers(a)) continue;
        RECT f = frame_of(a);
        SetRectRgn(one, f.left, f.top, f.right, f.bottom);
        any = CombineRgn(left, left, one, RGN_DIFF) != NULLREGION;
    }
    DeleteObject(left), DeleteObject(one);
    return any;
}
static bool sleeps_covered(HWND h) { wchar_t c[32]{}; GetClassNameW(h, c, 32); return !wcscmp(c, L"Chrome_WidgetWin_1"); }
static void lift_back(const Lift& l) { // as it was
    WINDOWPLACEMENT p = l.was;
    p.flags = WPF_ASYNCWINDOWPLACEMENT | (l.big ? WPF_RESTORETOMAXIMIZED : 0);
    p.showCmd = IsIconic(l.h) ? SW_SHOWMINNOACTIVE : l.big ? SW_SHOWMAXIMIZED : SW_SHOWNOACTIVATE;
    SetWindowPlacement(l.h, &p);
}
static void lift_look(const vector<HWND>& of) { // of: what there are small pictures of
    std::erase_if(lifts, [&](Lift& l) {
        if (!IsWindow(l.h)) return true;
        if (GetTickCount64() - l.when < 1500 && GetForegroundWindow() != l.h) return false; // it is on its way
        if (IsIconic(l.h)) return lift_back(l), true;
        RECT r, w = frame_of(l.h); // without the edges that nobody sees, or they would be seen on the next screen
        GetWindowRect(l.h, &r);
        if (!EqualRect(&r, &l.at)) return std::abs(r.left - l.at.left) + std::abs(r.top - l.at.top) + std::abs(r.right - l.at.right) + std::abs(r.bottom - l.at.bottom) > 40; // somebody moved it: it is theirs again
        InflateRect(&w, -3, -3); // all but the line that looks out, and an edge that reaches over to the next screen
        HWND f = GetForegroundWindow();
        bool back = f == l.h || seen(l.h, w);
        if (!back && !l.big && std::find(of.begin(), of.end(), l.h) == of.end()) back = true; // no small picture any more. One that fills the screen would come to the front: it waits
        if (back) lift_back(l);
        return back;
    });
    if (!cfg.b("pip.awake", true)) return;
    for (HWND h : of) {
        if (!sleeps_covered(h) || IsIconic(h) || !IsWindowVisible(h) || std::any_of(lifts.begin(), lifts.end(), [&](auto& l) { return l.h == h; })) continue;
        RECT f = frame_of(h), w{};
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &mi);
        const RECT &m = mi.rcMonitor, &k = mi.rcWork;
        if (k.top - m.top < 8 || (f.left <= m.left && f.top <= m.top && f.right >= m.right && f.bottom >= m.bottom) || seen(h, f)) continue; // no bar there, or it fills the screen by itself
        RECT line{std::max(f.left, k.left), k.top - 1, std::min(f.right, k.right), k.top};
        if (line.right - line.left < 20 || !seen(h, line)) continue; // a game covers that as well
        Lift l{h, {sizeof(WINDOWPLACEMENT)}, {}, IsZoomed(h) != 0, GetTickCount64()};
        if (!GetWindowPlacement(h, &l.was)) continue;
        GetWindowRect(h, &w);
        int b = l.big ? GetSystemMetricsForDpi(SM_CXSIZEFRAME, GetDpiForWindow(h)) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, GetDpiForWindow(h)) - 1 : 0;
        l.at = l.big ? RECT{k.left - b, k.top - 1, k.right + b, k.bottom + b - 1} : RECT{w.left, w.top + k.top - 1 - f.top, w.right, w.bottom + k.top - 1 - f.top};
        HWND before = GetWindow(h, GW_HWNDPREV);
        if (l.big) ShowWindowAsync(h, SW_SHOWNOACTIVATE);
        SetWindowPos(h, before, l.at.left, l.at.top, l.at.right - l.at.left, l.at.bottom - l.at.top, SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | (before ? 0 : SWP_NOZORDER));
        lifts.push_back(l);
        SetTimer(host, 461, 250, [](HWND t, UINT, UINT_PTR i, DWORD) { KillTimer(t, i), NotifyWinEvent(EVENT_OBJECT_SHOW, t, OBJID_WINDOW, CHILDID_SELF); }); // the browser looks again when something happens
    }
}
static void lift_end() { // the last moment: nothing may come to the front
    for (auto& l : lifts) if (IsWindow(l.h)) { if (!l.big) lift_back(l); else SetWindowPos(l.h, nullptr, l.at.left, l.at.top + 1, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS); }
    lifts.clear();
}

namespace {
struct Pip : Surface {
    HWND of = nullptr;
    HTHUMBNAIL pic = nullptr;
    wstring name, path;
    double shape = 16 / 9.;
    float see = 1;
    bool moved = false, away = false;
    POINT grab{};
    void closed() override;
    int head() const { return (int)std::lround(HEAD * s); }
    bool look() { // the shape of the window, where it is not minimised. True: another one
        RECT c{};
        if (IsIconic(of) || !GetClientRect(of, &c) || c.right < 8 || c.bottom < 8) return false;
        double n = std::clamp((double)c.right / c.bottom, .2, 6.);
        return std::abs(n - shape) > .004 ? shape = n, true : false;
    }
    void put_(int x, int y, double w) { // x, y: of the picture itself; its head stands above
        RECT m = screen_of(mon);
        int wi = wide_ok(w, shape, m, s), hi = std::max(1, (int)std::lround(wi / shape));
        RECT r = inside({x, y, x + wi, y + hi}, m);
        place(r.left, r.top - head(), wi, hi + head()), fit();
    }
    void fit() {
        if (!pic) return;
        DWM_THUMBNAIL_PROPERTIES p{DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY};
        p.fVisible = TRUE, p.opacity = (BYTE)(255 * see), p.fSourceClientAreaOnly = TRUE, p.rcDestination = {1, head() + 1, pw - 1, ph - 1};
        DwmUpdateThumbnailProperties(pic, &p), touch();
    }
    void keep() { cfg.keep("pip.at", fmt(L"%d,%d,%d", px, py + head(), pw)); }
    void take() { SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
    void size_(int d, POINT at) { // the place under the mouse stays under it
        double y0 = py + head(), hi = ph - head(), fx = (at.x - px) / (double)std::max(1, pw), fy = (at.y - y0) / std::max(1., hi);
        if (fx < 0 || fx > 1 || fy < 0 || fy > 1) fx = fy = .5;
        int w = wide_ok(pw * std::pow(1.1, d), shape, screen_of(mon), s);
        put_((int)(px + fx * (pw - w)), (int)(y0 + fy * (hi - w / shape)), w), keep();
    }
    void pale(float v) { see = std::clamp(v, .2f, 1.f), fit(); }
    void back() {
        HWND w = of;
        hide(false);
        if (!IsWindow(w)) return;
        if (auto l = std::find_if(lifts.begin(), lifts.end(), [&](auto& x) { return x.h == w; }); l != lifts.end()) lift_back(*l), lifts.erase(l);
        activate(w);
    }
    void menu(POINT p);
    LRESULT message(UINT m, WPARAM w, LPARAM l, bool& done) override {
        if (m != WM_MOUSEWHEEL) return 0;
        int d = GET_WHEEL_DELTA_WPARAM(w) > 0 ? 1 : -1;
        if (LOWORD(w) & MK_CONTROL) pale(see + d * .1f); else size_(d, {GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        return done = true, 0;
    }
    void paint() override {
        Rc b{0, HEAD, W(), H() - HEAD};
        b.y = head() / s, b.h = H() - b.y;
        fill(b, 0, rgb(0x15161a, see)), stroke(b.in(.5f), 0, rgb(0xffffff, .25f * see), 1);
        if (auto* p = icon(path)) img(p, {b.cx() - 18, b.cy() - 30, 36, 36}, 0, see); // under the picture: seen only where Windows has none
        text(T(L"Minimised windows stand still", L"النافذة المصغّرة صورتها بتوقف"), {b.x + 8, b.cy() + 12, b.w - 16, 22}, 12, rgb(0xffffff, .7f * see), CENTER);
        hit(id("pipbody"), b, [this](const Ev& e) {
            if (e.kind == RCLICK) return menu(e.screen);
            POINT q = mouse_of(*this);
            if (e.kind == DOWN) grab = {q.x - px, q.y - py}, moved = false;
            if (e.kind == DRAG) {
                int x = q.x - grab.x, y = q.y - grab.y;
                if (!moved && std::abs(x - px) + std::abs(y - py) < 5) return;
                moved = true;
                if (HMONITOR m = MonitorFromPoint(q, MONITOR_DEFAULTTONEAREST); m != mon) mon = m;
                put_(x, y + head(), pw);
            }
            if (e.kind != UP) return;
            if (!moved) return ui([this, w = of] { for (auto* x : surfaces) if (x == this && !dead && of == w) return back(); });
            if (float k = dpi_of(mon); k != s) { double w = pw / s * k; int y = py + head(); s = k, put_(px, y, w); }
            keep();
        }, DOWN | DRAG | UP | RCLICK);
        float o = to(id("pipover"), hot ? 1.f : 0.f, 24);
        if (o < .02f) return;
        Rc t{0, 0, W(), b.y};
        fill({t.x, t.y, t.w, t.h + 8}, 9 * th.radius, rgb(0x101014, .92f * o)), fill({0, t.h, W(), 8}, 0, rgb(0x15161a, see * o));
        hit(id("piphead"), t, nullptr);
        auto knob = [&](uint64_t k, float x, wchar_t g, std::function<void()> f, const wstring& tip) {
            Rc c{x, 3, 24, 24};
            fill(c, 8, rgb(0xffffff, .18f * hov(k) * o)), glyph(g, c, 11, rgb(0xffffff, o)), hit(k, c, [f](const Ev&) { f(); }, CLICK, tip);
        };
        text(name, {t.x + 10, t.y, std::max(0.f, t.w - 72), t.h - 1}, 12.5f, rgb(0xffffff, o), LEFT, 600);
        knob(id("pipgo"), t.r() - 56, 0xE8A7, [this] { back(); }, T(L"Back to the window, or a click on the picture", L"ارجع للنافذة، أو كبسة على الصورة"));
        knob(id("pipx"), t.r() - 29, 0xE711, [this] { hide(false); }, T(L"Close only the picture", L"سكّر الصورة بس"));
    }
};
}
static vector<Pip*> all;
void Pip::closed() {
    if (away) return;
    if (pic) DwmUnregisterThumbnail(pic), pic = nullptr;
    dead = true, std::erase(all, this);
}
static void drop(Pip* p) { if (p->away) p->away = false, p->closed(); else p->hide(false); }
void Pip::menu(POINT p) {
    vector<std::pair<int, wstring>> v{{1, T(L"Back to the window", L"ارجع للنافذة")}, {2, see < 1 ? T(L"Solid again", L"رجّعها مش شفافة") : T(L"See-through  (Ctrl and the wheel)", L"شفافة  (Ctrl مع العجلة)")}, {0, L""}, {3, T(L"Close the picture", L"سكّر الصورة")}};
    if (all.size() > 1) v.push_back({4, T(L"Close all of them", L"سكّرهم كلهم")});
    int c = popup(h, p, v);
    if (c == 1) back();
    if (c == 2) pale(see < 1 ? 1.f : .6f);
    if (c == 3) hide(false);
    if (c == 4) for (auto* x : vector<Pip*>(all)) drop(x);
}
static void say(const wstring& t, const wstring& sub) { note_say({L"", 0xE8A7, t, sub, {0, 0, 0, 0}, true}, 3000); }

bool pip_has(HWND h) { return std::any_of(all.begin(), all.end(), [&](auto* p) { return p->of == h; }); }
void pip_flip(HWND h) { // as a small picture, or no longer
    if (!cfg.b("pip.on", true)) return;
    for (auto* p : all) if (p->of == h) return drop(p);
    const Win* w = nullptr;
    for (auto& x : wins) if (x.h == h) w = &x;
    if (!w) return say(T(L"Small live window", L"نافذة مصغّرة حيّة"), T(L"Go to a window first, then press again", L"روح على نافذة أول، واكبس كمان مرة"));
    if (lock_hides(h)) return say(app_name(*w), T(L"It is locked with the PIN", L"مقفول بالرقم السري"));
    if (all.size() >= MOST) return say(T(L"Four small windows are open already", L"في أربع نوافذ مصغّرة أصلاً"), T(L"Close one first", L"سكّر وحدة أول"));
    auto* p = new Pip;
    p->of = h, p->name = app_name(*w), p->path = w->path, p->look();
    int x = 0, y = 0, wi = 0;
    bool kept = swscanf_s(cfg.s("pip.at").c_str(), L"%d,%d,%d", &x, &y, &wi) == 3 && wi > 20 && wi < 20000 && MonitorFromPoint({x + 20, y + 20}, MONITOR_DEFAULTTONULL);
    p->mon = kept ? MonitorFromPoint({x + 20, y + 20}, MONITOR_DEFAULTTONEAREST) : w->mon ? w->mon : MonitorFromPoint({}, MONITOR_DEFAULTTOPRIMARY), p->s = dpi_of(p->mon);
    if (!kept) { // at the lower end of the screen, above the dock
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(p->mon, &mi);
        wi = (int)(400 * p->s), x = mi.rcWork.right - wi - (int)(24 * p->s), y = mi.rcWork.bottom - (int)(wi / p->shape) - (int)(90 * p->s);
    }
    int step = (int)(34 * p->s) * (int)all.size();
    p->create(true, L"Barq picture");
    if (FAILED(DwmRegisterThumbnail(p->h, h, &p->pic))) { p->pic = nullptr, p->dead = true; return say(app_name(*w), T(L"Windows gives no picture of this one", L"ويندوز ما بيعطي صورة لهاي النافذة")); }
    all.push_back(p), p->put_(x - step, y - step, wi), p->show(false), p->take();
}
void pip_key() { HWND f = GetAncestor(GetForegroundWindow(), GA_ROOT); pip_flip(std::any_of(wins.begin(), wins.end(), [&](auto& w) { return w.h == f; }) ? f : fg); }
void pip_windows() {
    if (all.empty() && lifts.empty()) return;
    vector<HWND> v;
    for (auto* p : all) if (!p->away) v.push_back(p->of);
    lift_look(v);
}
void pip_tick() {
    for (auto* p : vector<Pip*>(all)) {
        if (!IsWindow(p->of) || lock_hides(p->of)) { drop(p); continue; }
        bool full = full_screen(p->mon), go = full && !cfg.b("pip.game", true);
        if (go != p->away) { if (go) p->away = true, p->hide(false); else p->away = false, p->show(false), p->take(), p->fit(); }
        if (p->away) continue;
        if (full) p->take(); // a game without a frame may have come above it
        if (p->look()) p->put_(p->px, p->py + p->head(), p->pw);
    }
    pip_windows();
}
void pip_end() { for (auto* p : vector<Pip*>(all)) drop(p); lift_end(); }
void pip_sync() {
    UnregisterHotKey(host, HK_PIP), key_free_ = true;
    if (!cfg.b("pip.on", true)) return pip_end();
    if (Combo c = combo_read(cfg.s("pip.key", L"CA:73")); c.vk && keys_ours()) key_free_ = RegisterHotKey(host, HK_PIP, c.mods | MOD_NOREPEAT, c.vk) != 0;
}
void pip_rows(Surface& u, Rows& s) {
    s.head(T(L"Small live window", L"نافذة مصغّرة حيّة"));
    if (!key_row(u, s, T(L"The window in front as a small picture above all others", L"النافذة اللي قدامك بتصير صورة صغيرة فوق الكل"), T(L"A stream or a download stays in sight. Also with a right click in the dock.", L"بث أو تحميل بيضل قدام عينك. وكمان من كليك يمين بالدوك."), "pip.on", "pip.key", L"CA:73", key_free_)) return;
    s.sw(T(L"Also above games", L"وفوق الألعاب كمان"), T(L"Those without a frame. Above exclusive full screen Windows lets nothing stand.", L"اللي بدون إطار (بوردرلس). فوق الفول سكرين الكامل ويندوز ما بيسمح بإشي."), "pip.game", true);
    s.sw(T(L"Browsers go on while covered", L"المتصفح بيضل شغّال وهو مغطّى"), T(L"Chrome and Edge stop a video when another window covers them. Barq lets one line of theirs look out under the bar.", L"كروم وإيدج بيوقفوا الفيديو لما تغطيهم نافذة ثانية. برق بيخلّي خط رفيع منهم يبيّن تحت الشريط."), "pip.awake", true);
    u.text(T(L"Drag moves it, the wheel sizes it, a click goes back. Leave the window itself open: minimised ones stand still, and some browsers pause what is covered completely.", L"السحب بيحركها، والعجلة بتكبّرها، والكبسة بترجّعك للنافذة. خلي النافذة الأصلية مفتوحة: إذا صغّرتها الصورة بتوقف، وفي متصفحات بتوقّف الفيديو إذا تغطت كلها."), {s.x + 4, s.y, s.w - 8, 42}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 50;
}

bool selftest_pip() {
    bool ok = true;
    for (RECT m : {RECT{0, 0, 1920, 1080}, RECT{-1440, 119, 0, 1019}, RECT{0, 0, 1080, 1920}}) for (double shape : {.2, .56, 1., 16 / 9., 6.}) for (float s : {1.f, 1.5f}) for (double want : {1., 400., 99999.}) {
        int w = wide_ok(want, shape, m, s), h = (int)std::lround(w / shape);
        RECT r = inside({m.right + 500, m.top - 900, m.right + 500 + w, m.top - 900 + h}, m);
        ok &= w >= 30 && w <= m.right - m.left && h <= m.bottom - m.top && r.left >= m.left && r.right <= m.right && r.top >= m.top && r.bottom <= m.bottom;
    }
    return ok;
}
#ifdef BARQ_PROF
void test_pip(int l) { // a window: in or out; 0: what there is
    if (l) return pip_flip((HWND)(LONG_PTR)l);
    string o;
    for (auto* p : all) o += utf8(fmt(L"%lld of %lld at %d,%d %dx%d head %d shape %.3f see %.2f pic %d away %d\n", (long long)p->h, (long long)p->of, p->px, p->py, p->pw, p->ph, p->head(), p->shape, p->see, p->pic != nullptr, p->away));
    write_file(data_dir() + L"\\pip.txt", o);
}
#endif
