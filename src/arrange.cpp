// Arranging by hand: whatever is on the bar, in the dock and on the desktop is taken with the mouse and put
// where it belongs. A window offers what is not in use yet; a thing dropped beside its place is taken away.
#include "core.h"

Carry carry;
bool arranging = false;
int arrange_tab = 0; // 0 bar, 1 dock, 2 cards

template <class T, class K> static vector<T> placed(vector<T> v, const T& one, const wstring& before, bool in, K key) { // once, or not at all
    std::erase_if(v, [&](auto& x) { return key(x) == key(one); });
    if (in) v.insert(before.empty() ? v.end() : std::find_if(v.begin(), v.end(), [&](auto& x) { return key(x) == before; }), one);
    return v;
}
static wstring self(const wstring& s) { return s; }
static wstring app_of(const App& a) { return a.key; }

static bool pinned_in(const vector<App>& v, const App& a) { return std::any_of(v.begin(), v.end(), [&](auto& x) { return x.key == a.key; }); }

// ---------------------------------------------------------------- one step back
struct Snap {
    vector<wstring> l, r;
    wstring cards;
    vector<App> pins;
    bool start, bin;
    bool operator==(const Snap& o) const {
        return l == o.l && r == o.r && cards == o.cards && start == o.start && bin == o.bin && std::equal(pins.begin(), pins.end(), o.pins.begin(), o.pins.end(), [](auto& a, auto& b) { return a.key == b.key && a.on == b.on; });
    }
};
static vector<Snap> steps;
static Snap base; // when the thing was taken
static Snap now_() { return {cfg.list("bar.left", bar_left), cfg.list("bar.right", bar_right), cfg.s("cards"), pins, cfg.b("dock.start", true), cfg.b("dock.bin", true)}; }
static void bar_put(const vector<wstring>& l, const vector<wstring>& r) {
    if (l != cfg.list("bar.left", bar_left)) cfg.setlist("bar.left", l);
    if (r != cfg.list("bar.right", bar_right)) cfg.setlist("bar.right", r);
}
static void pins_put(const vector<App>& v) {
    if (std::equal(v.begin(), v.end(), pins.begin(), pins.end(), [](auto& a, auto& b) { return a.key == b.key && a.on == b.on; })) return;
    pins = v, shell_update(true);
}
void arrange_step() { // before something changes
    if (!steps.empty() && steps.back() == now_()) return;
    steps.push_back(now_());
    if (steps.size() > 40) steps.erase(steps.begin());
}
static void undo() {
    while (!steps.empty() && steps.back() == now_()) steps.pop_back();
    if (steps.empty()) return;
    Snap b = steps.back();
    steps.pop_back();
    bar_put(b.l, b.r), pins_put(b.pins), pins_save();
    if (b.cards != cfg.s("cards")) cfg.set("cards", b.cards);
    if (b.start != cfg.b("dock.start", true)) cfg.set("dock.start", b.start);
    if (b.bin != cfg.b("dock.bin", true)) cfg.set("dock.bin", b.bin);
    shell_arrange();
}

// ---------------------------------------------------------------- what hangs on the mouse
static POINT took;              // where it was taken
static HMONITOR goal = nullptr; // the screen it would go to if it were let go now
struct Ghost : Surface {
    static constexpr float GW = 230, GH = 62;
    Ghost() { through = true; }
    void paint() override {
        bool away = !carry.in && carry.kind != 3 && arranging && !carry.fresh;
        float w = std::min(GW - 20, tw(carry.name, 13, 600) + 62);
        Rc r{GW / 2 - w / 2, 9, w, 44};
        shadow(r, 14 * th.radius, 9, .10f), glass(r, 14 * th.radius, .6f);
        if (away) fill(r, 14 * th.radius, rgb(0xff5252, .28f));
        else if (carry.in || goal) stroke(r, 14 * th.radius, fade(th.accent, .8f), 1.5f);
        Rc g{r.x + 11, r.cy() - 13, 26, 26};
        if (away) glyph(0xE74D, g, 16, rgb(0xff8080));
        else if (auto* b = !carry.pic.empty() ? icon(carry.pic) : carry.app.target.empty() ? nullptr : icon(carry.app.target)) img(b, g);
        else glyph(carry.ic ? carry.ic : 0xE8FC, g, 16, th.accent);
        text(carry.name, {r.x + 46, r.y, r.w - 56, r.h - 1}, 13, th.text, LEFT, 600);
    }
    void follow(POINT p) {
        mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST), s = dpi_of(mon);
        place(p.x - (int)(GW * s / 2), p.y - (int)(GH * s / 2), (int)(GW * s), (int)(GH * s));
    }
};
static Ghost* ghost = nullptr;
struct Arrange;
static Arrange* win = nullptr;
static bool over_window(POINT p);

static void carry_move(POINT p) {
    wstring before;
    if (carry.kind == 1) {
        int z = bar_spot(p, before);
        carry.in = z >= 0;
        bar_put(placed(base.l, carry.id, before, z == 0, self), placed(base.r, carry.id, before, z == 1, self));
    } else if (carry.kind == 2) {
        HMONITOR m = nullptr;
        carry.in = dock_spot(p, before, &m);
        App a = carry.app;
        for (auto& x : base.pins) if (x.key == a.key) a.on = x.on;
        if (carry.in && !pin_here(a, m)) a.on = mon_name(m);                                     // from one dock to another
        else if (carry.in && carry.fresh && cfg.b("dock.each", false) && !pinned_in(base.pins, a)) a.on = mon_name(m);
        pins_put(carry.in ? placed(base.pins, a, before, true, app_of) : arranging ? placed(base.pins, carry.app, L"", false, app_of) : base.pins);
    } else if (carry.kind == 3) carry.in = !over_window(p);
    toss_show(carry, goal = toss_over(carry, p, took));
    if (ghost) ghost->follow(p), ghost->touch();
    shell_arrange();
}
static void carry_end(bool keep, POINT p) {
    if (!carry.kind) return;
    Carry c = carry;
    HMONITOR to = keep ? goal : nullptr;
    goal = nullptr, toss_show(c, nullptr);
    if (!keep) bar_put(base.l, base.r), pins_put(base.pins);
    carry = {};
    if (keep && c.kind == 3 && c.in) card_add(c.id, &p);
    if (keep && c.kind == 2) pins_save();
    if (arranging && !(now_() == base)) steps.push_back(base);
    if (ghost) ghost->hide();
    shell_arrange();
    if (to) { if (c.from && c.from->panel) panels_close(); toss(c, to); }
}
POINT mouse_of(const Surface& s);
void carry_begin(Carry c, POINT p) {
    if (carry.kind) return;
    if (c.from) p = mouse_of(*c.from); // measured the same way as later on
    tip_hide();
    base = now_(), carry = std::move(c), took = p, goal = nullptr;
    if (!ghost) ghost = new Ghost, ghost->create(true);
    ghost->follow(p), ghost->show();
    if (ghost->h) SetWindowPos(ghost->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    carry_move(p);
}
POINT mouse_of(const Surface& s) {
    POINT p;
    GetCursorPos(&p);
#ifdef BARQ_PROF
    extern bool test_hold;
    if (test_hold) p = {s.px + (int)std::lround(s.mx * s.s), s.py + (int)std::lround(s.my * s.s)}; // for tests: the real mouse is somewhere else
#endif
    return p;
}
bool carry_msg(Surface* s, UINT m, LPARAM l) { // the surface it was taken from has the mouse until it is let go
    if (!carry.kind || carry.from != s) return false;
    if (m == WM_MOUSEMOVE || m == WM_LBUTTONUP) s->mx = GET_X_LPARAM(l) / s->s, s->my = GET_Y_LPARAM(l) / s->s;
    POINT p = mouse_of(*s);
    if (m == WM_MOUSEMOVE) {
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) carry_end(false, p), s->held = 0, ReleaseCapture();
        else carry_move(p);
    } else if (m == WM_LBUTTONUP) carry_move(p), carry_end(true, p), s->held = 0, s->touch(), ReleaseCapture();
    else if (m == WM_CAPTURECHANGED) carry_end(false, p), s->held = 0; // something else took the mouse: as it was
    else return false;
    return true;
}
void carry_lost(Surface* s) { if (carry.kind && carry.from == s) carry_end(false, {}); }

void arrange_badge(Surface& s, uint64_t k, float x, float y, std::function<void()> away) {
    Rc r{x, y, 17, 17};
    float o = s.hov(k);
    s.fill(r.in(-o), 9.5f, mix(rgb(0x3a3a44), rgb(0xff5252), o)), s.stroke(r.in(-o), 9.5f, rgb(0xffffff, .35f), 1);
    s.glyph(0xE711, r, 7.5f, rgb(0xffffff));
    s.hit(k, r.in(-3), [away](const Ev&) { arrange_step(), away(), shell_arrange(); }, CLICK, T(L"Take away", L"شيلها"));
}

// ---------------------------------------------------------------- the window with what is not in use
struct Arrange : WinFrame {
    Edit find;
    P2 grab;
    Arrange() : WinFrame(0xE7C2, T(L"Arrange", L"تعديل بالسحب")) { find.right = ar, find.changed = [this] { scroll = 0; }; }
    bool key(WPARAM k) override {
        if (k == 'Z' && GetKeyState(VK_CONTROL) < 0 && !focus) return undo(), true;
        return WinFrame::key(k);
    }
    void closed() override { if (carry.kind) carry_end(false, {}); arranging = false, steps.clear(), find.put(L""), focus = nullptr, cards_arrange(), shell_arrange(); }
    struct Tile { Carry c; std::function<void()> add; };
    vector<Tile> tiles() {
        vector<Tile> v;
        if (arrange_tab == 0) {
            auto l = cfg.list("bar.left", bar_left), r = cfg.list("bar.right", bar_right);
            for (auto& k : bar_kinds) {
                wstring n = k.id;
                bool mine = carry.kind == 1 && carry.id == n && carry.from == this; // stays while it is carried: its place holds the mouse
                if (!mine && (std::find(l.begin(), l.end(), n) != l.end() || std::find(r.begin(), r.end(), n) != r.end())) continue;
                v.push_back({{1, false, true, n, T(k.en, k.arb), {}, k.icon, this}, [n] { auto r = cfg.list("bar.right", bar_right); r.insert(r.begin(), n), cfg.setlist("bar.right", r); }});
            }
        } else if (arrange_tab == 1) {
            if (!cfg.b("dock.start", true)) v.push_back({{0, false, true, L"start", T(L"Start button", L"زر ابدأ"), {}, 0xE945, this}, [] { cfg.set("dock.start", true); }});
            if (!cfg.b("dock.bin", true)) v.push_back({{0, false, true, L"bin", T(L"Recycle Bin", L"سلة المحذوفات"), {}, 0xE74D, this}, [] { cfg.set("dock.bin", true); }});
            wstring q = lower(trim(find.t));
            for (auto& a : all_apps) {
                bool mine = carry.kind == 2 && carry.app.key == a.key && carry.from == this;
                if ((!mine && pinned(a.key)) || (!q.empty() && a.low.find(q) == wstring::npos)) continue;
                v.push_back({{2, false, true, a.key, a.name, a, 0, this}, [a] { pin(a, true), shell_update(true); }});
            }
        } else
            for (auto& k : card_kinds) v.push_back({{3, false, true, k.id, T(k.en, k.arb), {}, k.icon, this}, [n = wstring(k.id)] { card_add(n); }});
        if (arrange_tab == 2) for (auto& k : mine_kinds()) v.push_back({{3, false, true, k.id, k.en, {}, k.icon, this}, [n = wstring(k.id)] { card_add(n); }});
        return v;
    }
    void paint() override {
        Rc c = frame_();
        segs(id("tabs"), {c.x, c.y, c.w, 38}, {T(L"Bar", L"البار"), T(L"Dock", L"الدوك"), T(L"Desktop cards", L"كروت سطح المكتب")}, arrange_tab, [](int i) { arrange_open(i); });
        static const char* on[] = {"bar.on", "dock.on", "cards.on"};
        float y = c.y + 48;
        const wchar_t* say[] = {
            T(L"Drag what you see on the bar to its new place, also to the other side. Dropped beside the bar it goes away.", L"اسحب القطع اللي على البار لمكانها الجديد، ولو للجهة الثانية. وإذا رميتها برّا البار بتنشال."),
            T(L"Drag the programs in the dock. Dropped beside it they go away; from here they come in.", L"اسحب البرامج اللي بالدوك وبدّل بينهم. إذا رميت واحد برّا بينشال، ومن هون بتضيف."),
            T(L"Drag the cards, pull the corner to size them. While this window is open they are in front.", L"اسحب الكروت، ومن الزاوية بتكبّرها وبتصغّرها. وطول ما هالشباك مفتوح بتضل قدّام."),
        };
        text(say[arrange_tab], {c.x + 2, y, c.w - 4, 40}, 13, th.dim, LEFT, 400, TF_WRAP), y += 46;
        if (!cfg.b(on[arrange_tab], true)) button(id("on"), {c.x, y, c.w, 38}, 0xE7B3, T(L"It is switched off. Show it", L"مطفي هسا. أظهره"), [k = on[arrange_tab]] { cfg.set(k, true); }, true), y += 48;
        if (arrange_tab == 1) field(id("find"), {c.x, y, c.w, 36}, find, T(L"Find a program to add", L"دوّر على برنامج تضيفه"), 0xE721), y += 46;
        Rc list{c.x, y, c.w, c.b() - 50 - y};
        auto v = tiles();
        int cols = 3;
        float tw_ = (list.w - (cols - 1) * 8) / cols, full = std::ceil(v.size() / (float)cols) * 50 - 8;
        most = std::max(0.f, full - list.h), scroll = std::clamp(scroll, 0.f, most);
        float at = to(id("scroll"), scroll, 26);
        size_t from = hits.size();
        clip(list);
        for (size_t i = 0; i < v.size(); ++i) {
            Rc r{list.x + (i % cols) * (tw_ + 8), list.y + (float)(i / cols) * 50 - at, tw_, 42};
            if (r.b() < list.y || r.y > list.b()) continue;
            auto& t = v[i];
            uint64_t k = idw("tile", t.c.id);
            float o = hov(k);
            bool gone = carry.kind && carry.from == this && carry.id == t.c.id;
            fill(r, 12 * th.radius, mix(th.fill, th.fill2, o));
            Rc g{r.x + 11, r.cy() - 11, 22, 22};
            if (auto* b = t.c.app.target.empty() ? nullptr : icon(t.c.app.target)) img(b, g, 0, gone ? .3f : 1);
            else glyph(t.c.ic ? t.c.ic : 0xE8FC, g, 15, fade(th.accent, gone ? .3f : 1));
            text(t.c.name, {r.x + 42, r.y, r.w - 74, r.h - 1}, 13, fade(th.text, gone ? .35f : 1), LEFT, 500);
            glyph(0xE710, {r.r() - 26, r.y, 16, r.h}, 10, fade(th.dim, .4f + .6f * o));
            hit(k, r, [this, t](const Ev& e) {
                if (e.kind == DOWN) grab = {e.x, e.y};
                else if (e.kind == DRAG) { if (t.c.kind && std::hypot(e.x - grab.x, e.y - grab.y) > 7) carry_begin(t.c, e.screen); }
                else arrange_step(), t.add(), shell_arrange();
            }, CLICK | DOWN | DRAG);
        }
        unclip(), trim_hits(from, list), bar_(list, at);
        if (v.empty()) text(arrange_tab == 1 && all_apps.empty() ? T(L"Looking...", L"بدوّر...") : arrange_tab == 1 && !find.t.empty() ? T(L"Nothing with this name that is not in the dock already", L"ما لقيت برنامج بهالاسم مش موجود بالدوك") : T(L"Everything is in use already", L"كل إشي مستعمل"), list, 14, th.dim, CENTER);
        float b = c.b() - 38;
        button(id("undo"), {c.x, b, 150, 38}, 0xE7A7, T(L"One step back", L"خطوة لورا"), undo);
        button(id("done"), {c.r() - 150, b, 150, 38}, 0xE73E, T(L"Done", L"خلص"), [this] { hide(true); }, true);
    }
};
static bool over_window(POINT p) { return win && win->shown && p.x >= win->px && p.x < win->px + win->pw && p.y >= win->py && p.y < win->py + win->ph; }
void arrange_front() { if (win && win->h && win->shown) win->touch(), SetWindowPos(win->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); }
void arrange_open(int tab) {
    if (demo) return;
    if (!win) win = new Arrange;
    if (!win->h) win->start(660, 520, T(L"Arrange", L"تعديل بالسحب"));
    arrange_tab = std::clamp(tab, 0, 2), arranging = true, win->scroll = 0;
    if (tab == 1 && all_apps.empty()) apps_scan();
    if (!win->shown) win->show(true), activate(win->h);
    win->touch(), cards_arrange(), arrange_front(), shell_arrange();
}

bool selftest_arrange() {
    vector<wstring> v = {L"a", L"b", L"c"};
    auto s = [&](const wchar_t* one, const wchar_t* before, bool in) { wstring o; for (auto& x : placed(v, wstring(one), before, in, self)) o += x; return o; };
    if (s(L"a", L"c", true) != L"bac" || s(L"c", L"a", true) != L"cab" || s(L"b", L"", true) != L"acb" || s(L"b", L"", false) != L"ac") return false; // moved, or gone
    if (s(L"d", L"a", true) != L"dabc" || s(L"d", L"", true) != L"abcd" || s(L"d", L"", false) != L"abc") return false; // new
    if (s(L"d", L"nobody", true) != L"abcd") return false; // its neighbour is not there any more: the end
    App x{L"X", L"x.exe", L"", L"x"}, y{L"Y", L"y.exe", L"", L"y"};
    auto p = placed(vector<App>{x, y}, x, L"", true, app_of);
    return p.size() == 2 && p[0].key == L"y" && p[1].name == L"X";
}
