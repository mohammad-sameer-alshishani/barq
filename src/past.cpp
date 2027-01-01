// A time machine for windows: Barq remembers the last arrangements by itself, and one click brings the windows back to
// where they stood. Only which program and which place, no titles, thirty at most, in one small file on this PC.
#include "core.h"

namespace {
struct Spot : Place { HWND h = nullptr; };  // h: only while Barq runs, to tell two windows of one program apart
struct Moment { long long at = 0; vector<std::pair<wstring, RECT>> mons; vector<Spot> v; };
constexpr size_t MOST = 30;
}
static bool close_(const RECT& a, const RECT& b, int d = 24) { return std::abs(a.left - b.left) <= d && std::abs(a.top - b.top) <= d && std::abs(a.right - b.right) <= d && std::abs(a.bottom - b.bottom) <= d; }
static bool alike(const Spot& a, const Spot& b) { return a.key == b.key && a.mon == b.mon && a.show == b.show && (a.show != 1 || close_(a.r, b.r)); }
static bool alike(const Moment& a, const Moment& b) { // a window that moved by a finger's breadth is no other arrangement
    if (a.v.size() != b.v.size() || a.mons.size() != b.mons.size()) return false;
    for (size_t i = 0; i < a.mons.size(); ++i) if (a.mons[i].first != b.mons[i].first || !EqualRect(&a.mons[i].second, &b.mons[i].second)) return false;
    vector<bool> used(b.v.size());
    for (auto& x : a.v) {
        size_t i = 0;
        while (i < b.v.size() && (used[i] || !alike(x, b.v[i]))) ++i;
        if (i == b.v.size()) return false;
        used[i] = true;
    }
    return true;
}
namespace {
struct Keeper {
    vector<Moment> v; // the newest first
    Moment now;
    ULONGLONG since = 0;
    bool take(const Moment& m, ULONGLONG t, ULONGLONG still) { // true: there is a new one
        if (!alike(m, now)) { now = m, since = t; return false; }
        now.v = m.v; // the windows themselves may be others
        if (t - since < still || m.v.empty()) return false;
        if (!v.empty() && alike(m, v[0])) { v[0].v = m.v; return false; }
        std::erase_if(v, [&](auto& x) { return alike(x, m); }); // the same as an earlier one: it is the newest now
        v.insert(v.begin(), m);
        if (v.size() > MOST) v.resize(MOST);
        return true;
    }
};
}
static string text_of(const vector<Moment>& v) {
    wstring o;
    auto clean = [](wstring s) { for (auto& c : s) if (c == L'|' || c < 32) c = L' '; return s; };
    auto rc = [](const RECT& r) { return fmt(L"%ld,%ld,%ld,%ld", r.left, r.top, r.right, r.bottom); };
    for (auto& m : v) {
        o += fmt(L"#%lld", m.at);
        for (auto& [n, r] : m.mons) o += L"|" + clean(n) + L"," + rc(r);
        o += L"\n";
        for (auto& p : m.v) o += clean(p.key) + L"|" + clean(p.mon) + L"|" + fmt(L"%d,", p.show) + rc(p.r) + L"\n";
    }
    return utf8(o);
}
static vector<Moment> read_of(const string& s) {
    vector<Moment> v;
    for (auto& raw : split(wide(s), L'\n')) {
        auto f = split(trim(raw), L'|');
        if (f.empty()) continue;
        if (f[0][0] == L'#') {
            if (v.size() >= MOST) break;
            Moment m;
            m.at = _wtoi64(f[0].c_str() + 1);
            for (size_t i = 1; i < f.size() && i < 17; ++i) {
                RECT r;
                size_t c = f[i].find(L',');
                if (c != wstring::npos && swscanf_s(f[i].c_str() + c + 1, L"%ld,%ld,%ld,%ld", &r.left, &r.top, &r.right, &r.bottom) == 4 && r.right > r.left && r.bottom > r.top) m.mons.push_back({f[i].substr(0, c), r});
            }
            v.push_back(m);
            continue;
        }
        Spot p;
        if (v.empty() || v.back().v.size() > 200 || f.size() != 3 || swscanf_s(f[2].c_str(), L"%d,%ld,%ld,%ld,%ld", &p.show, &p.r.left, &p.r.top, &p.r.right, &p.r.bottom) != 5 || p.show < 1 || p.show > 3) continue;
        p.key = f[0], p.mon = f[1], v.back().v.push_back(p);
    }
    std::erase_if(v, [](auto& m) { return m.v.empty() || m.mons.empty(); });
    return v;
}

// ================================================================ keeping them
static Keeper kept;
static Moment undo_;
static wstring file_() { return data_dir() + L"\\past.txt"; }
static bool on_() { return cfg.b("past.on", true); }
namespace { struct PastWin; }
static PastWin* win = nullptr;
static void win_touch();
static Moment look() {
    Moment m;
    m.at = clock_now();
    for (HMONITOR q : screens_all()) { MONITORINFO mi{sizeof mi}; if (GetMonitorInfoW(q, &mi)) m.mons.push_back({mon_name(q), mi.rcMonitor}); }
    for (auto& w : wins) {
        if (lock_hides(w.h)) continue; // what lies behind the PIN is nobody's business
        Spot p;
        (Place&)p = place_of(w), p.title.clear(), p.h = w.h;
        if (!p.key.empty()) m.v.push_back(p);
    }
    return m;
}
static void save() { write_file(file_(), text_of(kept.v)), win_touch(); }
void past_changed(const string&) {
    static bool loaded = false;
    if (!on_()) { kept = {}, undo_ = {}, loaded = true, DeleteFileW(file_().c_str()), win_touch(); return; } // switched off: nothing is left of it
    if (!loaded) loaded = true, kept.v = read_of(read_file(file_()));
}
void past_tick(bool locked) {
    static unsigned n = 0;
    if (!on_() || locked || play.on || calm_on || demo) return;
    float still = 45;
#ifdef BARQ_PROF
    still = cfg.f("past.still", 45); // for tests
#endif
    if (++n % 5 && still > 5) return;
    if (kept.take(look(), GetTickCount64(), (ULONGLONG)(still * 1000))) save();
}
static void go_back(const Moment& to) { // windows that are open now go to where they were then; nothing is opened or closed
    Moment m = to; // the list may change below
    wins_refresh();
    Moment was = look();
    HWND front = fg;
    vector<const Win*> who(m.v.size());
    auto taken = [&](const Win& w) { return std::find(who.begin(), who.end(), &w) != who.end(); };
    for (size_t i = 0; i < m.v.size(); ++i) for (auto& w : wins) if (m.v[i].h && w.h == m.v[i].h && w.key == m.v[i].key) who[i] = &w;
    for (size_t i = 0; i < m.v.size(); ++i) { // others of the same program: the one that is nearest
        if (who[i]) continue;
        long long best = LLONG_MAX;
        const Win* b = nullptr;
        for (auto& w : wins) {
            if (w.key != m.v[i].key || taken(w)) continue;
            Place p = place_of(w);
            long long dx = (p.r.left + p.r.right - m.v[i].r.left - m.v[i].r.right) / 2, dy = (p.r.top + p.r.bottom - m.v[i].r.top - m.v[i].r.bottom) / 2, d = dx * dx + dy * dy + (p.mon != m.v[i].mon) * 100000000ll;
            if (d < best) best = d, b = &w;
        }
        who[i] = b;
    }
    int moved = 0, gone = 0, there = 0;
    for (size_t i = 0; i < m.v.size(); ++i) {
        if (!who[i]) { ++gone; continue; }
        Spot is;
        (Place&)is = place_of(*who[i]);
        if (alike(is, m.v[i])) ++there; else if (place_put(*who[i], m.v[i])) ++moved; else ++gone;
    }
    if (moved) undo_ = was;
    if (front && moved) activate(front);
    wstring sub = fmt(T(L"%d moved", L"\u200Fتحرّك منهم %d"), moved) + (gone ? fmt(T(L", %d not open now", L"، و %d مش مفتوحين هسا"), gone) : there ? fmt(T(L", %d were there already", L"، و %d كانوا بمكانهم"), there) : L"");
    Note n{L"", 0xE81C, fmt(T(L"The windows of %s", L"النوافذ زي الساعة %s"), clock_text((int)(m.at % 86400 / 60)).c_str()), sub};
    if (moved) note_ask(n, 7000, {{T(L"Back again", L"رجّع زي ما كان"), [] { note_drop(); if (!undo_.v.empty()) go_back(undo_); }}, {T(L"Fine", L"تمام"), note_drop, true}}, note_drop);
    else n.now = true, note_say(n, 3000);
    win_touch();
}

// ================================================================ the window
static wstring when(long long at) {
    long long d = clock_now() / 86400 - at / 86400;
    wstring t = clock_text((int)(at % 86400 / 60));
    if (d <= 0) return t;
    if (d == 1) return T(L"Yesterday ", L"مبارح ") + t;
    ULONGLONG f = (ULONGLONG)at * 10000000;
    FILETIME ft{(DWORD)f, (DWORD)(f >> 32)};
    SYSTEMTIME s{};
    wchar_t b[64]{};
    if (FileTimeToSystemTime(&ft, &s)) GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &s, L"ddd d MMM", b, 64, nullptr);
    return wstring(b) + L" " + t;
}
static void draw(Surface& u, const Moment& m, Rc box, bool big, float a = 1) { // the screens as they lie on the desk; never mirrored
    if (m.mons.empty()) return;
    RECT all = m.mons[0].second;
    for (auto& [n, r] : m.mons) UnionRect(&all, &all, &r);
    const float W = u.W(), k = std::min(box.w / (all.right - all.left), box.h / (all.bottom - all.top));
    const float bx = u.rtl ? W - box.x - box.w : box.x, ox = bx + (box.w - (all.right - all.left) * k) / 2, oy = box.y + (box.h - (all.bottom - all.top) * k) / 2;
    auto at = [&](const RECT& r) { Rc q{ox + (r.left - all.left) * k, oy + (r.top - all.top) * k, (r.right - r.left) * k, (r.bottom - r.top) * k}; if (u.rtl) q.x = W - q.x - q.w; return q; };
    const float gap = big ? 3.f : 1.5f, rad = big ? 10.f : 5.f;
    vector<const Spot*> v;
    for (auto& p : m.v) v.push_back(&p);
    auto area = [](const Spot* p) { return p->show == 3 ? 1e12 : (double)(p->r.right - p->r.left) * (p->r.bottom - p->r.top); };
    std::stable_sort(v.begin(), v.end(), [&](auto* x, auto* y) { return area(x) > area(y); }); // small ones in front, so that all can be seen
    for (auto& [n, r] : m.mons) {
        Rc s = at(r).in(gap);
        u.fill(s, rad * th.radius, fade(th.fill2, a)), u.stroke(s, rad * th.radius, fade(th.line, a));
        u.clip(s);
        float low = 0;
        for (auto* p : v) {
            if (p->mon != n) continue;
            const float is = big ? 26.f : 12.f;
            Rc i;
            if (p->show == 2) i = {s.x + 6 + low, s.b() - is * .8f - 5, is * .8f, is * .8f}, low += is * .8f + 5; // it was put away
            else {
                Rc q = p->show == 3 ? s.in(2) : at(p->r).in(1);
                u.fill(q, rad * .7f * th.radius, fade(mix(th.tint, th.text, .16f), .94f * a)), u.stroke(q, rad * .7f * th.radius, fade(mix(th.line, th.text, .25f), a));
                float z = std::min({is, q.w * .6f, q.h * .6f});
                i = {q.cx() - z / 2, q.cy() - z / 2, z, z};
            }
            if (auto* pic = icon(p->key)) u.img(pic, i, 0, a);
            else u.fill(i, i.w * .3f, fade(th.accent, .8f * a));
        }
        u.unclip();
    }
}
namespace {
struct PastWin : WinFrame {
    size_t at = 0;
    PastWin() : WinFrame(0xE81C, T(L"Time machine for windows", L"آلة الزمن للنوافذ")) {}
    void closed() override { dead = true; if (win == this) win = nullptr; icons_trim(); }
    bool key(WPARAM k) override {
        if (k == VK_LEFT || k == VK_RIGHT) { int d = (k == VK_RIGHT) == !rtl ? 1 : -1; at = (size_t)std::clamp((int)at + d, 0, std::max(0, (int)kept.v.size() - 1)), scroll = std::clamp(at * 172.f - 300, 0.f, most); return true; }
        if (k == VK_RETURN && at < kept.v.size()) return go_back(kept.v[at]), true;
        return WinFrame::key(k);
    }
    void paint() override {
        Rc r = frame_();
        auto& v = kept.v;
        if (v.empty()) {
            glyph(0xE81C, {r.x, r.y + 120, r.w, 70}, 48, fade(th.dim, .6f));
            text(on_() ? T(L"Nothing yet", L"لسا ما في إشي") : T(L"It is switched off", L"مطفية"), {r.x, r.y + 200, r.w, 30}, 17, th.text, CENTER, 650);
            text(on_() ? T(L"As soon as your windows have stood still for a moment, Barq remembers their places here.", L"أول ما نوافذك تثبت شوي، برق بيتذكر أماكنهم هون.") : T(L"Settings, Windows, places of windows.", L"الإعدادات، النوافذ، ترتيب النوافذ."), {r.x + 60, r.y + 232, r.w - 120, 44}, 13.5f, th.dim, CENTER, 400, TF_WRAP);
            return;
        }
        at = std::min(at, v.size() - 1);
        Rc big{r.x, r.y + 2, r.w, r.h - 236};
        draw(*this, v[at], big, true);
        size_t n = v[at].v.size();
        text(when(v[at].at) + (at ? L"" : T(L"  ·  the newest", L"  ·  الأحدث")), {r.x, big.b() + 6, r.w - 330, 26}, 17, th.text, LEFT, 700);
        text(n == 1 ? wstring(T(L"1 window", L"نافذة وحدة")) : fmt(T(L"%d windows", L"%d نوافذ"), (int)n), {r.x, big.b() + 32, 220, 20}, 12.5f, th.dim);
        button(id("pgo"), {r.r() - 150, big.b() + 10, 150, 38}, 0xE7A7, T(L"Go back to it", L"ارجع إلها"), [this] { if (at < kept.v.size()) go_back(kept.v[at]); }, true);
        if (!undo_.v.empty()) button(id("pun"), {r.r() - 318, big.b() + 10, 160, 38}, 0xE7A7, T(L"Before that", L"زي ما كان قبلها"), [] { go_back(undo_); });
        // the time line: now at its beginning
        Rc l{r.x, big.b() + 62, r.w, 134};
        const float cw = 172;
        most = std::max(0.f, v.size() * cw - 8 - l.w), scroll = std::min(scroll, most);
        size_t from = hits.size();
        clip(l);
        float x0 = l.x - to(id("scroll"), scroll, 22), ly = l.y + 104;
        fill({x0, ly - 1, v.size() * cw - 8, 2}, 1, th.fill2);
        for (size_t i = 0; i < v.size(); ++i) {
            Rc c{x0 + i * cw, l.y, cw - 8, l.h};
            if (c.r() < l.x || c.x > l.r()) continue;
            uint64_t k = id("past", i);
            bool me = i == at;
            Rc p{c.x, c.y + 2, c.w, 92};
            fill(p, 12 * th.radius, me ? fade(th.accent, .2f) : mix(th.fill, th.fill2, hov(k)));
            if (me) stroke(p, 12 * th.radius, th.accent, 1.6f);
            draw(*this, v[i], p.in(8, 8), false);
            float d = me ? 5.f : 3.5f;
            fill({c.cx() - d, ly - d, 2 * d, 2 * d}, d, me ? th.accent : th.dim);
            text(when(v[i].at), {c.x, ly + 8, c.w, 20}, 12, me ? th.text : th.dim, CENTER, me ? 650 : 500);
            hit(k, c, [this, i](const Ev&) { if (at == i) { if (i < kept.v.size()) go_back(kept.v[i]); } else at = i; }, CLICK, me ? T(L"Click: the windows go back to this", L"اكبس: النوافذ بترجع لهيك") : T(L"Look at it", L"شوفها"));
        }
        unclip(), trim_hits(from, l);
        if (most > 0) { float w_ = std::max(30.f, l.w * l.w / (l.w + most)); fill({l.x + (l.w - w_) * scroll / most, l.b() + 4, w_, 4}, 2, th.fill2); }
        text(T(L"Only programs and places, no titles, at most thirty. All of it stays on this PC.", L"بس البرامج وأماكنها، بدون عناوين، وأكثر إشي ثلاثين. وكله بضل على جهازك."), {r.x, r.b() - 20, r.w - 170, 20}, 12, th.dim);
        button(id("pclr"), {r.r() - 150, r.b() - 28, 150, 30}, 0, T(L"Forget them all", L"انساهم كلهم"), [] { kept.v.clear(), undo_ = {}, DeleteFileW(file_().c_str()), win_touch(); });
    }
};
}
static void win_touch() { if (win) win->touch(); }
void past_open() {
    if (!win) win = new PastWin, win->start(860, 640, T(L"Time machine for windows", L"آلة الزمن للنوافذ"));
    win->at = 0, win->show(true), activate(win->h);
}
void past_rows(Surface& u, Rows& s) {
    s.sw(T(L"Remember the last arrangements by itself", L"تذكّر آخر الترتيبات لحاله"), T(L"Changes nothing until you go back to one. Only programs and places; off deletes them", L"ما بيغيّر إشي لحد ما ترجع لواحد. بس البرامج وأماكنها، والإطفاء بيمسحهم"), "past.on", true);
    if (cfg.b("past.on", true)) u.button(id("pastopen"), {s.x, s.y + 2, 260, 38}, 0xE81C, T(L"Open the time machine", L"افتح آلة الزمن"), [] { past_open(); }), s.y += 50;
}

bool selftest_past() {
    auto w = [](const wchar_t* k, int x, int y, int ww, int hh, int show = 1) { Spot p; p.key = k, p.mon = L"\\\\.\\DISPLAY1", p.show = show, p.r = {x, y, x + ww, y + hh}; return p; };
    auto m = [&](long long at, vector<Spot> v) { Moment q; q.at = at, q.mons = {{L"\\\\.\\DISPLAY1", {0, 0, 1920, 1080}}, {L"\\\\.\\DISPLAY2", {-1080, 0, 0, 1920}}}, q.v = v; return q; };
    Keeper k;
    Moment a = m(1, {w(L"c:\\a.exe", 0, 0, 800, 600), w(L"c:\\b.exe", 800, 0, 800, 600)}), b = m(2, {w(L"c:\\b.exe", 100, 0, 800, 600), w(L"c:\\a.exe", 0, 0, 800, 600)}), a2 = m(3, {w(L"c:\\b.exe", 810, 5, 800, 600), w(L"c:\\a.exe", 0, 0, 800, 600)});
    bool ok = !k.take(a, 1000, 45000) && !k.take(a, 40000, 45000) && k.take(a, 47000, 45000) && !k.take(a, 90000, 45000) && k.v.size() == 1; // once, after a while
    ok &= !k.take(a2, 95000, 45000) && !k.take(a2, 200000, 45000) && k.v.size() == 1;                  // a little moved, another order: the same
    ok &= !k.take(b, 201000, 45000) && !k.take(a, 202000, 45000) && !k.take(b, 203000, 45000) && !k.take(b, 230000, 45000) && k.take(b, 249000, 45000) && k.v.size() == 2 && k.v[0].at == 2; // while they are being moved nothing is kept
    ok &= !k.take(a2, 250000, 45000) && k.take(a2, 296000, 45000) && k.v.size() == 2 && k.v[0].at == 3;   // the first again: not twice in the list
    ok &= !k.take(m(9, {}), 300000, 45000) && !k.take(m(9, {}), 400000, 45000);
    for (int i = 0; i < 50; ++i) k.take(m(100 + i, {w(L"x", i * 50, 0, 100, 100)}), 1000000 + i * 100000, 45000), k.take(m(100 + i, {w(L"x", i * 50, 0, 100, 100)}), 1050000 + i * 100000, 45000);
    ok &= k.v.size() == MOST && k.v[0].at == 149;
    a.v[0].title = L"secret", a.v[1].show = 3;
    string t = text_of({a, b});
    auto r = read_of(t);
    ok &= t.find("secret") == string::npos && r.size() == 2 && r[0].at == 1 && r[0].mons.size() == 2 && r[0].mons[1].second.left == -1080 && r[0].v.size() == 2 && r[0].v[1].show == 3 && alike(r[1], b) && !alike(r[0], r[1]);
    return ok && read_of("").empty() && read_of("rubbish\n#5\n#6|x,1,2,3\na|b|9,1,2,3,4\n").empty() && read_of(string(3000, '#')).empty();
}
#ifdef BARQ_PROF
void test_past(int n) { // -1 the state as a file, 0 and up: back to that one, 99 before that
    if (n == 99) go_back(undo_);
    else if (n >= 0 && n < (int)kept.v.size()) go_back(kept.v[n]);
    else write_file(data_dir() + L"\\pastnow.txt", text_of(kept.v));
}
#endif
