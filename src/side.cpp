// A screen that has nothing to do becomes a board: a large clock, the prayers, the weather, what is playing, what is to
// be done. As soon as a window opens there it is gone, and comes back when the screen is empty again.
// Every part is a window of its own, so that a new minute paints the clock and not the whole screen.
#include "core.h"

namespace {
enum { CLOCK, PRAY, SONG, SKY, TODO, PHOTO, MONTH, PC, PAPER, MATCH, PARTS };
struct Part { const char* key; const wchar_t *en, *arb; float w, h, share; int col; bool def; }; // so large it is drawn, how much of the height it wants, in which column, there from the start
const Part parts[] = {
    {"side.clock", L"Clock and date", L"الساعة والتاريخ", 520, 230, 2.1f, 0, true}, {"side.pray", L"Prayer times", L"أوقات الصلاة", 520, 190, 1.35f, 0, true}, {"side.song", L"What is playing", L"اللي شغّال", 420, 130, 1.f, 0, true},
    {"side.sky", L"Weather", L"الجو", 420, 200, 1.4f, 1, true}, {"side.todo", L"To do", L"المهام", 380, 220, 1.7f, 1, true},
    {"side.photo", L"Photos", L"صورك", 420, 260, 1.7f, 0, false}, {"side.month", L"Calendar", L"التقويم", 360, 300, 1.9f, 1, false}, {"side.pc", L"This PC", L"حالة الجهاز", 440, 170, 1.1f, 0, false},
    {"side.paper", L"Note", L"ورقة ملاحظات", 380, 220, 1.5f, 1, false}, {"side.match", L"Football", L"المباريات", 440, 230, 1.5f, 0, false},
};
struct Spot { int part; RECT r; };
struct Want { int part, col; float share; }; // in which column it stands, and how much of it it wants
struct Sheet : Surface { // behind all of it
    Sheet() { stays = lays_itself = true; }
    void closed() override { dead = true; }
    LRESULT message(UINT m, WPARAM, LPARAM l, bool& done) override {
        if (m == WM_WINDOWPOSCHANGING) { auto* p = (WINDOWPOS*)l; if (!(p->flags & SWP_NOZORDER)) p->hwndInsertAfter = HWND_BOTTOM; done = true; }
        return 0;
    }
    void paint() override;
};
struct Tile : Surface {
    int part = 0;
    bool set = false; // it has its place above the sheet
    bool carried = false;
    POINT grab{};
    Edit note;
    int turned = 0; // how many months away from this one
    Tile() { stays = true; }
    ~Tile() { waves_gone(this); }
    void closed() override { dead = true, waves_gone(this); }
    void painted() override { waves_over(*this, false); }
    void arrange_();
    void month(Rc r);
    void state(Rc r);
    LRESULT message(UINT m, WPARAM, LPARAM l, bool& done) override {
        if (m == WM_WINDOWPOSCHANGING) { if (set) ((WINDOWPOS*)l)->flags |= SWP_NOZORDER; done = true; } // the keyboard does not lift it over other windows
        if (m == WM_KILLFOCUS && focus) focus = nullptr, touch();
        return 0;
    }
    void paint() override;
};
struct Board { HMONITOR m = nullptr; RECT r{}; Sheet* back = nullptr; vector<Tile*> v; ULONGLONG free_since = 0; bool away = false; };
}
static vector<Board> boards;
static bool wanted(const Part& p) { return cfg.b(p.key, p.def); }
static bool arranges = false; // the parts are being moved about
static void relay(Board& b);

static vector<Want> order_of(const wstring& s, bool* own = nullptr) { // "clock:0:2.10,pray:0:1.35": what is not in it comes after the others
    vector<Want> v;
    for (auto& e : split(s, L',')) {
        auto f = split(e, L':');
        if (f.size() != 3) continue;
        for (int i = 0; i < PARTS; ++i) if ("side." + utf8(f[0]) == parts[i].key && std::none_of(v.begin(), v.end(), [&](auto& w) { return w.part == i; })) {
            float x = (float)_wtof(f[2].c_str());
            v.push_back({i, f[1] == L"1", x >= .3f && x <= 9 ? x : parts[i].share});
        }
    }
    if (own) *own = !v.empty();
    for (int i = 0; i < PARTS; ++i) if (std::none_of(v.begin(), v.end(), [&](auto& w) { return w.part == i; })) v.push_back({i, parts[i].col, parts[i].share});
    return v;
}
static wstring order_text(const vector<Want>& v) {
    wstring o;
    for (auto& w : v) o += (o.empty() ? L"" : L",") + wide(parts[w.part].key + 5) + fmt(L":%d:%.2f", w.col, w.share);
    return o;
}
static vector<Spot> lay(const RECT& r, float s, const vector<Want>& want, bool rtl, float part_ = .56f, bool own = false) { // the parts on a screen, wide or upright
    vector<Spot> o;
    float w = (r.right - r.left) / s, h = (r.bottom - r.top) / s, top = std::min(64.f, h * .08f), foot = std::min(104.f, h * .11f), side_ = std::max(18.f, w * .035f), gap = 18;
    vector<vector<Want>> cols(1);
    if (w > h * 1.1f && want.size() > 1) {
        cols.resize(2);
        for (auto& p : want) cols[p.col != 0].push_back(p);
        if (cols[0].empty() || cols[1].empty()) { // one side only: half of them move over, unless somebody wanted it so
            auto& a = cols[0].empty() ? cols[1] : cols[0];
            auto& b = cols[0].empty() ? cols[0] : cols[1];
            while (!own && a.size() > b.size() + 1) b.insert(b.begin(), a.back()), a.pop_back();
            if (b.empty()) { auto only = a; cols = {only}; }
        }
    } else for (int c : {0, 1}) for (auto& p : want) if ((p.col != 0) == (c != 0)) cols[0].push_back(p);
    float all = w - 2 * side_, x = side_;
    for (size_t c = 0; c < cols.size(); ++c) {
        float cw = cols.size() == 1 ? all : c ? all - (all - gap) * part_ - gap : (all - gap) * part_, sum = 0, y = top;
        auto& in = cols[c];
        auto low = [&] { float all_ = 0, least = 99; for (auto& p : in) all_ += p.share, least = std::min(least, p.share); return (h - top - foot - gap * (in.size() - 1.f)) * least / all_; };
        if (low() < 60) for (auto& p : in) p.share = 1;                // rather all of the same height than one of nothing
        while (in.size() > 1 && low() < 44) in.pop_back();             // a small screen has no room for all of them
        for (auto& p : in) sum += p.share;
        float room = h - top - foot - gap * (cols[c].size() - 1.f);
        for (auto& p : cols[c]) {
            float ph = room * p.share / sum, px = rtl ? w - x - cw : x;
            o.push_back({p.part, {r.left + (LONG)(px * s), r.top + (LONG)(y * s), r.left + (LONG)((px + cw) * s), r.top + (LONG)((y + ph) * s)}});
            y += ph + gap;
        }
        x += cw + gap;
    }
    return o;
}
static float split_() { return std::clamp(cfg.f("side.split", .56f), .3f, .7f); }
static void relay_all() { for (auto& b : boards) if (b.back) relay(b); }
static void order_keep(const vector<Want>& v) { cfg.keep("side.order", order_text(v)), relay_all(), settings_touch(); }

// ---------------------------------------------------------------- moving the parts about
namespace {
struct Strip : Surface { // what can be done meanwhile, above the dock of that screen
    Strip() { rtl = ar; }
    void closed() override { dead = true; }
    void paint() override;
};
}
static vector<Strip*> strips;
static void strips_sync() {
    for (auto* x : strips) x->hide(), x->dead = true;
    strips.clear();
    if (!arranges) return;
    for (auto& b : boards) if (b.back) {
        auto* x = new Strip;
        x->mon = b.m, x->s = dpi_of(b.m);
        int hidden = 0;
        for (auto& p : parts) hidden += !wanted(p);
        float room = (b.r.right - b.r.left) / x->s - 20, wide_ = std::min(470 + hidden * 126.f, room);
        int rows = 470 + hidden * 126.f <= room ? 0 : (hidden + (int)((wide_ - 28) / 126) - 1) / std::max(1, (int)((wide_ - 28) / 126)); // those that do not fit beside the buttons stand below them
        int w = (int)(wide_ * x->s), h = (int)((76 + rows * 48) * x->s);
        x->create(true), x->place((b.r.left + b.r.right - w) / 2, b.r.bottom - h - (int)(92 * x->s), w, h), x->show(true), strips.push_back(x);
    }
}
void Strip::paint() {
    Rc r{6, 6, W() - 12, H() - 12};
    shadow(r, 20 * th.radius, 12, .12f), glass(r, 20 * th.radius, .5f);
    float y = r.y + 14, x = r.x + 14;
    button(id("stdone"), {x, y, 96, 36}, 0xE73E, T(L"Done", L"خلص"), [] { side_arrange(false); }, true), x += 106;
    button(id("stback"), {x, y, 116, 36}, 0, T(L"As it was", L"زي ما كانت"), [] { cfg.keep("side.order", L""), cfg.keep("side.split", L"0.56"); for (auto& p : parts) cfg.keep(p.key, p.def ? L"1" : L"0"); relay_all(), strips_sync(), settings_touch(); }), x += 126;
    auto wider = [](float d) { cfg.keep("side.split", fmt(L"%.2f", std::clamp(split_() + d, .3f, .7f))), relay_all(), settings_touch(); };
    text(T(L"Columns", L"الأعمدة"), {x, y, 74, 36}, 13.5f, th.dim, CENTER), x += 78;
    iconbtn(id("stl"), {x, y + 1, 34, 34}, rtl ? 0xE76C : 0xE76B, [wider] { wider(-.04f); }, T(L"The first column narrower", L"العمود الأول أضيق")), x += 40;
    iconbtn(id("str"), {x, y + 1, 34, 34}, rtl ? 0xE76B : 0xE76C, [wider] { wider(.04f); }, T(L"The first column wider", L"العمود الأول أعرض")), x += 44;
    if (H() > 100) x = r.x + 14, y += 48;
    for (auto& p : parts) if (!wanted(p)) { if (x + 118 > r.r() - 8) x = r.x + 14, y += 48; button(id(p.key), {x, y, 118, 36}, 0xE710, T(p.en, p.arb), [k = p.key] { cfg.keep(k, L"1"), relay_all(), strips_sync(), settings_touch(); }), x += 126; }
}
void Tile::arrange_() { // over its picture: it can be carried to another place
    Rc r{4, 4, W() - 8, H() - 8};
    fill(r, 26 * th.radius, rgb(0, .22f)), stroke(r.in(1), 26 * th.radius, fade(th.accent, carried ? 1.f : .45f + .4f * hov(id("carry"))), 2);
    hit(id("carry"), {0, 0, W(), H()}, [this](const Ev& e) {
        POINT q = mouse_of(*this);
        if (e.kind == DOWN) grab = {q.x - px, q.y - py}, carried = false;
        if (e.kind == DRAG) {
            int x = q.x - grab.x, y = q.y - grab.y;
            if (!carried && std::abs(x - px) + std::abs(y - py) < 8) return;
            if (!carried) carried = true, set = false, SetWindowPos(h, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), set = true;
            place(x, y, pw, ph);
        }
        if (e.kind != UP || !carried) return;
        carried = false;
        Board* b = nullptr;
        for (auto& x : boards) if (x.m == mon) b = &x;
        if (!b) return;
        POINT c{px + pw / 2, py + ph / 2};
        bool two = b->r.right - b->r.left > (b->r.bottom - b->r.top) * 1.1f;
        float f = (c.x - b->r.left) / (float)(b->r.right - b->r.left);
        if (rtl) f = 1 - f;
        bool second = false; // is anybody else there?
        for (auto* t : b->v) if (t != this) for (auto& w : order_of(cfg.s("side.order"))) if (w.part == t->part && w.col) second = true;
        int col = two && f > (second ? split_() : .6f);
        auto v = order_of(cfg.s("side.order"));
        auto me = std::find_if(v.begin(), v.end(), [&](auto& w) { return w.part == part; });
        Want it = *me;
        v.erase(me);
        size_t at = 0;
        bool found = false;
        auto middle = [&](int p) { for (auto* t : b->v) if (t->part == p) return t->py + t->ph / 2; return -1; };
        if (!two) std::stable_sort(v.begin(), v.end(), [](auto& x, auto& y) { return x.col < y.col; }), col = it.col;
        for (size_t i = 0; i < v.size(); ++i) { // behind the last one above it
            int y = middle(v[i].part);
            if (y < 0 || (two && v[i].col != col)) continue;
            if (y < c.y) at = i + 1, found = true, col = v[i].col;
            else if (!found) at = i, found = true, col = v[i].col;
        }
        it.col = col, v.insert(v.begin() + (found ? at : v.size()), it);
        order_keep(v);
    }, CLICK | RCLICK | DOWN | DRAG | UP | WHEEL | MCLICK);
    auto size_ = [this](float k) { auto v = order_of(cfg.s("side.order")); for (auto& w : v) if (w.part == part) w.share = std::clamp(w.share * k, .4f, 8.f); order_keep(v); };
    float y = r.y + 10, x = r.r() - 46, z = 1 / std::max(.5f, s / dpi_of(mon)), d = 36 * z; // as large as on any other part
    x = r.r() - 10 - d;
    auto knob = [&](uint64_t k, wchar_t g, std::function<void()> fn, const wstring& tip_) {
        Rc c{x, y, d, d};
        fill(c, d / 2, mix(rgb(0x1a1a22, .88f), th.accent, hov(k))), glyph(g, c, 14 * z, rgb(0xffffff)), hit(k, c, [fn](const Ev&) { fn(); }, CLICK, tip_), x -= d + 8 * z;
    };
    knob(id("tx"), 0xE711, [this] { cfg.keep(parts[part].key, L"0"); ui([] { relay_all(), strips_sync(), settings_touch(); }); }, T(L"Take it away", L"شيله"));
    knob(id("tp"), 0xE710, [size_] { size_(1.25f); }, T(L"Larger", L"أكبر"));
    knob(id("tm"), 0xE738, [size_] { size_(.8f); }, T(L"Smaller", L"أصغر"));
}
static void menu(HMONITOR m, POINT p) {
    int c = popup(host, p, {{3, T(L"Arrange by dragging", L"تعديل بالسحب")}, {1, T(L"Hide it for now", L"اخفيها هسا")}, {2, T(L"Settings of the board", L"إعدادات اللوحة")}});
    if (c == 3) side_arrange(true);
    if (c == 1) { for (auto& b : boards) if (b.m == m) b.away = true; side_windows(); }
    if (c == 2) settings_open(L"screens");
}
void Sheet::paint() {
    wstring b = cfg.s("side.back", L"glass");
    if (b == L"black" || oled_black(mon)) fill({0, 0, W(), H()}, 0, rgb(0));
    else if (b != L"none") glass({-40, -40, W() + 80, H() + 80}, 0), fill({0, 0, W(), H()}, 0, th.light ? rgb(0xffffff, .10f) : rgb(0, .20f));
    else fill({0, 0, W(), H()}, 0, rgb(0, .004f)); // the wallpaper stays; it is there for the mouse
    hit(id("sheet"), {0, 0, W(), H()}, [this](const Ev& e) { if (e.kind == RCLICK) menu(mon, e.screen); }, RCLICK);
}
void Tile::paint() {
    Rc r{4, 4, W() - 8, H() - 8};
    struct After { Tile* t; ~After() { if (arranges) t->arrange_(); } } after{this};
    if (part != CLOCK) glass(r, 26 * th.radius);
    hit(id("tile"), {0, 0, W(), H()}, [this](const Ev& e) { if (e.kind == RCLICK) menu(mon, e.screen); }, RCLICK);
    if (part == CLOCK) { // on the sheet itself, without a frame
        bool white = !th.light || cfg.s("side.back", L"glass") != L"glass" || oled_black(mon);
        Col c = white ? rgb(0xffffff, .97f) : th.text, d = white ? rgb(0xffffff, .72f) : th.dim;
        wstring t = time_text(), date = date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM") + (hijri_on() ? L"  ·  " + hijri_text(false) : L"");
        float size = 150, one = tw(t, 100, 600), dz = 24;
        size = std::min({(r.h - 50) / 1.18f, one > 0 ? (r.w - 20) / one * 100 : size, 260.f});
        if (float x = tw(date, dz, 500); x > r.w - 20) dz *= (r.w - 20) / x;
        float h = size * 1.12f + 44, y = r.cy() - h / 2;
        text(t, {r.x, y, r.w, size * 1.12f}, size, c, CENTER, 600), text(date, {r.x, y + size * 1.12f + 4, r.w, 36}, dz, d, CENTER, 500);
    } else if (part == PRAY) {
        if (!pray_ready()) { text(T(L"Choose your town, then the prayer times are here", L"اختار مدينتك وبتطلع أوقات الصلاة هون"), r, 15, th.dim, CENTER); hit(id("town"), r, [](const Ev&) { settings_open(L"pray"); }); return; }
        PrayNow p = pray_now();
        int on = p.stage ? p.cur : p.next;
        float x = r.x + 24, w = r.w - 48, y = r.cy() - 82;
        text(pray_name(on, p.stage || on), {x, y, w * .5f, 40}, 28, th.text, LEFT, 650), text(clock_text(p.m[on]), {x + w * .5f, y, w * .5f, 40}, 28, th.text, RIGHT, 600);
        text(p.stage == 1 ? T(L"Time for the call", L"حان وقت الأذان") : p.stage == 3 ? T(L"The prayer begins", L"حان وقت الإقامة") : T(L"The next prayer", L"الصلاة الجاية"), {x, y + 40, w * .5f, 22}, 14, th.dim);
        text(pray_words(p), {x + w * .4f, y + 40, w * .6f, 22}, 14, th.accent, RIGHT, 600);
        Rc b{x, y + 70, w, 5};
        fill(b, 3, th.fill2), fill({b.x, b.y, std::max(5.f, b.w * (p.stage ? p.done : p.part)), b.h}, 3, th.accent);
        float cw = w / 6;
        for (int i = 0; i < 6; ++i) {
            Rc c{x + i * cw, y + 88, cw, 74};
            bool it = i == on;
            if (it) fill(c.in(3, 0), 15 * th.radius, th.accent);
            text(pray_name(i), {c.x, c.y + 12, c.w, 22}, 14, it ? th.on_accent : th.dim, CENTER, 500), text(clock_text(p.m[i]), {c.x, c.y + 36, c.w, 24}, tw(clock_text(p.m[i]), 17, 650) > cw - 8 ? 13.f : 17.f, it ? th.on_accent : th.text, CENTER, 650);
        }
    } else if (part == SONG) {
        float a = std::min(r.h - 28, 150.f), x = r.x + 14, y = r.cy() - a / 2;
        Rc p{x, y, a, a};
        if (media.art) img(media.art.Get(), p, 20 * th.radius);
        else fill(p, 20 * th.radius, th.fill2), glyph(0xE8D6, p, a * .32f, th.dim);
        float tx = p.r() + 18, w = r.r() - tx - 18;
        text(media.any ? media.title : T(L"Nothing is playing", L"ما في إشي شغّال"), {tx, media.any ? r.cy() - 47 : r.cy() - 15, w, 28}, 18, th.text, LEFT, 650), text(media.artist, {tx, r.cy() - 20, w, 22}, 14, th.dim);
        if (media.any) {
            hit(id("sgo"), p, [](const Ev&) { song_go(); }, CLICK, T(L"To the program that plays it", L"روح عالبرنامج اللي مشغّلها")), hit(id("sgo2"), {tx, r.cy() - 47, w, 50}, [](const Ev&) { song_go(); });
            if (int n = std::min(30, (int)((w - 150) / 5.6f)); n >= 5 && waves_board()) waves_paint(*this, r.r() - 18 - n * 5.6f + 2.6f, r.cy() + 27, 38, th.accent, n);
            const wchar_t ic[] = {0xE892, (wchar_t)(media.playing ? 0xE769 : 0xE768), 0xE893};
            for (int i = 0; i < 3; ++i) {
                Rc b{tx + i * 46.f, r.cy() + 9, 38, 36};
                uint64_t k = id("sb", i);
                fill(b, 12 * th.radius, fade(i == 1 ? th.accent : th.fill2, i == 1 ? .85f + .15f * hov(k) : .4f + .6f * hov(k)));
                glyph(ic[i], b, 14, i == 1 ? th.on_accent : th.text), hit(k, b, [i](const Ev&) { media_cmd(i - 1); });
            }
        }
    } else if (part == SKY) {
        if (!weather.ok) { text(T(L"Looking at the sky...", L"بشوف الجو..."), r, 15, th.dim, CENTER); return; }
        float x = r.x + 22, w = r.w - 44, y = r.cy() - 88;
        emoji(weather_emoji(weather.code, weather.day), {x, y, 66, 66}, 48), text(fmt(L"%.0f°", weather.t), {x + 78, y - 2, 130, 66}, 50, th.text, LEFT, 600);
        text(weather.city, {x + 190, y + 8, w - 190, 26}, 17, th.text, RIGHT, 600), text(weather_text(weather.code), {x + 190, y + 34, w - 190, 24}, 14, th.dim, RIGHT);
        int n = std::min(6, (int)weather.days.size() - 1);
        for (int i = 0; i < n; ++i) {
            auto& d = weather.days[i + 1];
            Rc c{x + i * w / n, y + 82, w / n, 90};
            text(d.name, {c.x, c.y, c.w, 20}, 13, th.dim, CENTER), emoji(weather_emoji(d.code, true), {c.x, c.y + 20, c.w, 32}, 21);
            text(fmt(L"%.0f°", d.hi), {c.x, c.y + 52, c.w, 20}, 14.5f, th.text, CENTER, 600), text(fmt(L"%.0f°", d.lo), {c.x, c.y + 71, c.w, 18}, 12, th.dim, CENTER);
        }
    } else if (part == PHOTO) {
        photo_card(*this, L"photo:side", r);
        hit(id("photo"), r, [this](const Ev& e) { if (e.kind == RCLICK) menu(mon, e.screen); else photo_click(L"photo:side"); }, CLICK | RCLICK, cfg.s("photo.path").empty() ? L"" : T(L"The next one", L"الصورة اللي بعدها"));
    } else if (part == MONTH) month(r);
    else if (part == PC) state(r);
    else if (part == MATCH) match_paint(*this, r, true);
    else if (part == PAPER) {
        static const unsigned paper[] = {0, 0xffd95e, 0xff9ec7, 0x8fe0a8, 0x8cc8ff};
        int n = std::clamp((int)cfg.f("note.paper", 0), 0, 4);
        if (n) fill(r, 26 * th.radius, rgb(paper[n], .94f));
        if (!note.changed) note.multi = true, note.put(note_read(L"board")), note.changed = [this] { note_write(L"board", note.t); };
        area(id("paper"), {r.x + 22, r.y + 20, r.w - 44, r.h - 36}, note, T(L"Write here...", L"اكتب هون..."), 18, n ? rgb(0x24211a) : th.text);
    } else {
        text(T(L"To do", L"المهام"), {r.x + 24, r.y + 16, r.w - 48, 28}, 19, th.text, LEFT, 700);
        int left_ = 0, room = std::max(1, (int)((r.h - 112) / 36));
        for (auto& t : todos) left_ += !t.done;
        if (left_) text(std::to_wstring(left_), {r.x + 24, r.y + 16, r.w - 48, 28}, 15, th.accent, RIGHT, 700);
        if (todos.empty()) text(T(L"All done.", L"كله خالص."), {r.x + 24, r.y + 52, r.w - 48, 30}, 15, th.dim);
        for (int i = 0; i < std::min(room, (int)todos.size()); ++i) {
            float y = r.y + 50 + i * 36.f;
            uint64_t k = id("sd", i);
            Rc b{r.x + 24, y + 6, 21, 21};
            if (hov(k) > .01f) fill({r.x + 12, y, r.w - 24, 34}, 11 * th.radius, fade(th.fill, hov(k)));
            fill(b, 7, todos[i].done ? th.accent : th.fill2);
            if (todos[i].done) glyph(0xE73E, b, 11, th.on_accent);
            text(todos[i].t, {r.x + 56, y, r.w - 82, 33}, 15.5f, todos[i].done ? th.dim : th.text);
            hit(k, {r.x + 12, y, r.w - 24, 34}, [this, i](const Ev&) { if (i < (int)todos.size()) todos[i].done = !todos[i].done, todos_save(), panels_touch(), cards_tick(true), touch(); });
        }
        note.enter = [this] { if (wstring t = trim(note.t); !t.empty()) todos.insert(todos.begin(), {t, false}), note.put(L""), todos_save(), panels_touch(), cards_tick(true), touch(); };
        field(id("snew"), {r.x + 16, r.b() - 54, r.w - 32, 40}, note, T(L"Add something and press Enter", L"أضف مهمة واكبس Enter"), 0xE710);
    }
}

void Tile::month(Rc r) { // this month, with a dot where something is to be remembered
    SYSTEMTIME st = today(), m = st;
    int mm = m.wYear * 12 + m.wMonth - 1 + turned;
    m.wYear = (WORD)(mm / 12), m.wMonth = (WORD)(mm % 12 + 1), m.wDay = 1, m = day_plus(m, 0);
    FILETIME ft;
    SystemTimeToFileTime(&m, &ft), FileTimeToSystemTime(&ft, &m); // fills in the weekday
    wchar_t b[64]{};
    GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &m, L"MMMM yyyy", b, 64, nullptr);
    float x = r.x + 20, w = r.w - 40, y = r.y + 14;
    text(b, {x + 2, y, w - 70, 28}, 18, th.text, LEFT, 700);
    iconbtn(id("mn"), {x + w - 30, y, 30, 28}, rtl ? 0xE76B : 0xE76C, [this] { ++turned, touch(); }, L"", 12), iconbtn(id("mp"), {x + w - 62, y, 30, 28}, rtl ? 0xE76C : 0xE76B, [this] { --turned, touch(); }, L"", 12);
    if (turned) hit(id("mnow"), {x, y, w - 74, 28}, [this](const Ev&) { turned = 0, touch(); });
    int first = cfg.b("general.sunday", true) ? 0 : 1, skip = (m.wDayOfWeek - first + 7) % 7;
    static const int len[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    int n = len[m.wMonth - 1] + (m.wMonth == 2 && ((m.wYear % 4 == 0 && m.wYear % 100) || m.wYear % 400 == 0)), rows = (skip + n + 6) / 7;
    static const wchar_t *de[] = {L"Su", L"Mo", L"Tu", L"We", L"Th", L"Fr", L"Sa"}, *da[] = {L"أحد", L"اثنين", L"ثلاثاء", L"أربعاء", L"خميس", L"جمعة", L"سبت"};
    float cw = w / 7, top = y + 58, ch = (r.b() - 12 - top) / rows, d_ = std::min({ch - 2, cw - 4, 40.f});
    for (int i = 0; i < 7; ++i) text(T(de[(i + first) % 7], da[(i + first) % 7]), {x + i * cw - 4, y + 34, cw + 8, 20}, cw < 46 ? 11.f : 12.5f, th.dim, CENTER);
    for (int d = 1; d <= n; ++d) {
        int at = d - 1 + skip;
        Rc q{x + (at % 7) * cw, top + (at / 7) * ch, cw, ch};
        bool now = !turned && d == st.wDay, has = cfg.b("remind.on", true) && remind_day(m.wYear, m.wMonth, d) > 0;
        uint64_t k = id("md", d);
        if (now || hov(k) > .01f) fill({q.cx() - d_ / 2, q.cy() - d_ / 2, d_, d_}, d_ / 2 * th.radius, now ? th.accent : fade(th.fill2, hov(k)));
        text(std::to_wstring(d), q, std::min(17.f, ch * .5f), now ? th.on_accent : th.text, CENTER, now ? 700 : 450);
        if (has) fill({q.cx() - 2.5f, q.cy() + d_ / 2 - 7, 5, 5}, 2.5f, now ? th.on_accent : th.accent);
        if (cfg.b("remind.on", true)) hit(k, q, [y_ = m.wYear, m_ = m.wMonth, d](const Ev&) { remind_open_day(y_, m_, d); }, CLICK, has ? T(L"Reminders", L"التذكيرات") : L"");
    }
}
void Tile::state(Rc r) { // how the PC is doing
    struct { const wchar_t* n; float v; wstring s, low; } q[4] = {{T(L"Processor", L"المعالج"), stats.cpu, fmt(L"%.0f%%", stats.cpu * 100), L""},
        {T(L"Memory", L"الرام"), stats.ram, fmt(L"%.0f%%", stats.ram * 100), L""}, {T(L"Graphics", L"كرت الشاشة"), std::max(0.f, stats.gpu), fmt(L"%.0f%%", stats.gpu * 100), stats.gpu_temp > 0 ? fmt(L"%.0f°", stats.gpu_temp) : L""}, {T(L"Free on C:", L"الفاضي على C:"), 0, L"", L""}};
    for (auto& d : stats.disks) if (d.letter == L'C' && d.total > 0) q[3].v = (float)(1 - d.free_ / d.total), q[3].s = size_text(d.free_);
    vector<int> v{0, 1};
    if (stats.gpu >= 0) v.push_back(2);
    v.push_back(3);
    float cw = (r.w - 24) / v.size(), rad = std::min(cw * .36f, (r.h - 74) / 2), cy = r.y + 16 + rad;
    for (size_t i = 0; i < v.size(); ++i) {
        auto& a = q[v[i]];
        float cx = r.x + 12 + cw * (i + .5f);
        ring(cx, cy, rad, std::max(6.f, rad * .2f), std::clamp(a.v, 0.f, 1.f), a.v > .9f ? rgb(0xff6b6b) : th.accent, th.fill2);
        text(a.s, {cx - rad, cy - 13, 2 * rad, 26}, v[i] == 3 ? 12.f : 17.f, th.text, CENTER, 700);
        text(a.low.empty() ? wstring(a.n) : a.n + (L"  " + a.low), {cx - cw / 2, cy + rad + 4, cw, 22}, 13, th.dim, CENTER, 500);
    }
    text(L"\u200E\u2193 " + size_text(stats.down) + L"/s     \u2191 " + size_text(stats.up) + L"/s", {r.x, r.b() - 30, r.w, 22}, 13, th.dim, CENTER, 500);
}

// ================================================================ when it is there
static bool busy(HMONITOR m) { // somebody uses that screen
    for (auto& w : wins) if (IsWindow(w.h) && !IsIconic(w.h) && IsWindowVisible(w.h) && MonitorFromWindow(w.h, MONITOR_DEFAULTTONEAREST) == m) return true;
    return false;
}
static void cards_there(HMONITOR m, bool on) { // the cards of that screen give way to the board
    for (auto* s : surfaces) if (s->stays && !s->lays_itself && s->mon == m && !s->dead && !s->closing && !dynamic_cast<Tile*>(s) && s->shown != on) on ? s->show(true) : s->hide(false);
}
static void down(Board& b, bool animated) {
    if (!b.back) return;
    if (arranges) ui([] { side_arrange(false); });
    b.back->hide(animated);
    for (auto* t : b.v) t->hide(animated);
    if (std::any_of(b.v.begin(), b.v.end(), [](Tile* t) { return t->part == PHOTO; })) photo_gone(1);
    b.back = nullptr, b.v.clear();
    cards_there(b.m, true);
}
static void relay(Board& b) { // every part to its place; those that are new come, those not wanted go
    bool own = false;
    vector<Want> want = order_of(cfg.s("side.order"), &own);
    std::erase_if(want, [](auto& w) { return !wanted(parts[w.part]); });
    std::erase_if(b.v, [&](Tile* t) { bool no = std::none_of(want.begin(), want.end(), [&](auto& w) { return w.part == t->part; }); if (no) t->hide(false), t->dead = true; return no; });
    bool added = false;
    for (auto& p : lay(b.r, dpi_of(b.m), want, ar, split_(), own)) {
        int w = p.r.right - p.r.left, h = p.r.bottom - p.r.top;
        auto i = std::find_if(b.v.begin(), b.v.end(), [&](Tile* t) { return t->part == p.part; });
        bool fresh = i == b.v.end();
        Tile* t = fresh ? new Tile : *i;
        t->s = std::clamp(std::min(w / parts[p.part].w, h / parts[p.part].h), .4f, 4.f); // drawn as large as there is room
        t->rtl = ar;
        if (fresh) t->part = p.part, t->mon = b.m, t->focusable = t->quiet = p.part == TODO || p.part == PAPER, t->create(false), b.v.push_back(t); // one can write into that one
        t->place(p.r.left, p.r.top, w, h), t->touch();
        if (fresh || arranges) t->set = false, SetWindowPos(t->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), t->set = added = true;
        if (fresh && b.back) t->show(true);
    }
    if (added && b.back) SetWindowPos(b.back->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); // last, so it is the lowest
}
static void up(Board& b) {
    if (b.back) return;
    cards_there(b.m, false);
    relay(b);
    b.back = new Sheet, b.back->mon = b.m, b.back->s = dpi_of(b.m), b.back->rtl = ar;
    b.back->create(false, L"Barq board"), b.back->place(b.r.left, b.r.top, b.r.right - b.r.left, b.r.bottom - b.r.top);
    SetWindowPos(b.back->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); // last, so it is the lowest
    b.back->show(true);
    for (auto* t : b.v) t->show(true);
}
void side_arrange(bool on) {
    if (on == arranges) return;
    bool any = false;
    for (auto& b : boards) { if (on && !busy(b.m)) b.away = false, up(b); any |= b.back != nullptr; }
    if (on && !any) return note_say({L"", 0xE7C4, T(L"The board is not to be seen", L"اللوحة مش ظاهرة هسا"), T(L"Move the windows away from that screen first", L"شيل النوافذ عن هديك الشاشة أول"), {0, 0, 0, 0}, true}, 4000);
    arranges = on;
    for (auto& b : boards) for (auto* t : b.v) t->focus = nullptr, t->touch();
    if (!on) relay_all();
    strips_sync();
}
bool sides_wave(bool draw) {
    bool any = false;
    for (auto& b : boards) if (b.back) for (auto* t : b.v) if (t->part == SONG && t->shown && !t->closing && !arranges) { any = true; if (draw) waves_over(*t, true); }
    return any;
}
void side_windows() {
    ULONGLONG n = GetTickCount64();
    for (auto& b : boards) {
        if (busy(b.m)) { b.free_since = 0, b.away = false; if (b.back) down(b, true); continue; }
        if (!b.free_since) b.free_since = n;
        if (b.away) { if (b.back) down(b, true); }
        else if (b.back) cards_there(b.m, false); // they may have been made anew
        else if (n - b.free_since >= 900) up(b);
    }
}
void side_sync() { // what is there and right stays there
    vector<Board> next;
    auto ms = demo || !cfg.b("side.on", false) ? vector<HMONITOR>{} : screens_all();
    auto v = cfg.list("side.screens");
    for (size_t i = 0; i < ms.size(); ++i) {
        bool it = v.empty() ? i == (ms.size() > 1 ? 1 : 0) : std::find(v.begin(), v.end(), mon_name(ms[i])) != v.end(); // nothing chosen: the first beside the main one
        if (!it) continue;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(ms[i], &mi);
        auto old = std::find_if(boards.begin(), boards.end(), [&](auto& b) { return b.m == ms[i] && EqualRect(&b.r, &mi.rcMonitor); });
        if (old != boards.end() && (!old->back || (old->back->rtl == ar && old->back->s == dpi_of(ms[i])))) { next.push_back(*old), boards.erase(old); continue; }
        next.push_back({ms[i], mi.rcMonitor}), next.back().free_since = 1;
    }
    for (auto& b : boards) down(b, false);
    boards = std::move(next);
    for (auto& b : boards) if (b.back) relay(b), b.back->touch();
    side_windows();
}
void side_tick(bool locked) {
    if (boards.empty() || locked || calm_on) return;
    static wstring minute, song, list;
    static int sky = 0;
    static float cpu = -1;
    static WORD day = 0;
    side_windows();
    if (float c = stats.cpu + stats.ram * 7 + (float)stats.down; c != cpu) cpu = c, side_touch("side.pc");
    if (WORD d = today().wDay; d != day) { day = d; for (auto& b : boards) for (auto* t : b.v) t->turned = 0; side_touch("side.month"); }
    wstring m = time_text(), so = media.title + L"|" + media.artist + (media.playing ? L"1" : L"0") + std::to_wstring(media.pic) + (waves_board() ? L"~" : L""), l;
    for (auto& t : todos) l += t.t + (t.done ? L"\1" : L"\2");
    int k = weather.ok ? weather.code * 1000 + (int)std::lround(weather.t) + 1 : 0;
    bool pr = pray_ready() && pray_now().stage; // then it counts
    for (auto& b : boards) for (auto* t : b.v)
        if (t->part == SONG ? so != song : t->part == TODO ? l != list : t->part == SKY ? k != sky || m != minute : t->part > TODO ? t->part == MONTH && m != minute : m != minute || (t->part == PRAY && pr)) t->touch();
    minute = m, song = so, list = l, sky = k;
}
void side_touch(const char* key) { for (auto& b : boards) for (auto* t : b.v) if (!strcmp(parts[t->part].key, key)) t->touch(); }
void side_flip() { cfg.set("side.on", !cfg.b("side.on", false)); }
void side_end() { for (auto* x : strips) x->hide(), x->dead = true; strips.clear(), arranges = false; for (auto& b : boards) down(b, false); boards.clear(); }
void side_rows(Surface& u, Rows& s) {
    s.head(T(L"A screen as a board", L"شاشة كلوحة"));
    s.sw(T(L"Board on a screen that is empty", L"لوحة على الشاشة الفاضية"), T(L"A large clock and more. It goes as soon as a window opens there, and comes back afterwards.", L"ساعة كبيرة وأشياء ثانية. بتروح أول ما تفتح نافذة هناك، وبترجع بعدها."), "side.on", false);
    if (!cfg.b("side.on", false)) return;
    screens_row(u, s, T(L"Which screens", L"أي شاشات"), T(L"As they stand on your desk. None chosen: the first beside the main one", L"زي ما هم على مكتبك. إذا ما اخترت: أول وحدة جنب الرئيسية"), "side.screens", false);
    Rc r = s.row(T(L"Arrange it", L"رتّبها"), T(L"On the board itself: carry the parts, make them larger or smaller", L"على اللوحة نفسها: اسحب الأجزاء، كبّرها أو صغّرها"), 58, 150, 0xE7C2);
    u.button(id("sidearr"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, arranges ? T(L"Done", L"خلص") : T(L"Arrange", L"رتّب"), [] { side_arrange(!arranges); }, true);
    for (auto& p : parts) s.sw(T(p.en, p.arb), L"", p.key, p.def);
    if (cfg.b("side.song", true)) s.sw(T(L"Waves beside the song", L"موجات جنب الأغنية"), T(L"They move with the sound", L"بتتحرك مع الصوت"), "side.waves", true);
    s.num(T(L"Width of the first column", L"عرض العمود الأول"), T(L"On a wide screen", L"على الشاشة العريضة"), "side.split", .3f, .7f, .56f, L"%.0f%%", .01f, 100);
    s.pick(T(L"Behind it", L"وراها"), L"", "side.back", L"glass", {{L"glass", T(L"Blurred", L"مبلور")}, {L"black", T(L"Black", L"أسود")}, {L"none", T(L"Wallpaper", L"الخلفية")}});
}
bool selftest_side() {
    bool ok = true;
    RECT rs[] = {{0, 0, 1920, 1080}, {-1440, 119, 0, 1019}, {0, 0, 1080, 1920}, {1920, 0, 5760, 2160}, {0, 0, 1366, 768}, {-3440, 0, 0, 1440}, {0, 0, 800, 600}};
    for (auto& r : rs) for (float s : {1.f, 1.25f, 1.5f, 2.f}) for (int bits = 1; bits < 1 << PARTS; ++bits) for (bool rtl : {false, true}) {
        for (int own = 0; own < 2; ++own) {
        vector<Want> want = order_of(own ? L"todo:0:3.00,song:0:0.40,clock:1:8,x:1:2,pray:1:99,todo:1:1" : L"");
        ok &= (int)want.size() == PARTS && order_text(order_of(order_text(want))) == order_text(want);
        std::erase_if(want, [&](auto& w) { return !(bits >> w.part & 1); });
        auto v = lay(r, s, want, rtl, own ? .3f : .56f, own != 0);
        bool small_ = (r.bottom - r.top) / s < 760;
        ok &= !v.empty() && (small_ ? v.size() <= want.size() : v.size() == want.size());
        for (size_t i = 0; i < v.size(); ++i) {
            auto& a = v[i].r;
            ok &= a.left >= r.left && a.right <= r.right && a.top >= r.top && a.bottom <= r.bottom && a.right - a.left > 60 && a.bottom - a.top > 30;
            for (size_t j = 0; j < i; ++j) { RECT x; ok &= !IntersectRect(&x, &a, &v[j].r) && v[i].part != v[j].part; }
        }
        }
    }
    return ok;
}
#ifdef BARQ_PROF
void test_side_edit(int n) { side_arrange(n != 0); }
void test_side(int n) { // 0: there at once, 1: as if somebody needed the screen
    for (auto& b : boards) if (n == 0) down(b, false), up(b); else down(b, true), b.free_since = 0;
}
#endif
