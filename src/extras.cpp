// Cards on the desktop, the calm screen, glass behind other programs, the monitor over games.
#include "core.h"
#include <powrprof.h>

const vector<Kind> card_kinds = {
    {L"clock", L"Clock", L"الساعة", 0xE823},      {L"date", L"Calendar", L"التقويم", 0xE787},  {L"weather", L"Weather", L"الطقس", 0xE706},
    {L"system", L"This PC", L"حالة الجهاز", 0xE9D9}, {L"todo", L"To do", L"المهام", 0xE73E}, {L"music", L"Music", L"الموسيقى", 0xE8D6},
    {L"pray", L"Prayer times", L"مواقيت الصلاة", 0xE823}, {L"zikr", L"Remembrance and beads", L"أذكار ومسبحة", 0xE734}, {L"soon", L"Days that are coming", L"مناسبات جاية", 0xE787},
    {L"note", L"Note", L"ورقة ملاحظات", 0xE70B}, {L"hours", L"Weather hour by hour", L"الطقس ساعة بساعة", 0xE706},
    {L"habit", L"Habits", L"عادات", 0xE73E}, {L"quran", L"Daily portion of the Quran", L"وِرد القرآن", 0xE736},
    {L"photo", L"Photos", L"صور", 0xEB9F},
    {L"hands", L"Clock with hands", L"ساعة بعقارب", 0xE823}, {L"thin", L"Large thin clock", L"ساعة كبيرة رفيعة", 0xE823}, {L"bold", L"Large bold clock", L"ساعة كبيرة عريضة", 0xE823},
    {L"words", L"The time in Arabic words", L"الساعة بالكلمات", 0xE8D2}, {L"quiet", L"Both dates and the moon", L"التاريخين والقمر", 0xE787}, {L"days", L"Countdown to an occasion", L"عدّاد لمناسبة", 0xE787}, {L"cities", L"The time in other cities", L"الوقت بمدن ثانية", 0xE774},
};

// ================================================================ cards
// Settings: "kind:x:y:size" for each card, x and y in screen pixels. A note has its number at the end.
static std::map<wstring, wstring> notes_new; // not on the disk yet
void notes_save() {
    for (auto& [n, t] : notes_new) write_file(data_dir() + L"\\note-" + n + L".txt", utf8(t));
    notes_new.clear();
}
wstring note_read(const wstring& n) { if (auto i = notes_new.find(n); i != notes_new.end()) return i->second; return wide(read_file(data_dir() + L"\\note-" + n + L".txt")); }
void note_write(const wstring& n, const wstring& t) { notes_new[n] = t, SetTimer(host, 91, 900, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), notes_save(); }); }
struct Card : Surface {
    Card() { stays = true; }
    wstring kind;
    int index = 0;
    float zoom = 1;
    POINT grab{};
    bool moved = false;
    wstring number; // of a note
    Edit note;
    static SIZE base(const wstring& k) {
        if (SIZE z; daily_size(k, z) || photo_size(k, z) || also_size(k, z)) return z;
        if (k == L"clock") return {340, 170};
        if (k == L"date") return {190, 190};
        if (k == L"weather") return {340, 190};
        if (k == L"system") return {340, 170};
        if (k == L"todo") return {300, 236};
        if (k == L"pray") return {340, 190};
        if (k == L"zikr") return {340, 200};
        if (k == L"soon") return {340, 176};
        if (k == L"note") return {290, 290};
        return {340, 130};
    }
    LRESULT message(UINT m, WPARAM, LPARAM l, bool& done) override {
        if (m == WM_WINDOWPOSCHANGING) { // cards stay under every window
            auto* p = (WINDOWPOS*)l;
            if (!(p->flags & SWP_NOZORDER)) p->hwndInsertAfter = arranging && arrange_tab == 2 ? HWND_TOPMOST : HWND_BOTTOM;
            done = true;
        }
        if (m == WM_KILLFOCUS && focus) focus = nullptr, touch();
        return 0;
    }
    void store() {
        if (arranging) arrange_step();
        auto v = cfg.list("cards", L"", L';');
        if (index < (int)v.size()) v[index] = fmt(L"%s:%d:%d:%.2f", kind.c_str(), px, py, zoom) + (number.empty() ? L"" : L":" + number), cfg.v["cards"] = L"", cfg.setlist("cards", v, L';');
    }
    void lean(int& x, int& y); // towards the edges of the other cards
    void mouse(const Ev& e) {
        if (e.kind == DOWN) { grab = mouse_of(*this), grab.x -= px, grab.y -= py, moved = false; }
        else if (e.kind == DRAG) {
            POINT p = mouse_of(*this);
            int nx = p.x - grab.x, ny = p.y - grab.y;
            if (!moved && std::abs(nx - px) + std::abs(ny - py) < 6) return;
            moved = true, mon = MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
            nx = nx / 10 * 10, ny = ny / 10 * 10; // a grid of ten pixels
                if (arranging) lean(nx, ny);
                place(nx, ny, pw, ph);
        } else if (e.kind == UP) { if (moved) store(); }
        else if (e.kind == RCLICK) {
            int c = popup(host, e.screen, {{1, T(L"Larger", L"أكبر")}, {2, T(L"Smaller", L"أصغر")}, {0, L""}, {3, T(L"Remove this card", L"إزالة الكرت")}, {5, T(L"Arrange by dragging", L"تعديل بالسحب")}, {4, T(L"Card settings", L"إعدادات الكروت")}});
            if (c == 1 || c == 2) zoom = std::clamp(zoom + (c == 1 ? .15f : -.15f), .7f, 2.2f), store();
            if (c == 3) { auto v = cfg.list("cards", L"", L';'); if (index < (int)v.size()) v.erase(v.begin() + index), cfg.setlist("cards", v, L';'); }
            if (c == 4) settings_open(L"cards");
            if (c == 5) arrange_open(2);
        } else if (e.kind == WHEEL) { if (kind == L"music") media_step(-e.wheel); }
        else if (e.kind == CLICK && !moved) {
            if (kind == L"music") { if (media.any && (e.x < 112 || e.y < 80)) song_go(); else media_cmd(0); } // the picture and the name: to who plays it
            else if (kind == L"system") tasks_open();
            else if (kind == L"pray") settings_open(L"pray");
            else if (kind == L"soon") settings_open(L"days");
            else if (kind == L"zikr") zikr_next();
            else if (kind == L"note" || kind == L"todo") focus = &note;
            else if (daily_click(kind) || photo_click(kind) || also_click(kind)) {}
            else panel_open(L"home", {px, py, px + pw, py + ph}, mon);
        }
    }
    void paint() override {
        SIZE z = base(kind);
        Rc r{4, 4, (float)z.cx - 8, (float)z.cy - 8};
        float alpha_ = cfg.f("cards.glass", 1);
        if (alpha_ > .05f && !also_glass(kind)) glass(r, 26 * th.radius);
        hit(id("card"), {0, 0, W(), H()}, [this](const Ev& e) { mouse(e); }, CLICK | RCLICK | DOWN | DRAG | UP | WHEEL);
        if (daily_card(*this, kind, r) || photo_card(*this, kind, r) || also_card(*this, kind, r)) {
            SIZE now = base(kind);
            if (std::abs(now.cy * s - ph) > 2) ui([this] { if (std::find(surfaces.begin(), surfaces.end(), this) != surfaces.end()) place(px, py, pw, (int)(base(kind).cy * s)); }); // one line more or less
        } else if (kind == L"clock") {
            text(time_text(), {r.x, r.y + 18, r.w, 92}, 80, th.text, CENTER, 600);
            text(date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM"), {r.x, r.y + 112, r.w, 26}, 16, th.dim, CENTER, 500);
        } else if (kind == L"date") {
            text(date_text(L"MMMM"), {r.x, r.y + 18, r.w, 24}, 16, th.accent, CENTER, 700);
            text(date_text(L"d"), {r.x, r.y + 40, r.w, 88}, 76, th.text, CENTER, 600);
            bool hj = hijri_on();
            text(date_text(L"dddd"), {r.x, r.y + (hj ? 122 : 132), r.w, 24}, 15, th.dim, CENTER, 500);
            if (hj) text(hijri_text(true), {r.x, r.y + 145, r.w, 22}, 13, th.accent, CENTER, 600);
        } else if (kind == L"weather") {
            if (!weather.ok) { text(T(L"Looking at the sky...", L"بشوف الجو..."), r, 14, th.dim, CENTER); return; }
            emoji(weather_emoji(weather.code, weather.day), {r.x + 18, r.y + 14, 60, 60}, 42);
            text(fmt(L"%.0f°", weather.t), {r.x + 90, r.y + 10, 110, 60}, 46, th.text, LEFT, 600);
            text(weather.city, {r.x + 170, r.y + 18, r.w - 190, 24}, 15, th.text, RIGHT, 600);
            text(weather_text(weather.code), {r.x + 170, r.y + 42, r.w - 190, 22}, 13, th.dim, RIGHT);
            int n = std::min(5, (int)weather.days.size() - 1);
            float cw = (r.w - 24) / std::max(1, n);
            for (int i = 0; i < n; ++i) {
                auto& d = weather.days[i + 1];
                float x = r.x + 12 + i * cw;
                text(d.name, {x, r.y + 88, cw, 18}, 12, th.dim, CENTER);
                emoji(weather_emoji(d.code, true), {x, r.y + 106, cw, 28}, 18);
                text(fmt(L"%.0f°", d.hi), {x, r.y + 134, cw, 18}, 13, th.text, CENTER, 600);
                text(fmt(L"%.0f°", d.lo), {x, r.y + 151, cw, 16}, 11.5f, th.dim, CENTER);
            }
        } else if (kind == L"system") {
            struct { const wchar_t* n; float v; wstring s; } q[3] = {{T(L"CPU", L"المعالج"), stats.cpu, fmt(L"%.0f%%", stats.cpu * 100)}, {T(L"Memory", L"الرام"), stats.ram, fmt(L"%.0f%%", stats.ram * 100)}, {L"C:", 0, L""}};
            for (auto& d : stats.disks) if (d.letter == L'C') q[2].v = (float)(1 - d.free_ / d.total), q[2].s = size_text(d.free_);
            for (int i = 0; i < 3; ++i) {
                float cx = r.x + r.w * (i + .5f) / 3;
                ring(cx, r.y + 66, 36, 8, q[i].v, q[i].v > .9f ? rgb(0xff6b6b) : th.accent, th.fill2);
                text(q[i].s, {cx - 50, r.y + 54, 100, 24}, i == 2 ? 12.f : 15.f, th.text, CENTER, 700);
                text(q[i].n, {cx - 50, r.y + 116, 100, 24}, 13, th.dim, CENTER, 500);
            }
        } else if (kind == L"todo") {
            text(T(L"To do", L"المهام"), {r.x + 20, r.y + 14, r.w - 40, 26}, 17, th.text, LEFT, 700);
            if (todos.empty()) text(T(L"All done.", L"كله خالص."), {r.x + 20, r.y + 46, r.w - 40, 40}, 13, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
            field(id("tnew"), {r.x + 14, r.b() - 46, r.w - 28, 34}, note, T(L"Add something and press Enter", L"أضف مهمة واكبس Enter"), 0xE710);
            for (int i = 0; i < std::min(4, (int)todos.size()); ++i) {
                float y = r.y + 44 + i * 33.f;
                Rc b{r.x + 20, y + 5, 18, 18};
                fill(b, 6, todos[i].done ? th.accent : th.fill2);
                if (todos[i].done) glyph(0xE73E, b, 10, th.on_accent);
                text(todos[i].t, {r.x + 48, y, r.w - 66, 28}, 14, todos[i].done ? th.dim : th.text);
                hit(id("t", i), {r.x + 12, y, 34, 28}, [i](const Ev&) { if (i < (int)todos.size()) todos[i].done = !todos[i].done, todos_save(), panels_touch(), cards_tick(true); });
            }
        } else if (kind == L"music") {
            Rc a{r.x + 16, r.y + 16, 90, 90};
            if (media.art) img(media.art.Get(), a, 18 * th.radius);
            else fill(a, 18 * th.radius, th.fill2), glyph(0xE8D6, a, 30, th.dim);
            text(media.any ? media.title : T(L"Nothing is playing", L"ما في إشي شغّال"), {a.r() + 16, r.y + 28, r.w - 138, 26}, 16, th.text, LEFT, 650);
            text(media.artist, {a.r() + 16, r.y + 54, r.w - 138, 22}, 13.5f, th.dim);
            if (media.any) glyph(media.playing ? 0xE769 : 0xE768, {a.r() + 12, r.y + 80, 26, 22}, 14, th.accent);
            if (tunes.size() > 1) {
                int at = 0;
                for (size_t i = 0; i < tunes.size(); ++i) if (tunes[i].key == media.key) at = (int)i;
                dots(r.r() - 11, r.cy(), (int)tunes.size(), at);
            }
        } else if (kind == L"pray") {
            if (!pray_ready()) { text(T(L"Click to choose your town", L"اكبس لتختار مدينتك"), r, 14, th.dim, CENTER); return; }
            PrayNow p = pray_now();
            int one = p.stage ? p.cur : p.next, iq = iqama_at(p, one); // from the call until the iqamah it stays with this prayer
            bool soon = p.stage || p.left < 900;
            text(p.stage == 1 ? T(L"Time for the call", L"حان وقت الأذان") : p.stage == 3 ? T(L"The prayer begins", L"حان وقت الإقامة") : fast_now().what ? fast_words(fast_now()) : hijri_on() ? hijri_text(true) : T(L"Next prayer", L"الصلاة الجاية"), {r.x + 20, r.y + 13, 170, 20}, 12.5f, p.stage == 1 || p.stage == 3 ? th.accent : th.dim, LEFT, 500);
            text(pray_name(one, p.stage || one), {r.x + 20, r.y + 31, 170, 40}, 29, th.text, LEFT, 650);
            text(clock_text(p.m[one]), {r.r() - 160, r.y + 9, 140, 40}, 29, soon ? th.accent : th.text, RIGHT, 600);
            text(p.stage == 1 && iq >= 0 ? T(L"iqamah in ", L"باقي للإقامة ") + span_text(p.togo) : p.stage == 1 ? L"" : pray_words(p), {r.r() - 170, r.y + 48, 150, 20}, 13, th.accent, RIGHT, 600);
            wstring at_iq = iq < 0 ? L"" : T(L"iqamah ", L"الإقامة ") + clock_text(iq);
            float iw = iq < 0 ? 0 : tw(at_iq, 12, 600) + 10;
            if (iq >= 0) text(at_iq, {r.r() - 20 - iw, r.y + 73, iw, 20}, 12, th.dim, RIGHT, 600);
            Rc b{r.x + 20, r.y + 81, r.w - 40 - iw, 5};
            fill(b, 3, th.fill2), fill({b.x, b.y, std::max(5.f, b.w * (p.stage ? p.done : p.part)), b.h}, 3, th.accent);
            float cw = (r.w - 20) / 6;
            for (int i = 0; i < 6; ++i) {
                Rc c{r.x + 10 + i * cw, r.y + 101, cw, 66};
                bool on = i == one;
                if (on) fill(c.in(2, 0), 13 * th.radius, th.accent);
                text(pray_name(i), {c.x, c.y + 10, c.w, 20}, 11.5f, on ? th.on_accent : th.dim, CENTER, on ? 650 : 400);
                text(clock_text(p.m[i]), {c.x, c.y + 32, c.w, 22}, 13.5f, on ? th.on_accent : i == 1 ? th.dim : th.text, CENTER, 650);
            }
        } else if (kind == L"zikr") {
            wstring head_, z = zikr_text(head_);
            text(head_, {r.x + 20, r.y + 12, r.w - 40, 20}, 12.5f, th.accent, LEFT, 650);
            text(z, {r.x + 20, r.y + 34, r.w - 40, 86}, z.size() > 60 ? 16.f : 19.f, th.text, CENTER, 600, TF_WRAP);
            Beads c = beads();
            Rc q{r.x + 12, r.y + 126, r.w - 24, 54};
            uint64_t k = id("bead"), kz = id("bead0");
            fill(q, 17 * th.radius, mix(th.fill, th.fill2, hov(k)));
            ring(q.x + 29, q.cy(), 17, 4, to(id("bn"), (float)c.n / c.of, 26), th.accent, th.fill2);
            text(std::to_wstring(c.n), {q.x + 9, q.y, 40, q.h - 1}, 13, th.text, CENTER, 700);
            text(c.word, {q.x + 60, q.y + 7, 130, 22}, 15, th.text, LEFT, 650);
            text(fmt(L"اليوم %d", c.today), {q.x + 60, q.y + 28, 130, 18}, 12, th.dim);
            hit(k, q, [](const Ev&) { beads_count(1); });
            iconbtn(kz, {q.r() - 44, q.y + 10, 34, 34}, 0xE72C, [] { beads_count(0); }, T(L"Start over", L"من الأول"), 12);
        } else if (kind == L"soon") {
            auto v = soon_list();
            if (v.empty()) { text(T(L"Click to add a day you look forward to", L"اكبس لتضيف مناسبة بتستناها"), r.in(20, 0), 14, th.dim, CENTER, 400, TF_WRAP); return; }
            auto& a = v[0];
            emoji(a.emo, {r.x + 18, r.y + 18, 54, 54}, 36);
            text(a.name, {r.x + 84, r.y + 16, r.w - 190, 28}, 19, th.text, LEFT, 650);
            wchar_t d[64];
            GetDateFormatEx(ar ? L"ar-JO" : L"en-GB", 0, &a.day, ar ? L"dddd، d MMMM" : L"ddd, d MMMM", d, 64, nullptr);
            text(d, {r.x + 84, r.y + 45, r.w - 170, 20}, 12.5f, th.dim);
            text(a.days > 1 ? std::to_wstring(a.days) : wstring(T(a.days ? L"1" : L"0", a.days ? L"1" : L"0")), {r.r() - 106, r.y + 8, 88, 44}, 34, th.accent, RIGHT, 700);
            text(a.days == 0 ? T(L"today", L"اليوم") : a.days == 1 ? T(L"day", L"يوم") : ar && a.days > 10 ? L"يوم" : T(L"days", L"أيام"), {r.r() - 106, r.y + 47, 88, 20}, 12.5f, th.dim, RIGHT);
            for (int i = 1; i < std::min(3, (int)v.size()); ++i) {
                float y = r.y + 86 + (i - 1) * 38.f;
                fill({r.x + 12, y, r.w - 24, 34}, 11 * th.radius, th.fill);
                emoji(v[i].emo, {r.x + 18, y, 34, 34}, 15);
                text(v[i].name, {r.x + 58, y, r.w - 190, 33}, 13.5f, th.text, LEFT, 500), text(days_text(v[i].days), {r.r() - 136, y, 112, 33}, 12.5f, th.dim, RIGHT);
            }
        } else if (kind == L"note") {
            static const unsigned paper[] = {0, 0xffd95e, 0xff9ec7, 0x8fe0a8, 0x8cc8ff};
            int n = std::clamp((int)cfg.f("note.paper", 0), 0, 4);
            if (n) fill(r, 26 * th.radius, rgb(paper[n], .94f));
            Col c = n ? rgb(0x24211a) : th.text;
            for (int i = -1; i <= 1; ++i) fill({r.cx() - 2 + i * 9.f, r.y + 12, 4, 4}, 2, fade(c, .35f)); // here it is held
            area(id("note"), {r.x + 18, r.y + 28, r.w - 36, r.h - 44}, note, T(L"Write here...", L"اكتب هون..."), cfg.f("note.size", 16), c);
        }
        if (arranging) loose(r);
    }
    float scale_() { // never wider than the screen, an upright one is narrow
        MONITORINFO mi{sizeof mi};
        float k = dpi_of(mon) * zoom;
        return GetMonitorInfoW(mon, &mi) ? std::min(k, (mi.rcMonitor.right - mi.rcMonitor.left) / (float)base(kind).cx) : k;
    }
    void loose(Rc r) { // while arranging: all of it can be taken, nothing inside is pressed
        stroke(r.in(.75f), 26 * th.radius, fade(th.accent, .7f), 1.5f);
        hit(id("loose"), {0, 0, W(), H()}, [this](const Ev& e) { mouse(e); }, DOWN | DRAG | UP | RCLICK);
        bool real = rtl;
        rtl = false; // the corners are where they are, in Arabic as well
        Rc g{W() - 30, H() - 30, 24, 24};
        uint64_t k = id("size");
        fill(g, 12, mix(rgb(0x3a3a44), th.accent, hov(k))), glyph(0xE740, g, 11, rgb(0xffffff));
        hit(k, g.in(-4), [this](const Ev& e) {
            if (e.kind == DOWN) moved = false;
            else if (e.kind == DRAG) {
                float d = dpi_of(mon), want = std::clamp(std::round(mx * s / (base(kind).cx * d) * 20) / 20, .7f, 2.2f);
                if (want == zoom) return;
                zoom = want, s = scale_(), moved = true;
                place(px, py, (int)(base(kind).cx * s), (int)(base(kind).cy * s));
            } else if (moved) store();
        }, DOWN | DRAG | UP, T(L"Size", L"الحجم"));
        arrange_badge(*this, id("away"), 6, 6, [n = index] { auto v = cfg.list("cards", L"", L';'); if (n < (int)v.size()) v.erase(v.begin() + n), cfg.setlist("cards", v, L';'); });
        rtl = real;
    }
};
static vector<Card*> cards;
void Card::lean(int& x, int& y) {
    int bx = 13, by = 13, x0 = x, y0 = y, gap = (int)(4 * s);
    auto near_ = [](int want, int from, int& best, int& out) { if (std::abs(want - from) < best) best = std::abs(want - from), out = want; };
    for (auto* c : cards) {
        if (c == this || c->mon != mon) continue;
        near_(c->px, x0, bx, x), near_(c->px + c->pw - pw, x0, bx, x), near_(c->px + c->pw + gap, x0, bx, x), near_(c->px - pw - gap, x0, bx, x);
        near_(c->py, y0, by, y), near_(c->py + c->ph - ph, y0, by, y), near_(c->py + c->ph + gap, y0, by, y), near_(c->py - ph - gap, y0, by, y);
    }
}
void card_add(const wstring& kind, const POINT* at) {
    auto v = cfg.list("cards", L"", L';');
    RECT r;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
    int n = (int)v.size(), x = r.right - 380 - (n / 4) * 360, y = r.top + 30 + (n % 4) * 200; // each new one a little further down
    if (at) {
        SIZE z = Card::base(kind);
        float s = dpi_of(MonitorFromPoint(*at, MONITOR_DEFAULTTONEAREST));
        x = (int)(at->x - z.cx * s / 2) / 10 * 10, y = (int)(at->y - z.cy * s / 2) / 10 * 10;
    }
    wstring e = kind + fmt(L":%d:%d:1", x, y);
    if (kind == L"note") { // the lowest free number: a note that was removed comes back with its text
        int k = 1;
        auto taken = [&] { for (auto& q : v) if (auto f = split(q, L':'); f[0] == L"note" && (f.size() > 4 ? _wtoi(f[4].c_str()) : 1) == k) return true; return false; };
        while (taken()) ++k;
        e += fmt(L":%d", k);
    }
    v.push_back(e), cfg.setlist("cards", v, L';');
    if (!cfg.b("cards.on", true)) cfg.set("cards.on", true);
}
void cards_arrange() { // in front of everything while they are arranged, at the bottom again afterwards
    for (auto* c : cards) SetWindowPos(c->h, arranging && arrange_tab == 2 ? HWND_TOPMOST : HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE), c->touch();
}
void cards_build() {
    if (demo) return;
    notes_save();
    for (auto* c : cards) c->hide(), c->dead = true;
    cards.clear();
    if (!cfg.b("cards.on", true) || cfg.s("cards").find(L"photo:") == wstring::npos) photo_gone();
    if (!cfg.b("cards.on", true)) return;
    int n = 0;
    for (auto& e : cfg.list("cards", L"", L';')) {
        auto f = split(e, L':');
        int at = n++;
        if (f.size() < 3) continue;
        auto* c = new Card;
        c->kind = f[0], c->index = at, c->zoom = f.size() > 3 ? (float)_wtof(f[3].c_str()) : 1, c->rtl = f[0] == L"zikr" || f[0] == L"quran" || (ar && f[0] != L"system" && f[0] != L"note");
        if (f[0] == L"note") {
            c->number = f.size() > 4 ? std::to_wstring(_wtoi(f[4].c_str())) : L"1", c->focusable = c->quiet = true;
            wstring t = wide(read_file(data_dir() + L"\\note-" + c->number + L".txt"));
            std::erase(t, L'\r'), c->note.put(t);
            c->note.changed = [c] { notes_new[c->number] = c->note.t; SetTimer(host, 91, 900, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i), notes_save(); }); };
        }
        if (f[0] == L"todo") {
            c->focusable = c->quiet = true;
            c->note.enter = [c] {
                wstring t = trim(c->note.t);
                if (!t.empty()) todos.insert(todos.begin(), {t, false}), c->note.put(L""), todos_save(), panels_touch(), cards_tick(true);
            };
        }
        POINT p{_wtoi(f[1].c_str()), _wtoi(f[2].c_str())};
        SIZE z = Card::base(f[0]);
        c->mon = MonitorFromPoint({p.x + z.cx / 2, p.y + z.cy / 2}, MONITOR_DEFAULTTONEAREST);
        c->s = c->scale_();
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(c->mon, &mi); // a screen that is gone must not take its cards along
        int w = (int)(z.cx * c->s), h = (int)(z.cy * c->s);
        p.x = std::clamp(p.x, mi.rcMonitor.left, std::max(mi.rcMonitor.left, mi.rcMonitor.right - w)), p.y = std::clamp(p.y, mi.rcMonitor.top, std::max(mi.rcMonitor.top, mi.rcMonitor.bottom - h));
        c->create(false);
        c->place(p.x, p.y, w, h);
        c->show();
        SetWindowPos(c->h, HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        cards.push_back(c);
    }
    if (arranging) arrange_front();
}
void cards_tick(bool minute) {
    static ULONGLONG stats_at;
    ULONGLONG now = GetTickCount64();
    bool st = now - stats_at > 3900;
    if (st) stats_at = now;
    for (auto* c : cards)
        if (minute || c->kind == L"music" || (st && c->kind == L"system") || also_second(c->kind)) c->touch();
}

// ================================================================ the calm screen
bool calm_on = false;
static ULONGLONG calm_since;
struct Calm : Surface {
    bool main = false;
    void paint() override {
        const bool black = oled_black(mon);
        if (black) fill({0, 0, W(), H()}, 0, rgb(0));
        else glass({-40, -40, W() + 80, H() + 80}, 0), fill({0, 0, W(), H()}, 0, rgb(0, .22f));
        if (!main) return;
        const P2 far_ = oled_wander(mon, W() * .22f, H() * .22f);
        const Rc all{far_.x, far_.y, W(), H()}; // everything goes together
        Col w = rgb(0xffffff, .97f), d = rgb(0xffffff, .72f);
        text(time_text(), {all.x, all.y + H() * .30f, W(), 170}, 150, w, CENTER, 600);
        text(date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM") + (hijri_on() ? L"  ·  " + hijri_text(false) : L""), {all.x, all.y + H() * .30f + 168, W(), 40}, 26, d, CENTER, 500);
        float y = all.y + H() * .30f + 236;
        if (weather.ok) {
            wstring t = fmt(L"%.0f°  ", weather.t) + weather_text(weather.code) + L" · " + weather.city;
            float tw_ = tw(t, 18, 500);
            emoji(weather_emoji(weather.code, weather.day), {all.cx() - tw_ / 2 - 40, y, 32, 32}, 22);
            text(t, {all.cx() - tw_ / 2, y, tw_ + 4, 32}, 18, d, LEFT, 500);
        }
        if (media.any && media.playing) {
            float tw_ = std::min(400.f, std::max(tw(media.title, 17, 650), tw(media.artist, 14))), x = all.cx() - (tw_ + 74) / 2;
            y += 70;
            img(media.art.Get(), {x, y, 58, 58}, 14);
            text(media.title, {x + 74, y + 6, tw_ + 4, 24}, 17, w, LEFT, 650), text(media.artist, {x + 74, y + 30, tw_ + 4, 22}, 14, d);
        }
    }
    LRESULT message(UINT m, WPARAM, LPARAM, bool&) override {
        static POINT was;
        POINT p;
        GetCursorPos(&p);
        if (m == WM_MOUSEMOVE && calm_on && GetTickCount64() - calm_since > 700 && std::abs(p.x - was.x) + std::abs(p.y - was.y) > 4) calm_end();
        if (m == WM_LBUTTONDOWN || m == WM_KEYDOWN || m == WM_RBUTTONDOWN) calm_end();
        if (m == WM_MOUSEMOVE) was = p;
        return 0;
    }
    void closed() override { dead = true; }
};
static vector<Calm*> calms;
static void calm_begin() {
    calm_on = true, calm_since = GetTickCount64();

    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT r, LPARAM) -> BOOL {
        auto* c = new Calm;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        c->mon = m, c->s = dpi_of(m), c->main = mi.dwFlags & MONITORINFOF_PRIMARY || !cfg.b("calm.main", true);
        c->create(true);
        c->place(r->left, r->top, r->right - r->left, r->bottom - r->top);
        c->show(true);
        c->offy = 0;
        calms.push_back(c);
        return TRUE;
    }, 0);
    shell_full_screen();
}
void calm_start() { if (!calm_on) calm_begin(); }
void calm_end() {
    if (!calm_on) return;
    calm_on = false;
    for (auto* c : calms) c->hide(true);
    calms.clear();
    shell_full_screen();
}
void calm_tick() {
    static wstring was;
    LASTINPUTINFO li{sizeof li};
    GetLastInputInfo(&li);
    DWORD idle = GetTickCount() - li.dwTime;
    if (calm_on) {
        if (idle < 900 && GetTickCount64() - calm_since > 1500) return calm_end();
        if (wstring n = time_text(); n != was) { was = n; for (auto* c : calms) c->touch(); }
        return;
    }
    bool now = cfg.v.count("calm.now");
    if (now) cfg.v.erase("calm.now");
    if (!now) {
        if (!cfg.b("calm.on", true) || idle < cfg.f("calm.min", 5) * 60000) return;
        ULONG st = 0; // a film, a call or a game keeps the screen on, and keeps us away as well
        CallNtPowerInformation(SystemExecutionState, nullptr, 0, &st, sizeof st);
        if (st & ES_DISPLAY_REQUIRED) return;
        QUERY_USER_NOTIFICATION_STATE q;
        if (SUCCEEDED(SHQueryUserNotificationState(&q)) && (q == QUNS_BUSY || q == QUNS_RUNNING_D3D_FULL_SCREEN || q == QUNS_PRESENTATION_MODE)) return;
    }
    calm_begin();
}

// ================================================================ a word over a game
struct Banner : Surface {
    wstring emo, title, sub;
    void paint() override {
        Rc r = Rc{0, 0, W(), H()}.in(4);
        fill(r, r.h / 2 * th.radius, rgb(0x0b0b10, .9f)), stroke(r, r.h / 2 * th.radius, rgb(0xffffff, .12f));
        emoji(emo.c_str(), {r.x + 14, r.y, 40, r.h}, 24);
        text(title, {r.x + 62, r.y + 9, r.w - 80, 24}, 16, rgb(0xffffff), LEFT, 650), text(sub, {r.x + 62, r.y + 32, r.w - 80, 20}, 13, rgb(0xffffff, .7f));
    }
};
static Banner* banner = nullptr;
void banner_show(const wchar_t* emo, const wstring& title, const wstring& sub, int ms, bool always) {
    if (demo) return;
    HMONITOR m = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY);
    if (!always && !calm_on && !full_screen(m)) return; // the island is there and tells it
    if (!banner) banner = new Banner, banner->through = true, banner->create(true); // clicks go through, the game keeps the keyboard
    banner->emo = emo, banner->title = title, banner->sub = sub, banner->rtl = ar, banner->mon = m, banner->s = dpi_of(m);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(m, &mi);
    int w = (int)((std::max(banner->tw(title, 16, 650), banner->tw(sub, 13)) + 100) * banner->s), h = (int)(68 * banner->s);
    banner->place((mi.rcMonitor.left + mi.rcMonitor.right - w) / 2, mi.rcMonitor.top + (int)((always ? 70 : 26) * banner->s), w, h);
    banner->show(true);
    SetWindowPos(banner->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    SetTimer(host, 92, ms, [](HWND h, UINT, UINT_PTR i, DWORD) { KillTimer(h, i); if (banner) banner->hide(true); });
}

// ================================================================ glass behind other programs
// The window becomes a little see-through, and right below it lies a sheet with the blurred
// wallpaper. Nothing is loaded into the other program, and all of it is undone at the end.
namespace { struct Sheet { HWND win, sheet; HWINEVENTHOOK hook; HMONITOR mon; }; }
static vector<Sheet> sheets;
vector<HWND> glass_windows() {
    vector<HWND> v;
    for (auto& s : sheets) v.push_back(s.win);
    return v;
}
static LRESULT CALLBACK sheet_proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_NCHITTEST) return HTTRANSPARENT;
    if (m == WM_ERASEBKGND) return 1;
    if (m == WM_PAINT) {
        PAINTSTRUCT p;
        HDC dc = BeginPaint(h, &p);
        RECT r;
        GetWindowRect(h, &r);
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        if (Wall* k = wall_of(mon)) {
            BITMAPINFO bi{{sizeof(BITMAPINFOHEADER), k->w, -k->h, 1, 32, BI_RGB}};
            SetStretchBltMode(dc, HALFTONE), SetBrushOrgEx(dc, 0, 0, nullptr);
            StretchDIBits(dc, mi.rcMonitor.left - r.left, mi.rcMonitor.top - r.top, mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top, 0, 0, k->w, k->h, k->px.data(), &bi, DIB_RGB_COLORS, SRCCOPY);
        }
        EndPaint(h, &p);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}
static BYTE glass_alpha() { return (BYTE)(255 * (1 - .28f * cfg.f("glass.much", .5f))); }
static void sheet_fit(Sheet& s, bool moving) {
    if (moving || !IsWindowVisible(s.win) || IsIconic(s.win)) {
        ShowWindow(s.sheet, SW_HIDE);
        SetLayeredWindowAttributes(s.win, 0, moving ? 255 : glass_alpha(), LWA_ALPHA);
        return;
    }
    RECT r;
    DwmGetWindowAttribute(s.win, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof r);
    SetLayeredWindowAttributes(s.win, 0, glass_alpha(), LWA_ALPHA);
    SetWindowPos(s.sheet, s.win, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    InvalidateRect(s.sheet, nullptr, FALSE);
}
static void CALLBACK sheet_event(HWINEVENTHOOK, DWORD ev, HWND h, LONG obj, LONG child, DWORD, DWORD) {
    static HWND moving;
    if (obj != OBJID_WINDOW || child) return;
    for (auto& s : sheets) {
        if (s.win != h) continue;
        if (ev == EVENT_SYSTEM_MOVESIZESTART) moving = h, sheet_fit(s, true);
        else if (ev == EVENT_SYSTEM_MOVESIZEEND) moving = nullptr, sheet_fit(s, false);
        else if (ev == EVENT_OBJECT_LOCATIONCHANGE && moving != h) sheet_fit(s, false);
        return;
    }
}
static void sheet_drop(Sheet& s) {
    if (s.hook) UnhookWinEvent(s.hook);
    DestroyWindow(s.sheet);
    if (!IsWindow(s.win)) return;
    SetLayeredWindowAttributes(s.win, 0, 255, LWA_ALPHA);
    SetWindowLongW(s.win, GWL_EXSTYLE, GetWindowLongW(s.win, GWL_EXSTYLE) & ~WS_EX_LAYERED);
    RedrawWindow(s.win, nullptr, nullptr, RDW_ERASE | RDW_INVALIDATE | RDW_FRAME | RDW_ALLCHILDREN);
}
void glass_end() {
    for (auto& s : sheets) sheet_drop(s);
    bool had = !sheets.empty();
    sheets.clear();
    if (had) mark_restore();
}
void glass_refresh() { // called when windows come, go or change places
    if (demo) return;
    bool on = cfg.b("glass.on", false) && th.blur;
    if (!on) { if (!sheets.empty()) glass_end(); return; }
    static bool cls = false;
    if (!cls) {
        WNDCLASSW c{};
        c.lpfnWndProc = sheet_proc, c.hInstance = GetModuleHandleW(nullptr), c.lpszClassName = L"BarqSheet";
        RegisterClassW(&c), cls = true;
    }
    auto apps = cfg.list("glass.apps", L"explorer.exe,notepad.exe");
    size_t before = sheets.size();
    std::erase_if(sheets, [&](Sheet& s) {
        bool keep = false;
        for (auto& w : wins) if (w.h == s.win) for (auto& a : apps) keep |= w.key.ends_with(a) || w.key.find(a.substr(0, a.find(L'.'))) != wstring::npos;
        if (!keep) sheet_drop(s);
        return !keep;
    });
    bool changed = sheets.size() != before;
    for (auto& w : wins) {
        if (sheets.size() >= 12 || std::any_of(sheets.begin(), sheets.end(), [&](auto& s) { return s.win == w.h; })) continue;
        bool want = false;
        for (auto& a : apps) want |= w.key.ends_with(a) || w.key.find(a.substr(0, a.find(L'.'))) != wstring::npos;
        if (!want || GetWindowLongW(w.h, GWL_EXSTYLE) & WS_EX_LAYERED || full_screen(w.mon)) continue;
        SetLastError(0);
        if (!SetWindowLongW(w.h, GWL_EXSTYLE, GetWindowLongW(w.h, GWL_EXSTYLE) | WS_EX_LAYERED) && GetLastError()) continue; // runs as administrator
        DWORD pid, tid = GetWindowThreadProcessId(w.h, &pid);
        Sheet s{w.h};
        s.sheet = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT, L"BarqSheet", L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        DWORD corner = 2; // round, as the window above it
        DwmSetWindowAttribute(s.sheet, 33, &corner, sizeof corner);
        s.hook = SetWinEventHook(EVENT_SYSTEM_MOVESIZESTART, EVENT_OBJECT_LOCATIONCHANGE, nullptr, sheet_event, pid, tid, WINEVENT_OUTOFCONTEXT);
        sheets.push_back(s), changed = true;
    }
    if (changed) mark_restore();
    for (auto& s : sheets) sheet_fit(s, false);
}
void glass_apply() { glass_end(), glass_refresh(); }

// ================================================================ the monitor over games
struct Overlay : Surface {
    vector<std::pair<wstring, wstring>> rows() {
        vector<std::pair<wstring, wstring>> v;
        for (auto& k : cfg.list("overlay.items", L"gpu,vram,cpu,ram,net,clock")) {
            if (k == L"cpu") v.push_back({L"CPU", fmt(L"%.0f%%", stats.cpu * 100)});
            if (k == L"gpu" && stats.gpu >= 0) v.push_back({L"GPU", fmt(L"%.0f%%  %.0f°", stats.gpu * 100, stats.gpu_temp)});
            if (k == L"vram" && stats.vram >= 0) v.push_back({L"VRAM", fmt(L"%.0f%%", stats.vram * 100)});
            if (k == L"ram") v.push_back({L"RAM", fmt(L"%.1f GB", stats.ram_used / 1073741824.)});
            if (k == L"net") v.push_back({L"NET", size_text(stats.down) + L"/s"});
            if (wstring p = k == L"ping" ? ping_text() : L""; !p.empty()) v.push_back({L"PING", p});
            if (k == L"clock") v.push_back({L"", time_text()});
        }
        return v;
    }
    void layout() {
        POINT p{};
        GetCursorPos(&p);
        mon = MonitorFromWindow(GetForegroundWindow(), MONITOR_DEFAULTTOPRIMARY), s = dpi_of(mon) * cfg.f("overlay.size", 1);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(mon, &mi);
        int w = (int)(150 * s), h_ = (int)((rows().size() * 22 + 16) * s), at = (int)cfg.f("overlay.at", 1), m = 14, top = full_screen(mon) ? m : 56;
        place(at % 2 ? mi.rcMonitor.right - w - m : mi.rcMonitor.left + m, at < 2 ? mi.rcMonitor.top + top : mi.rcMonitor.bottom - h_ - top, w, h_);
    }
    void paint() override {
        fill({0, 0, W(), H()}, 12 * th.radius, rgb(0x08080c, cfg.f("overlay.back", .6f)));
        float y = 8;
        for (auto& [k, v] : rows()) {
            text(k, {12, y, 50, 22}, 12, th.accent, LEFT, 700);
            text(v, {50, y, W() - 62, 22}, 13, rgb(0xffffff), RIGHT, 600);
            y += 22;
        }
    }
};
static Overlay* over = nullptr;
void overlay_build() {
    if (demo) return;
    bool on = cfg.b("overlay.on", false);
    if (!on) { if (over) over->hide(), over->dead = true, over = nullptr; return; }
    if (!over) over = new Overlay, over->through = true, over->create(true);
    stats_tick(true), over->layout(), over->show();
}
void overlay_tick() {
    if (!over) return;
    over->layout();
    SetWindowPos(over->h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

Surface* demo_card(const wchar_t* kind, int x, int y, float zoom) {
    auto* c = new Card;
    c->kind = kind, c->zoom = zoom, c->s = zoom, c->rtl = !wcscmp(kind, L"zikr") || (ar && wcscmp(kind, L"system") && wcscmp(kind, L"note"));
    c->note.put(T(L"Call mum on Friday\n\nIdeas for the trip:\n• Petra at sunrise\n• Wadi Rum, two nights", L"أحكي مع إمي يوم الجمعة\n\nأفكار للرحلة:\n• البترا وقت الشروق\n• وادي رم، ليلتين"));
    c->create(false);
    SIZE z = Card::base(kind);
    c->place(x, y, (int)(z.cx * zoom), (int)(z.cy * zoom));
    return c;
}
Surface* demo_calm() {
    auto* c = new Calm;
    c->main = true, c->create(true), c->place(0, 0, 1920, 1080);
    return c;
}
