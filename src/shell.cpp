// The bar at the top, the dock at the bottom and the island between them, on every screen.
#include "core.h"

const vector<Kind> bar_kinds = {
    {L"start", L"Start button", L"زر ابدأ", 0xE945},          {L"title", L"Window in use", L"النافذة الحالية", 0xE737},
    {L"media", L"Music", L"الموسيقى", 0xE8D6},                {L"net", L"Internet speed", L"سرعة النت", 0xE774},
    {L"cpu", L"Processor", L"المعالج", 0xE9D9},               {L"gpu", L"Graphics (NVIDIA)", L"كرت الشاشة (NVIDIA)", 0xE7F4},
    {L"ram", L"Memory", L"الرام", 0xE950},                    {L"disk", L"Disk space", L"مساحة القرص", 0xEDA2},
    {L"weather", L"Weather", L"الطقس", 0xE706},               {L"clip", L"Clipboard", L"الحافظة", 0xE77F},
    {L"tray", L"Background apps", L"برامج الخلفية", 0xE70E},   {L"lang", L"Keyboard language", L"لغة الكيبورد", 0xE765},
    {L"quick", L"Quick settings", L"إعدادات سريعة", 0xE767},   {L"notif", L"Notifications", L"الإشعارات", 0xEA8F},
    {L"clock", L"Clock and date", L"الساعة والتاريخ", 0xE823}, {L"desk", L"Show desktop", L"إظهار سطح المكتب", 0xE8FC},
    {L"power", L"Power", L"الطاقة", 0xE7E8},                  {L"pray", L"Next prayer", L"الصلاة الجاية", 0xE823},
    {L"bat", L"Batteries", L"البطاريات", 0xE83F},          {L"uses", L"Camera and microphone in use", L"الكاميرا والمايك لما يشتغلوا", 0xE722},
    {L"ping", L"Connection check", L"فحص النت", 0xEC05}, {L"spaces", L"Virtual desktops", L"أسطح المكتب", 0xE7C4},
};
const wchar_t* bar_left = L"start,title,media";
const wchar_t* bar_right = pray_home() ? L"net,cpu,ram,disk,pray,weather,clip,tray,bat,lang,quick,notif" : L"net,cpu,ram,disk,weather,clip,tray,bat,lang,quick,notif";

static float bar_h() { return cfg.f("bar.h", 34); }
static constexpr float gap_top = 6;
static wstring rate(double b) {
    b /= 1024;
    return b < 1000 ? fmt(L"%.0f K", b) : fmt(b < 10240 ? L"%.1f M" : L"%.0f M", b / 1024);
}
static wchar_t vol_icon() { return sound.mute || sound.vol < .005f ? 0xE74F : sound.vol < .34f ? 0xE993 : sound.vol < .67f ? 0xE994 : 0xE995; }
static wchar_t net_icon() { return radios.wired || (radios.wifi < 0 && radios.online) ? 0xE839 : radios.online || radios.wifi == 1 ? 0xE701 : 0xEB55; }
static wstring lang_short() {
    wstring l = lang_now.substr(0, 2);
    if (l == L"ar") return L"ع";
    for (auto& c : l) c = towupper(c);
    return l;
}

// ================================================================ the bar
struct Item {
    wstring id, text, sub, tip;
    wchar_t icon = 0, icon2 = 0;
    const wchar_t* emo = nullptr;
    ID2D1Bitmap* img = nullptr;
    float ring = -1, w = 0;
    bool spark = false, play = false;
    float hold = 0; // room for the widest number, so that nothing jumps
    int dots = 0;
};

struct Bar : Surface {
    Bar() { stays = lays_itself = true; }
    wstring sig;
    bool joined = false; // a maximised window begins right below
    vector<std::pair<wstring, float>> spots[2]; // where the middle of each widget is
    P2 grab;
    static const Win* front(HMONITOR m) {
        for (auto& w : wins) if (w.h == fg && (w.mon == m || demo)) return &w;
        return nullptr;
    }
    bool make(const wstring& k, Item& i) {
        i.id = k;
        if (k == L"start") i.icon = 0xE945, i.tip = T(L"Start", L"ابدأ");
        else if (k == L"title") {
            const Win* w = front(mon);
            if (!w) return false;
            i.img = icon(w->path), i.text = app_name(*w);
            if (cfg.b("bar.titles", false)) i.sub = w->title;
        } else if (k == L"media") {
            if (!media.any) return false;
            i.img = media.art.Get(), i.icon = i.img ? 0 : 0xE8D6, i.text = media.title, i.play = true, i.tip = media.artist;
        } else if (k == L"net") i.icon = 0xE896, i.text = rate(stats.down), i.hold = 50, i.icon2 = 0xE898, i.sub = rate(stats.up);
        else if (k == L"cpu") i.spark = true, i.text = fmt(L"%.0f%%", stats.cpu * 100), i.hold = 38, i.tip = T(L"Processor", L"المعالج");
        else if (k == L"gpu") {
            if (stats.gpu < 0) return false;
            i.ring = stats.gpu, i.text = fmt(L"%.0f%%", stats.gpu * 100), i.hold = 38, i.sub = fmt(L"%.0f°", stats.gpu_temp), i.tip = T(L"Graphics", L"كرت الشاشة");
        } else if (k == L"ram") i.ring = stats.ram, i.text = fmt(L"%.0f%%", stats.ram * 100), i.hold = 38, i.tip = size_text(stats.ram_used) + L" / " + size_text(stats.ram_total);
        else if (k == L"disk") {
            wchar_t want = cfg.s("bar.disk", L"C")[0];
            for (auto& d : stats.disks) if (d.letter == want) i.ring = (float)(1 - d.free_ / d.total), i.text = size_text(d.free_), i.tip = fmt(T(L"Free on %c:", L"الفاضي على %c:"), d.letter);
            if (i.text.empty()) return false;
        } else if (k == L"weather") {
            if (!weather.ok) return false;
            i.emo = weather_emoji(weather.code, weather.day), i.text = fmt(L"%.0f°", weather.t), i.tip = weather.city + L" · " + weather_text(weather.code);
        } else if (k == L"clip") i.icon = 0xE77F, i.tip = T(L"Clipboard", L"الحافظة");
        else if (k == L"tray") {
            if (!try_mode && tray.empty()) return false;
            i.icon = 0xE70D, i.tip = T(L"Background apps", L"برامج الخلفية");
        } else if (k == L"lang") {
            if (lang_now.empty()) return false;
            i.text = lang_short(), i.tip = T(L"Keyboard language", L"لغة الكيبورد"), i.hold = 20;
        } else if (k == L"quick") i.icon = net_icon(), i.icon2 = vol_icon(), i.tip = T(L"Quick settings", L"إعدادات سريعة");
        else if (k == L"notif") i.icon = 0xEA8F, i.tip = T(L"Notifications", L"الإشعارات");
        else if (k == L"clock") i.text = time_text(), i.sub = date_text(ar ? L"ddd d MMM" : L"ddd d MMM");
        else if (k == L"desk") i.icon = 0xE8FC, i.tip = T(L"Show desktop", L"سطح المكتب");
        else if (k == L"power") i.icon = 0xE7E8, i.tip = T(L"Power", L"الطاقة");
        else if (k == L"pray") {
            if (!pray_ready()) return false;
            PrayNow p = pray_now();
            wstring show = cfg.s("pray.show", L"both"), at = clock_text(p.m[p.next]);
            i.emo = L"\U0001F54C", i.text = pray_name(p.next, p.next != 0), i.sub = show == L"time" ? at : show == L"left" ? left_text(p.left) : at + L" · " + left_text(p.left);
            i.tip = i.text + L"  " + at + L" · " + left_text(p.left);
            if (int iq = iqama_at(p, p.next); iq >= 0) i.tip += T(L" · iqamah ", L" · الإقامة ") + clock_text(iq);
            if (p.stage) i.text = pray_name(p.cur), i.sub = pray_words(p);
        } else if (k == L"bat") {
            if (bats.empty()) return false;
            auto low = std::min_element(bats.begin(), bats.end(), [](auto& a, auto& b) { return a.pct < b.pct; });
            i.icon = low->icon, i.text = fmt(L"%d%%", low->pct), i.hold = 32;
            for (auto& b : bats) i.tip += (i.tip.empty() ? L"" : L"  ·  ") + b.name + fmt(L" %d%%", b.pct);
        }
        else if (k == L"uses") {
            if (!uses_now) return false;
            i.icon = uses_now & 1 ? 0xE722 : 0xE720, i.icon2 = uses_now == 3 ? 0xE720 : 0, i.tip = uses_words();
        } else if (k == L"ping") {
            i.icon = 0xEC05, i.text = ping_text(), i.hold = 46, i.tip = ping_tip();
            if (i.text.empty()) i.text = L"...";
        }
        else if (k == L"spaces") {
            if (!(i.dots = spaces_count())) return false;
            i.tip = spaces_tip();
            if (i.dots > 9) i.text = fmt(L"%d / %d", spaces_at() + 1, i.dots), i.icon = 0xE7C4, i.dots = 0;
        }
        else return false;
        float w = 20;
        if (i.icon && !i.text.empty()) w += 20;
        else if (i.icon) w += 16;
        if (i.icon2) w += 20;
        if (i.img || i.emo) w += 24;
        if (i.ring >= 0) w += 22;
        if (i.spark) w += 40;
        w += i.dots * 16;
        if (!i.text.empty()) w += std::max(i.hold, std::min(k == L"title" || k == L"media" ? 170.f : 220.f, tw(i.text, 13, 600)));
        if (!i.sub.empty()) w += 6 + std::max(i.hold, std::min(220.f, tw(i.sub, 13)));
        if (i.play) w += 24;
        i.w = w;
        return true;
    }
    static void click(const wstring& k, const Ev& e, HMONITOR m) {
        if (e.kind == RCLICK) return k == L"spaces" ? spaces_menu(e.screen) : menu_shell(e.screen, k, 0);
        if (e.kind == WHEEL) {
            if (k == L"quick") set_volume(std::clamp(sound.vol + e.wheel * .02f, 0.f, 1.f)), island_say(0), shell_update();
            else if (k == L"media") media_cmd(e.wheel > 0 ? 1 : -1);
            else if (k == L"spaces") spaces_wheel(e.wheel);
            return;
        }
        if (e.kind == MCLICK) { if (k == L"quick") set_mute(!sound.mute); else if (k == L"media") media_cmd(0); return; }
        if (k == L"start") panel_open(L"start", e.rect, m);
        else if (k == L"title") { if (fg) ShowWindowAsync(fg, IsZoomed(fg) ? SW_RESTORE : SW_MAXIMIZE); }
        else if (k == L"media" || k == L"weather" || k == L"clock" || k == L"pray") panel_open(L"home", e.rect, m);
        else if (k == L"bat") run(L"ms-settings:bluetooth");
        else if (k == L"cpu" || k == L"ram" || k == L"gpu" || k == L"net") tasks_open();
        else if (k == L"disk") settings_open(L"files");
        else if (k == L"uses") uses_open();
        else if (k == L"ping") ping_open();
        else if (k == L"spaces") send_keys({VK_LWIN, VK_TAB});
        else if (k == L"clip") panel_open(L"clip", e.rect, m);
        else if (k == L"tray") panel_open(L"tray", e.rect, m);
        else if (k == L"lang") send_keys({VK_LWIN, VK_SPACE});
        else if (k == L"quick") panel_open(L"quick", e.rect, m);
        else if (k == L"notif") send_keys({VK_LWIN, 'N'});
        else if (k == L"desk") send_keys({VK_LWIN, 'D'});
        else if (k == L"power") {
            int r = popup(host, e.screen, {{1, T(L"Lock", L"قفل")}, {2, T(L"Sleep", L"سكون")}, {0, L""}, {3, T(L"Restart", L"إعادة تشغيل")}, {4, T(L"Shut down", L"إيقاف التشغيل")}, {5, T(L"Sign out", L"تسجيل الخروج")}});
            if (r) power(r - 1);
        }
    }
    static void sign_only(Item& i, wstring k) { // only its sign
        i = {}, i.id = k, i.w = 38, i.icon = 0xE8FC;
        for (auto& b : bar_kinds) if (k == b.id) i.icon = b.icon;
    }
    void draw_loose(const Item& i, Rc r, int z) { // while arranging: to be taken with the mouse
        uint64_t k = idw("bar", i.id);
        const Kind* kd = nullptr;
        for (auto& b : bar_kinds) if (i.id == b.id) kd = &b;
        Rc q = r.in(0, 2);
        if (carry.kind == 1 && carry.id == i.id) fill(q, 10 * th.radius, fade(th.accent, .22f)), stroke(q, 10 * th.radius, fade(th.accent, .8f), 1.2f);
        else {
            fill(q, 10 * th.radius, mix(th.fill, th.fill2, hov(k)));
            Item c = i;
            c.play = false;
            draw(c, r, false);
        }
        hit(k, r, [this, i, kd](const Ev& e) {
            if (e.kind == DOWN) grab = {e.x, e.y};
            else if (e.kind == DRAG && kd && std::hypot(e.x - grab.x, e.y - grab.y) > 6) carry_begin({1, false, false, i.id, T(kd->en, kd->arb), {}, kd->icon, this}, e.screen);
            else if (e.kind == RCLICK) menu_shell(e.screen, i.id, 0);
        }, DOWN | DRAG | RCLICK, kd ? T(kd->en, kd->arb) : L"");
        if (!carry.kind) arrange_badge(*this, idw("barx", i.id), r.x - 5, r.y - 4, [n = i.id, z] {
            const char* key = z ? "bar.right" : "bar.left";
            auto v = cfg.list(key, z ? bar_right : bar_left);
            std::erase(v, n), cfg.setlist(key, v);
        });
    }
    float ends[2]{-1, -1}; // where the left part is over, and where the right one begins
    vector<Item> zone(bool right, float room) {
        vector<Item> v;
        float sum = 0;
        for (auto& k : right ? cfg.list("bar.right", bar_right) : cfg.list("bar.left", bar_left)) {
            Item i;
            if (make(k, i)) sum += i.w + 6, v.push_back(i);
            else if (arranging) sign_only(i, k), sum += i.w + 6, v.push_back(i); // also what has nothing to say now
        }
        if (arranging && sum > room) for (auto& i : v) sign_only(i, i.id); // all of them have to be within reach
        if (arranging) return v;
        for (const wchar_t* k : {L"gpu", L"net", L"disk", L"cpu", L"desk", L"spaces", L"clock", L"weather", L"ram", L"bat", L"pray", L"media", L"title", L"clip"}) { // what goes first when it gets tight
            if (sum <= room) break;
            std::erase_if(v, [&](auto& i) { return i.id == k ? sum -= i.w + 6, true : false; });
        }
        return v;
    }
    void draw(const Item& i, Rc r, bool own) {
        uint64_t k = idw("bar", i.id);
        float o = hov(k);
        if (own) glass(r, r.h / 2 * th.radius);
        fill(own ? r : r.in(2, 3), r.h / 2 * th.radius, fade(th.fill2, o * .8f));
        float x = r.x + 10;
        Col c = mix(fade(th.text, .92f), th.text, o);
        auto g = [&](wchar_t ch, float size) { glyph(ch, {x, r.y, 16, r.h}, size, i.id == L"start" ? th.accent : i.id == L"uses" || (i.id == L"ping" && ping_bad()) ? rgb(th.light ? 0x9a5200 : 0xf5a524) : c); x += 20; };
        if (i.icon) {
            if (i.id == L"net") glyph(i.icon, {x, r.y, 14, r.h}, 11, th.accent), x += 20;
            else g(i.icon, i.id == L"start" ? 16.f : 14.f);
        }
        if (i.icon && i.icon2 && i.text.empty()) g(i.icon2, 14);
        if (i.img) img(i.img, {x, r.cy() - 9, 18, 18}, i.id == L"media" ? 5.f : 0), x += 24;
        if (i.emo) emoji(i.emo, {x - 2, r.y, 20, r.h}, 14), x += 24;
        if (i.ring >= 0) ring(x + 8, r.cy(), 6.5f, 2.6f, i.ring, i.ring > .9f ? rgb(0xff6b6b) : th.accent, th.fill2), x += 22;
        if (i.spark) spark({x, r.cy() - 7, 34, 14}, stats.hist + 12, 24, th.accent), x += 40;
        if (!i.text.empty()) {
            float w = std::max(i.hold, std::min(i.id == L"title" || i.id == L"media" ? 170.f : 220.f, tw(i.text, 13, 600)));
            text(i.text, {x, r.y, w, r.h - 1}, 13, c, i.id == L"lang" ? CENTER : LEFT, 600), x += w;
        }
        if (i.icon2 && !i.text.empty()) x += 6, glyph(i.icon2, {x, r.y, 14, r.h}, 11, th.dim), x += 14;
        if (!i.sub.empty()) x += 6, text(i.sub, {x, r.y, r.r() - x - 8, r.h - 1}, 13, th.dim);
        hit(k, r, [m = mon, id_ = i.id](const Ev& e) { click(id_, e, m); }, CLICK | RCLICK | MCLICK | WHEEL, i.tip);
        if (i.dots) spaces_paint(*this, {r.x + 10, r.y, r.w - 20, r.h});
        if (i.play) {
            Rc p{r.r() - 30, r.cy() - 11, 22, 22};
            uint64_t kp = id("barplay");
            fill(p, 11, fade(th.fill2, .6f + hov(kp)));
            glyph(media.playing ? 0xE769 : 0xE768, p, 10, th.text);
            hit(kp, p, [](const Ev&) { media_cmd(0); });
        }
    }
    void paint() override {
        float h_ = bar_h(), room = W() / 2 - 130;
        wstring shape = cfg.s("bar.shape", L"islands");
        auto l = zone(false, room), r = zone(true, room);
        bool own = shape == L"pills";
        if (shape == L"full") glass({-20, -20, W() + 40, h_ + 20 + gap_top}, 0);
        float jn = shape == L"full" ? 0 : to(id("join"), joined ? 1.f : 0.f, 22), strip = h_ + 1.5f * gap_top;
        if (jn > .01f) glass({-20, -20 - (1 - jn) * strip, W() + 40, strip + 20}, 0, .55f);
        hit(id("barback"), {0, 0, W(), H()}, [](const Ev& e) { if (e.kind == RCLICK) menu_shell(e.screen, L"", 0); }, RCLICK);
        for (int z = 0; z < 2; ++z) {
            auto& v = z ? r : l;
            float sum = 0, gap = own || arranging ? 6.f : 0.f;
            spots[z].clear();
            for (auto& i : v) sum += i.w + gap;
            sum -= gap;
            ends[z] = z ? W() - 10 - std::max(0.f, sum) : 10 + std::max(0.f, sum);
            P2 o = oled_shift(mon);
            float x = (z ? W() - 10 - sum : 10) + std::clamp(o.x / s, -8.f, 8.f), y = (shape == L"full" ? 3 : gap_top) + std::clamp(o.y / s, -3.f, 3.f);
            if (shape == L"islands" && !v.empty() && jn < .99f) {
                float gx = glide(id("zx", z), x), gw = glide(id("zw", z), sum);
                glass({gx, y, gw, h_}, h_ / 2 * th.radius);
            }
            for (auto& i : v) {
                spots[z].push_back({i.id, x + i.w / 2});
                Rc at{glide(idw("bx", i.id), x), y, i.w, h_};
                arranging ? draw_loose(i, at, z) : draw(i, at, own);
                x += i.w + gap;
            }
        }
    }
    wstring signature() {
        wstring s_;
        for (int z = 0; z < 2; ++z)
            for (auto& k : z ? cfg.list("bar.right", bar_right) : cfg.list("bar.left", bar_left)) {
                Item i;
                if (make(k, i)) s_ += i.id + i.text + i.sub + i.icon + i.icon2 + (i.dots ? fmt(L"%d,%d", spaces_at(), i.dots) : L"") + (i.spark ? fmt(L"%.2f", stats.cpu) : L"") + (i.play ? fmt(L"%d%p", media.playing, i.img) : L"");
            }
        return s_;
    }
};

// ================================================================ the island
static Note note_now;
static ULONGLONG note_until = 0;
static HMONITOR note_on = nullptr;
static vector<NoteAct> note_acts; // the buttons under it
static std::function<void()> note_body;
static int say_what = -1;
static ULONGLONG say_until = 0;
static HMONITOR say_on = nullptr;
// When several programs play, the island turns the pages: every song, then programs that only make a sound (a call, a game).
namespace { struct Page { wstring key; bool app; int vol; }; }
static void said_over();
static wstring isl_app; // the program that is shown instead of a song
static vector<Page> pages() {
    vector<Page> v;
    if (!cfg.b("island.scroll", true)) return v;
    vector<bool> has(vols.size());
    for (auto& t : tunes) {
        int n = vol_of(t.app);
        if (n >= 0) has[n] = true;
        v.push_back({t.key, false, n});
    }
    if (cfg.b("island.apps", true)) for (size_t i = 0; i < vols.size(); ++i) if (vols[i].on && !has[i]) v.push_back({vols[i].path, true, (int)i});
    return v;
}
static int page_at(const vector<Page>& v) {
    for (size_t i = 0; i < v.size(); ++i) if (v[i].app == !isl_app.empty() && v[i].key == (v[i].app ? isl_app : media.key)) return (int)i;
    return -1;
}
static void page_turn(int by);
static void vol_row(Surface* u, uint64_t k, const wstring& path, Rc r, float a, bool number) { // the sound of one program
    size_t i = 0;
    while (i < vols.size() && vols[i].path != path) ++i;
    if (i == vols.size()) return;
    auto at = [path](auto f) { for (size_t i = 0; i < vols.size(); ++i) if (vols[i].path == path) { f(i); break; } };
    bool m = vols[i].mute;
    Rc b{r.x, r.cy() - 14, 28, 28};
    u->fill(b, 9 * th.radius, fade(th.fill2, u->hov(k) * a)), u->glyph(m ? 0xE74F : 0xE767, b, 13, fade(m ? th.accent : th.text, a));
    u->slider(k + 1, {r.x + 38, r.cy() - 3, r.w - (number ? 84 : 46), 6}, m ? 0 : vols[i].vol, [at](float v) { at([&](size_t i) { vol_set(i, v); }), island_touch(); });
    u->hit(k, b, [at](const Ev&) { at([](size_t i) { vol_mute(i, !vols[i].mute); }), island_touch(); }, CLICK, m ? T(L"Sound on", L"شغّل الصوت") : T(L"Mute", L"كتم"));
    if (number) u->text(fmt(L"%.0f", m ? 0.f : vols[i].vol * 100), {r.r() - 40, r.y, 36, r.h - 1}, 12.5f, fade(th.dim, a), RIGHT, 600);
}
static P2 bar_ends(HMONITOR m); // how much is free of the bar, from its middle to the left and to the right
struct Island : Surface {
    int state = -1, force = -1;
    bool still = false; // something in it was just done: it opens again once the mouse has been away
    Second side_;       // the small island beside it
    bool side_right = true;
    P2 room;            // how much of a window it needs now
    int twice_mid = 0;  // where its middle stays
    enum { VOL, TRACK, TIMER, LANG, COPY, NOTE, REST = 10, MUSIC, DAY, APP, FILES, PAGE };
    Island() { stays = lays_itself = true; }
    ~Island() { shelf_close_for(this), waves_gone(this); }
    int want() {
        if (force >= 0) return force;
        if (shelf_over && shelf_over == mon) return FILES;
        if (isle_away()) return REST;
        if (isle_page(mon)) return PAGE;
        if (say_what >= 0 && GetTickCount64() < say_until && (say_on == mon || !say_on)) return say_what;
        if (GetTickCount64() < note_until && (note_on == mon || !note_on)) return NOTE;
        if (held_open()) return state; // nobody takes a button away from under the mouse
        if (hot && !still && !isle_is_second(hot) && cfg.b("island.hover", true)) return !isl_app.empty() ? APP : media.any && media.playing ? MUSIC : !shelf.empty() && cfg.b("shelf.on", true) ? FILES : media.any ? MUSIC : DAY;
        return REST;
    }
    static wstring lang_long() {
        wchar_t b[64]{};
        GetLocaleInfoEx(lang_now.c_str(), LOCALE_SNATIVELANGUAGENAME, b, 64);
        return b;
    }
    bool held_open() const { return hot && !still && ((state == COPY && !isle_copy.acts.empty()) || (state == NOTE && !note_acts.empty())); }
    void left() override { still = false, said_over(); }
    void painted() override { waves_over(*this, false); }
    void before() override { // the window is only as large as it has to be: a picture of its size is kept in memory
        float bh = bar_h(), w = std::max(460.f, room.x), h = std::max(bh + gap_top + 24, room.y);
        if (force >= 0) w = 600, h = 300;
        int nw = (int)(w * s), nh = (int)(h * s);
        if (nw == pw && nh == ph) return;
        if (!twice_mid) twice_mid = 2 * px + pw;
        int x = (twice_mid - nw) >> 1;
        if (mx > -1e5f) mx += (px - x) / s; // the mouse has not moved, the window has
        place(x, py, nw, nh);
    }
    void paint() override {
        int st = want();
        if (st != state) {
            if (state >= 0) set_to(id("mix"), 0);
            state = st;
            if (st >= MUSIC && !vols_wanted && !demo && cfg.b("island.scroll", true)) vols_wanted = true, vols_read();
        }
        float a = std::clamp(to(id("mix"), 1, 13), 0.f, 1.f), bh = bar_h(), w = 0, h = bh;
        wstring now = time_text(), left_, date = date_text(ar ? L"dddd، d MMMM" : L"dddd, d MMMM");
        float left_full = 0;
        timers_near(left_, left_full); // the one that ends first
        bool art = media.any && media.playing, mic = mic_muted() && cfg.b("mic.isl", true);
        float tw_ = tw(now, 14, 700), lw = left_.empty() ? 0 : tw(left_, 13, 600) + 28;
        wstring held_ = shelf.empty() || !cfg.b("shelf.on", true) ? L"" : std::to_wstring(shelf.size());
        float fw = held_.empty() ? 0 : tw(held_, 12.5f, 600) + 30;
        wstring small_ = cfg.b("island.date", true) ? date_text(ar ? L"ddd d" : L"ddd d") : L"";
        if (hijri_on() && cfg.b("island.hijri", true)) small_ += (small_.empty() ? L"" : L"  ·  ") + hijri_text(false);
        PrayNow pr;
        bool watch = pray_watch(pr); // close to a prayer the date makes room for it
        if (watch) small_ = (pr.stage == 2 ? L"" : wstring(pray_name(pr.stage ? pr.cur : pr.next, true)) + L" ") + pray_words(pr, true);
        Fast fa;
        bool fast = !pr.stage && fast_watch(fa); // in Ramadan it counts to iftar, and to the end of suhoor
        if (fast) small_ = fast_words(fa), watch = true;
        wstring load = watch ? L"" : match_line(); // so does the score of a match, or something that is being downloaded
        bool ball = !load.empty();
        if (!watch && !ball) load = down_line();
        if (!load.empty()) small_ = load;
        float ww = art ? waves_room() : 0; // sound waves beside the cover
        float dw = small_.empty() ? 0 : !load.empty() ? std::min(300.f, std::ceil((tw(small_, 13) + 34) / 20) * 20) : tw(small_, 13, watch ? 600 : 400) + (watch ? 34 : 8); // in steps, or every digit would move it
        // the small island: what stands in it has no place in the large one
        bool can = st == REST || st < NOTE;
        Second sec = can && (force < 0 || demo_isle) ? isle_second(art) : Second{};
        float two_w = isle_second_w(*this, sec, false);
        if (sec.kind) {
            float mid = tw_ + 44 + (small_.empty() || (sec.kind > 1 && !load.empty()) ? 60 : dw) + (art ? 28 : 0) + ww + fw + (mic ? 34 : 0);
            P2 e = bar_ends(mon);
            float need = mid / 2 + 8 + two_w + 10;
            bool l_ = need < e.x, r_ = need < e.y, like = cfg.s("isle.two.side", L"right") != L"left";
            if (!r_ && !l_) sec = {}; else side_right = like ? r_ : !l_;
        }
        if (sec.kind == 1) lw = 0, left_.clear();
        if (sec.kind > 1 && !load.empty()) { // the date has its place back
            load.clear(), ball = false;
            small_ = cfg.b("island.date", true) ? date_text(L"ddd d") : L"";
            dw = small_.empty() ? 0 : tw(small_, 13) + 8;
        }
        const float row_h = st >= MUSIC && st != PAGE && !(st == FILES && shelf_over) ? isle_row_h() : 0, strip_h = row_h > 0 || (st >= MUSIC && st != PAGE && !(st == FILES && shelf_over)) ? isle_strip_h() : 0;
        switch (st) {
        case VOL: w = 270; break;
        case TRACK: w = 330, h = 64; break;
        case TIMER: w = 250, h = 52; break;
        case LANG: w = 90 + tw(lang_long(), 14, 600); break;
        case COPY: w = isle_copy.acts.empty() ? 140 : isle_copy_w(*this), h = isle_copy.acts.empty() ? bh : std::max(bh, 40.f); break;
        case PAGE: { P2 z = isle_page_size(); w = z.x, h = z.y; break; }
        case NOTE: w = std::clamp(std::max(tw(note_now.title, 15, 650), tw(note_now.sub, 12.5f)) + 86, note_acts.empty() ? 200.f : 330.f, 440.f), h = note_acts.empty() ? 62.f : 106.f; break;
        case MUSIC: case APP: w = 390, h = 124; break;
        case DAY: w = 340, h = 84; break;
        case FILES: w = 390, h = 104; break;
        default: w = tw_ + dw + 36 + uses_mark(nullptr, 0, 0, 0) + isle_level(nullptr, 0, 0, 0) + speak_mark(nullptr, 0, 0, 0) + near_mark(nullptr, 0, 0, 0) + hum_mark(nullptr, 0, 0, 0) + (art ? 28 : 0) + ww + lw + fw + (mic ? 34 : 0);
        }
        if (row_h > 0) w = std::max(w, isle_row_w());
        h += row_h + strip_h;
        const float z = cfg.b("island.bounce", true) ? .72f : 1, aim_w = w, aim_h = h;
        w = to(id("w"), w, 17, z), h = to(id("h"), h, 17, z);
        P2 o = oled_shift(mon);
        Rc r{W() / 2 - w / 2 + o.x / s, gap_top + std::clamp(o.y / s, -3.f, 3.f), w, h};
        float rad = std::min(h / 2, 26.f) * th.radius;
        // the small one comes out from behind the large one, and grows when the mouse is on it
        if (sec.kind) side_ = sec;
        float out = side_.kind ? to(id("two"), sec.kind ? 1.f : 0.f, 15, z) : 0, reach = 0;
        if (side_.kind) {
            bool open_ = sec.kind && isle_is_second(hot);
            float full = isle_second_w(*this, side_, open_), sw_ = to(id("twow"), full, 18, z);
            reach = 8 + std::max(full, sw_) + 8;
            if (out < .01f && !sec.kind) side_ = {}, set_to(id("two"), 0), reach = 0;
            else {
                float k = std::clamp(out, 0.f, 1.15f), al = std::clamp(out * 1.6f - .4f, 0.f, 1.f), off = (8 + sw_) * k;
                Rc q{side_right ? r.r() - sw_ + off : r.x - off, r.y, sw_, bh};
                float qr = bh / 2 * th.radius;
                glass(q, qr, (cfg.s("island.look", L"black") == L"black" && !th.light ? .9f : 0) * al);
                clip(q), isle_second_paint(*this, q, al, side_, open_), unclip();
            }
        }
        { // the room for all of it; smaller again only when everything lies still
            float want_w = 2 * (std::max(aim_w, w) / 2 * 1.04f + std::max(reach, 14.f)), want_h = gap_top + std::max(aim_h, h) * 1.05f + 22;
            want_w = std::max(460.f, std::ceil(want_w / 40) * 40), want_h = std::max(bh + gap_top + 24, std::ceil(want_h / 20) * 20);
            if (aim_h <= bh + .5f && h < bh + 1) want_h = bh + gap_top + 24;
            bool lies = std::abs(w - aim_w) < .5f && std::abs(h - aim_h) < .5f;
            P2 n{want_w > room.x || lies ? want_w : room.x, want_h > room.y || lies ? want_h : room.y};
            if (n.x != room.x || n.y != room.y) room = n, touch();
        }
        if (h > bh + 6) shadow(r, rad, 16, .10f);
        glass(r, rad, cfg.s("island.look", L"black") == L"black" && !th.light ? .9f : 0);
        if (bool red = voice_on() || speak_on(); mic || red) stroke(r, rad, rgb(0xe5484d, .9f), red ? 2.6f : 1.6f);
        Col t = fade(th.text, a), d = fade(th.dim, a), c = fade(th.accent, a);
        auto over_ = [&](const Ev& e) {
            if (e.kind == RCLICK) menu_shell(e.screen, L"island", 0);
            else if (e.kind == WHEEL && (state == TRACK || state >= MUSIC) && GetKeyState(VK_CONTROL) >= 0 && pages().size() > 1) page_turn(-e.wheel);
            else if (e.kind == WHEEL) set_volume(std::clamp(sound.vol + e.wheel * .02f, 0.f, 1.f)), island_say(0), shell_update();
            else if (e.kind == MCLICK) media_cmd(0);
            else if (state == PAGE) return;
            else if (state == COPY && !isle_copy.acts.empty()) { RECT q = e.rect; isle_drop(), panel_open(L"clip", q, mon); }
            else if (state == NOTE) { auto f = note_body ? note_body : note_now.act; still = true, note_until = 0, note_now.act = nullptr; if (f) f(); }
            else panel_open(L"home", e.rect, mon);
        };
        hit(id("island"), r, over_, CLICK | RCLICK | WHEEL | MCLICK);
        clip(r);
        const Rc whole = r;
        r.h -= row_h + strip_h;
        auto pg = st == MUSIC || st == APP || st == TRACK ? pages() : vector<Page>{};
        int here = page_at(pg);
        if (st == MUSIC || st == APP) { // the page slides in the direction of the wheel
            float f = std::clamp(to(id("turn"), 0, 17), -1.f, 1.f);
            a *= 1 - std::abs(f), t = fade(th.text, a), d = fade(th.dim, a), c = fade(th.accent, a);
            r.y += f * 30;
        }
        if (st == VOL) {
            glyph(vol_icon(), {r.x + 12, r.y, 20, r.h}, 15, t);
            Rc b{r.x + 42, r.cy() - 3, r.w - 98, 6};
            fill(b, 3, th.fill2);
            fill({b.x, b.y, b.w * to(id("vol"), sound.mute ? 0 : sound.vol, 34), b.h}, 3, c);
            text(fmt(L"%.0f", sound.vol * 100), {r.r() - 50, r.y, 36, r.h - 1}, 13, t, RIGHT, 600);
        } else if (st == TRACK) {
            const Media& m = tune_said.any ? tune_said : media;
            img(m.art.Get(), {r.x + 9, r.y + 9, 46, 46}, 13 * th.radius, a);
            float ww_ = waves_room();
            text(m.title, {r.x + 66, r.y + 11, r.w - 90 - ww_, 22}, 14, t, LEFT, 650);
            text(m.artist, {r.x + 66, r.y + 31, r.w - 90 - ww_, 20}, 12.5f, d);
            if (ww_) waves_paint(*this, r.r() - ww_ - 14, r.cy(), 26, c);
        } else if (st == TIMER) {
            glyph(0xE73E, {r.x + 14, r.y, 24, r.h}, 18, c);
            text(timer_.focus ? T(L"Focus is over. Well done!", L"خلص وقت التركيز، عاش!") : T(L"Time is up", L"خلص الوقت"), {r.x + 48, r.y, r.w - 60, r.h}, 14, t, LEFT, 600);
        } else if (st == LANG) {
            Rc b{r.x + 8, r.cy() - 11, 34, 22};
            fill(b, 7 * th.radius, c);
            text(lang_short(), {b.x, b.y, b.w, b.h - 1}, 13, fade(th.on_accent, a), CENTER, 700);
            text(lang_long(), {b.r() + 10, r.y, r.w - 60, r.h - 1}, 14, t, LEFT, 600);
        } else if (st == PAGE) {
            isle_page_paint(*this, r, a);
        } else if (st == COPY && !isle_copy.acts.empty()) {
            isle_copy_paint(*this, r, a);
        } else if (st == COPY) {
            glyph(0xE8C8, {r.x + 14, r.y, 18, r.h}, 14, c);
            text(T(L"Copied", L"انتسخ"), {r.x + 40, r.y, r.w - 50, r.h - 1}, 13.5f, t, LEFT, 600);
        } else if (st == NOTE) {
            Rc b{r.x + 11, note_acts.empty() ? r.cy() - 20 : r.y + 11, 40, 40};
            fill(b, 20, note_now.col.a > 0 ? fade(note_now.col, a) : fade(th.fill2, a));
            if (auto* p = note_now.pic.empty() ? nullptr : icon(note_now.pic)) img(p, b.in(7), 0, a);
            else if (!note_now.emo.empty()) emoji(note_now.emo.c_str(), b, 21);
            else if (note_now.icon) glyph(note_now.icon, b, 17, c);
            if (note_now.col.a > 0) stroke(b, 20, fade(th.line, a));
            text(isle_way(note_now.title), {r.x + 62, r.y + 9, r.w - 80, 24}, 15, t, LEFT, 650), text(isle_way(note_now.sub), {r.x + 62, r.y + 32, r.w - 80, 20}, 12.5f, d);
            for (size_t i = 0, n = note_acts.size(); i < n && a > .3f; ++i) {
                float bw_ = (r.w - 24 - (n - 1) * 8) / n;
                button(id("nact", i), {r.x + 12 + i * (bw_ + 8), r.y + 62, bw_, 32}, 0, note_acts[i].t, [f = note_acts[i].f] { f(); }, note_acts[i].main);
            }
        } else if (st == MUSIC) {
            img(media.art.Get(), {r.x + 14, r.y + 14, 64, 64}, 15 * th.radius, a);
            if (!media.art) fill({r.x + 14, r.y + 14, 64, 64}, 15 * th.radius, th.fill), glyph(0xE8D6, {r.x + 14, r.y + 14, 64, 64}, 24, d);
            int vol = here >= 0 ? pg[here].vol : -1;
            hit(id("islgo"), {r.x + 14, r.y + 14, 64, 64}, [](const Ev& e) { if (e.kind == CLICK) song_go(); }, CLICK, T(L"To the program that plays it", L"روح عالبرنامج اللي مشغّلها"));
            hit(id("islgo2"), {r.x + 88, r.y + 13, r.w - 196, 42}, [](const Ev&) { song_go(); });
            if (pg.size() > 1) { // whose song it is
                Rc q{r.x + 60, r.y + 60, 24, 24};
                if (auto* p = icon(vol >= 0 ? vols[vol].path : media.app)) fill(q, 8, fade(rgb(0x101014), .9f * a)), img(p, q.in(3), 0, a);
            }
            text(media.title, {r.x + 92, r.y + 15, r.w - 200, 22}, 15, t, LEFT, 650);
            text(media.artist, {r.x + 92, r.y + 36, r.w - 200, 20}, 13, d);
            text(now, {r.r() - 90, r.y + 14, 74, 22}, 14, t, RIGHT, 700);
            if (ww && !fw) waves_paint(*this, r.r() - ww - 11, r.y + 47, 20, c);
            if (fw) { // the shelf is there as well
                Rc b{r.r() - fw - 14, r.y + 36, fw, 22};
                fill(b, 11, fade(th.fill2, a * (.6f + .4f * hov(id("islheld"))))), glyph(0xE838, {b.x + 7, b.y, 14, 22}, 11, c), text(held_, {b.x + 23, b.y, fw - 26, 21}, 12, t, LEFT, 600);
                hit(id("islheld"), b, [this](const Ev& e) { panel_open(L"shelf", e.rect, mon); }, CLICK, T(L"The files you put here", L"الملفات اللي حطيتها هون"));
            }
            const wchar_t ic[] = {0xE892, (wchar_t)(media.playing ? 0xE769 : 0xE768), 0xE893};
            for (int n = 0; n < 3; ++n) {
                Rc b{r.x + 88 + n * 38.f, r.y + 56, 32, 30};
                uint64_t k = id("isl", n);
                fill(b, 10 * th.radius, fade(n == 1 ? th.fill2 : th.fill, hov(k) * a + (n == 1 ? .5f : 0)));
                glyph(ic[n], b, 13, t);
                hit(k, b, [n](const Ev&) { media_cmd(n - 1); });
            }
            if (vol >= 0) vol_row(this, id("islvol"), vols[vol].path, {r.x + 212, r.y + 56, r.w - 234, 30}, a, false);
            float f = media.dur > 0 ? (float)(media.now() / media.dur) : 0;
            Rc b{r.x + 62, r.b() - 21, r.w - 124, 5};
            text(mmss(media.now()), {r.x + 14, b.y - 8, 44, 20}, 11, d), text(mmss(media.dur), {r.r() - 58, b.y - 8, 44, 20}, 11, d, RIGHT);
            fill(b, 3, th.fill2), fill({b.x, b.y, b.w * f, b.h}, 3, c);
            hit(id("islseek"), b.in(0, -7), [](const Ev& e) { if (media.dur > 0) media_seek(e.fx * media.dur); });
        } else if (st == APP) {
            Rc q{r.x + 14, r.y + 14, 64, 64};
            fill(q, 15 * th.radius, fade(th.fill, a));
            if (auto* p = icon(isl_app)) img(p, q.in(12), 0, a);
            else glyph(0xE767, q, 24, d);
            hit(id("islapgo"), {q.x, q.y, r.w - 130, q.h}, [](const Ev&) { sound_go(isl_app); }, CLICK, T(L"To this program", L"روح عالبرنامج"));
            text(here >= 0 ? pg[here].vol >= 0 ? vols[pg[here].vol].name : L"" : L"", {r.x + 92, r.y + 22, r.w - 200, 22}, 15, t, LEFT, 650);
            text(here >= 0 ? T(L"Makes a sound", L"طالع منه صوت") : T(L"Quiet now", L"سكت هسا"), {r.x + 92, r.y + 43, r.w - 200, 20}, 13, d);
            text(now, {r.r() - 90, r.y + 14, 74, 22}, 14, t, RIGHT, 700);
            vol_row(this, id("islapp"), isl_app, {r.x + 16, r.y + 86, r.w - 40, 28}, a, true);
        } else if (st == FILES) {
            bool drop = shelf_over != nullptr;
            if (drop) {
                Rc b = r.in(9);
                stroke(b, 18 * th.radius, fade(c, .8f), 1.6f), glyph(0xE896, {b.x, b.y + 14, b.w, 30}, 22, c);
                text(T(L"Drop them here, take them out where you need them", L"ارميهم هون، وخذهم وين ما بدك"), {b.x + 10, b.y + 48, b.w - 20, 22}, 13.5f, t, CENTER, 600);
            } else {
                text(fmt(shelf.size() == 1 ? T(L"%d file", L"ملف واحد") : T(L"%d files", L"\u200F%d ملفات"), (int)shelf.size()), {r.x + 18, r.y + 8, 150, 22}, 13, t, LEFT, 650);
                text(T(L"Drag out", L"اسحب لبرا"), {r.r() - 168, r.y + 8, 150, 22}, 12, d, RIGHT);
                int most = std::min<int>(6, (int)shelf.size());
                for (int n = 0; n < most; ++n) {
                    const wstring& f = shelf[shelf.size() - 1 - n]; // the newest first
                    Rc b{r.x + 14 + n * 50.f, r.y + 36, 46, 56};
                    uint64_t k = id("islf", n);
                    fill(b, 12 * th.radius, fade(th.fill2, a * hov(k)));
                    if (auto* p = icon(f)) img(p, {b.x + 9, b.y + 4, 28, 28}, 0, a);
                    else glyph(0xE8A5, {b.x, b.y, b.w, 36}, 20, d);
                    text(shelf_name(f), {b.x + 2, b.y + 35, b.w - 4, 18}, 10, d, CENTER);
                    hit(k, b, [this, f](const Ev& e) { if (e.kind == DOWN) held = 0, shelf_pull(this->h, {f}); }, DOWN, shelf_name(f));
                }
                Rc b{r.r() - 62, r.y + 36, 46, 56};
                uint64_t k = id("islall");
                fill(b, 12 * th.radius, fade(th.fill2, a * (.5f + .5f * hov(k)))), glyph(0xE712, {b.x, b.y, b.w, 36}, 16, t), text(T(L"All", L"الكل"), {b.x, b.y + 35, b.w, 18}, 10.5f, t, CENTER, 600);
                hit(k, b, [this](const Ev& e) { panel_open(L"shelf", e.rect, mon); });
            }
        } else if (st == DAY) {
            text(now, {r.x + 20, r.y + 10, 120, 40}, 30, t, LEFT, 600);
            text(date, {r.x + 20, r.y + 49, 190, 22}, 13, d);
            if (weather.ok) {
                emoji(weather_emoji(weather.code, weather.day), {r.r() - 118, r.y + 12, 40, 40}, 26);
                text(fmt(L"%.0f°", weather.t), {r.r() - 74, r.y + 10, 56, 40}, 26, t, RIGHT, 600);
                text(weather_text(weather.code), {r.r() - 138, r.y + 49, 120, 22}, 13, d, RIGHT);
            }
        } else {
            float x = r.x + 18;
            if (art) {
                x = r.x + 7;
                float f = media.dur > 0 ? (float)(media.now() / media.dur) : 1, cy = r.cy(), q = bh / 2 - 7;
                img(media.art.Get(), {x, cy - q, 2 * q, 2 * q}, q, a);
                ring(x + q, cy, q + 1.6f, 2, f, c, fade(th.fill2, a));
                x += 2 * q + 12;
                if (ww) waves_paint(*this, x - 1, cy, bh * .5f, c), x += ww;
            }
            text(now, {x, r.y, tw_ + 2, r.h - 1}, 14, t, LEFT, 700), x += tw_ + 8;
            if (watch) {
                if (pr.stage == 2) ring(x + 11, r.cy(), 7, 2.6f, 1 - pr.done, c, fade(th.fill2, a));
                else emoji(fast ? L"\U0001F319" : L"\U0001F54C", {x, r.y, 22, r.h}, 14);
                text(small_, {x + 26, r.y, dw - 22, r.h - 1}, 13, pr.stage ? t : d, LEFT, 600), x += dw;
            } else if (ball) emoji(L"\u26BD", {x, r.y, 22, r.h}, 13), text(small_, {x + 26, r.y, dw - 22, r.h - 1}, 13, t, LEFT, 600), x += dw;
            else if (!load.empty()) glyph(0xE896, {x, r.y, 22, r.h}, 12, c), text(small_, {x + 26, r.y, dw - 26, r.h - 1}, 13, d), x += dw;
            else if (dw) text(small_, {x, r.y, dw + 2, r.h - 1}, 13, d), x += dw;
            if (lw) ring(x + 9, r.cy(), 6, 2.4f, left_full, c, th.fill2), text(left_, {x + 22, r.y, lw, r.h - 1}, 13, t, LEFT, 600);
            if (lw && cfg.b("isle.timer", true) && !cfg.b("island.hover", true)) hit(id("islring"), {x - 2, r.y, lw - 4, r.h}, [](const Ev&) { timers_do(0); }, CLICK, T(L"Pause, or go on", L"وقّف أو كمّل"));
            x += lw;
            if (fw) glyph(0xE838, {x + 2, r.y, 16, r.h}, 12, c), text(held_, {x + 22, r.y, fw, r.h - 1}, 12.5f, t, LEFT, 600);
            if (mic) mic_mark(this, {r.r() - 40, r.cy() - 11, 32, 22}, a);
            float mr = r.r() - (mic ? 46 : 8);
            mr -= speak_mark(this, mr, r.cy(), a), mr -= near_mark(this, mr, r.cy(), a), mr -= hum_mark(this, mr, r.cy(), a), mr -= uses_mark(this, mr, r.cy(), a), isle_level(this, mr, r.cy(), a);
        }
        float still_a = std::clamp(springs_at(id("mix")), 0.f, 1.f);
        if (strip_h > 0) isle_strip(*this, {whole.x, whole.b() - row_h - strip_h, whole.w, strip_h}, still_a);
        if (row_h > 0) isle_row(*this, {whole.x, whole.b() - row_h, whole.w, row_h}, still_a, mon);
        if (pg.size() > 1 && st != TRACK) {
            Rc q{r.r() - 13, r.y, 13, r.h};
            dots(q.x + 3, q.cy() - to(id("turn"), 0, 17) * 30, (int)pg.size(), here);
            hit(id("dotsz"), q, [](const Ev&) { page_turn(1); }, CLICK, T(L"Scroll to the next sound", L"اسكرول للصوت اللي بعده"));
        }
        unclip();
    }
};

// ================================================================ the dock
struct DockItem { App app; vector<HWND> win; bool pin = false, on = false, flash = false; };
static std::unordered_map<wstring, ULONGLONG> bounce;
struct Dock;
static void peek_show(Dock* d, const DockItem& i, RECT r);
static void peek_hide(bool now = false);
static bool several_docks() { return GetSystemMetrics(SM_CMONITORS) > 1 && cfg.s("dock.screens", L"all") != L"main"; }

struct Dock : Surface {
    Dock() { stays = lays_itself = true; }
    ~Dock() { dockdir_leave(this); }
    vector<DockItem> items;
    RECT strip{};
    P2 grab;
    vector<std::pair<wstring, float>> spots; // the middle of each pinned program, and the glass under them
    Rc room;
    uint64_t peeked = 0;
    wstring sig;
    static constexpr const wchar_t* OWN = L"barq:own"; // the place of Barq's own windows
    bool own_any = false, own_on = false;
    bool veil = false;
    bool files_over = false; // something is dragged over it
    bool settled = true; // the room it keeps begins at the very edge of the screen
    bool roomy = false;  // it keeps room for itself
    int tries = 0;
    static float size() { return cfg.f("dock.size", 44); }
    static float pad() { return 8; }
    static float bar() { return size() + 2 * pad() + 4; }
    void build() {
        items.clear();
        bool here = cfg.b("dock.here", true);
        for (auto& p : pins) if (pin_here(p, mon)) items.push_back({p, {}, true});
        for (auto& w : wins) {
            if (here && w.mon != mon && !demo) continue;
            auto i = std::find_if(items.begin(), items.end(), [&](auto& x) { return x.app.key == w.key; });
            if (i == items.end()) items.push_back({{app_name(w), w.path, L"", w.key, L""}}), i = items.end() - 1;
            i->win.push_back(w.h), i->on |= w.h == fg, i->flash |= w.flash;
        }
        own_on = own_any = false;
        if (HWND f = GetForegroundWindow(); !demo) for (HWND w : own_windows()) { // the settings and whatever else of Barq is open
            if (here && MonitorFromWindow(w, MONITOR_DEFAULTTONEAREST) != mon) continue;
            if (!own_any) items.push_back({{T(L"Barq", L"برق"), exe_path(), L"", OWN, L""}});
            own_any = true, items.back().win.push_back(w), own_on |= w == f;
        }
        if (own_any) items.back().on = own_on;
        if (own_on) for (auto& i : items) if (i.app.key != OWN) i.on = false;
        wstring g = fmt(L"%d %d %d %.2f %.0f %.2f", strip.left, strip.right, strip.bottom, s, size(), cfg.f("dock.mag", .45f));
        for (auto& i : items) g += i.app.key + fmt(L"%d%d%d%d|", i.pin, (int)i.win.size(), i.on, i.flash);
        if (g == sig) return; // a new title alone changes nothing here
        sig = g;
        fit();
    }
    void keep_room() { // when it never hides
        int low = strip.bottom;
        settled = reserve(h, mon, ABE_BOTTOM, (int)((bar() + 10) * s), &low);
        strip.bottom = low;
    }
    void fit() { // the window is just wide enough for the icons at their largest
        int n = (int)items.size() + 2;
        float w = n * (size() + 8) + size() * 4 + 80, h_ = bar() + size() * cfg.f("dock.mag", .45f) + 26;
        int W_ = std::min((int)(w * s), (int)(strip.right - strip.left)), H_ = (int)(h_ * s);
        int x = (strip.left + strip.right - W_) / 2, y = strip.bottom - H_;
        if (W_ != pw || H_ != ph || x != px || y != py) place(x, y, W_, H_);
        touch();
    }
    bool covered() {
        if (arranging) return false;
        wstring m = cfg.s("dock.mode", L"smart");
        if (m == L"auto") return true;
        if (m != L"smart") return false;
        RECT r, me{px, strip.bottom - (int)(bar() * s) - 8, px + pw, strip.bottom}, x;
        for (auto& w : wins) if (w.mon == mon && !w.min && GetWindowRect(w.h, &r) && IntersectRect(&x, &r, &me)) return true;
        return false;
    }
    LRESULT message(UINT m, WPARAM, LPARAM, bool&) override {
        if (m == WM_MOUSEMOVE) touch();
        return 0;
    }
    void left() override { peek_hide(); peeked = 0; }
    void use(const DockItem& i, const Ev& e) {
        peek_hide(true);
        if (e.kind == CLICK && dockdir_is(i.app) && cfg.b("dock.folders", true)) return dockdir_open(i.app, e.rect, mon);
        const bool own = i.app.key == OWN;
        if (own && e.kind == MCLICK) return;
        if (i.win.empty() || e.kind == MCLICK) {
            bounce[i.app.key] = GetTickCount64();
            App a = i.app;
            launch(a);
            return;
        }
        HWND fg = own ? GetForegroundWindow() : ::fg;
        if (!own && own_window(GetForegroundWindow())) fg = nullptr; // one of Barq's own stands in front of it
        auto at = fg && !IsIconic(fg) ? std::find(i.win.begin(), i.win.end(), fg) : i.win.end(); // one that was just put away is not in front any more
        if (e.kind == WHEEL) { if (i.win.size() > 1) activate(i.win[at == i.win.end() ? 0 : (at - i.win.begin() + (e.wheel < 0 ? 1 : i.win.size() - 1)) % i.win.size()]); return; }
        if (at == i.win.end()) activate(i.win[0]);
        else if (i.win.size() > 1) activate(i.win[(at - i.win.begin() + 1) % i.win.size()]);
        else ShowWindowAsync(fg, SW_MINIMIZE);
    }
    static void menu_more(vector<std::pair<int, wstring>>& v, int n, HWND h, const wstring& key) { // for one window: n the small picture, n + 1 its home
        if (cfg.b("pip.on", true)) v.push_back({n, pip_has(h) ? T(L"No small live window", L"شيل النافذة المصغّرة الحيّة") : T(L"Small live window", L"نافذة مصغّرة حيّة")});
        if (cfg.b("nest.on", true)) v.push_back({n + 1, nest_has(key) ? T(L"Its home is here now", L"انقل بيته لهون") : T(L"Its home is here", L"هون بيته")});
    }
    void menu(DockItem i, POINT p) {
        peek_hide(true);
        vector<std::pair<int, wstring>> v;
        if (i.app.key == OWN) {
            for (size_t n = 0; n < i.win.size(); ++n) { wchar_t t[64]{}; GetWindowTextW(i.win[n], t, 60), v.push_back({100 + (int)n, t}); }
            v.push_back({0, L""}), v.push_back({11, T(L"Barq settings", L"إعدادات برق")}), v.push_back({4, i.win.size() > 1 ? T(L"Close all windows", L"إغلاق كل النوافذ") : T(L"Close", L"إغلاق")});
            int r = popup(host, p, v);
            if (r >= 100) activate(i.win[r - 100]);
            if (r == 11) settings_open();
            if (r == 4) for (HWND w : i.win) PostMessageW(w, WM_CLOSE, 0, 0);
            return;
        }
        auto late = lately(i.app, i.win, 6);
        for (size_t n = 0; n < late.size(); ++n) { wstring t = shelf_name(late[n]); v.push_back({200 + (int)n, L"\u200E" + (t.size() > 48 ? t.substr(0, 30) + L"…" + t.substr(t.size() - 15) : t.empty() ? late[n] : t)}); }
        if (!late.empty()) v.push_back({0, L""});
        for (size_t n = 0; n < i.win.size() && n < 10; ++n) {
            wchar_t t[64]{};
            GetWindowTextW(i.win[n], t, 60);
            v.push_back({100 + (int)n, t});
        }
        if (!i.win.empty()) v.push_back({0, L""});
        v.push_back({1, i.win.empty() ? T(L"Open", L"فتح") : T(L"New window", L"نافذة جديدة")});
        if (!dockdir_is(i.app)) v.push_back({2, T(L"Run as administrator", L"تشغيل كمسؤول")});
        v.push_back({3, i.pin ? T(L"Remove from dock", L"إزالة من الدوك") : T(L"Keep in dock", L"تثبيت بالدوك")});
        if (i.pin && several_docks()) v.push_back({13, i.app.on.empty() ? T(L"Only in this dock", L"بس بدوك هالشاشة") : T(L"In the docks of all screens", L"بدوك كل الشاشات")});
        HWND one = i.win.empty() ? nullptr : std::find(i.win.begin(), i.win.end(), fg) != i.win.end() ? fg : i.win[0];
        int pale = one ? win_pale(one) : 100;
        if (one) v.push_back({6, wstring(win_on_top(one) ? L"✓  " : L"") + T(L"Always in front", L"فوق الكل دايماً")}), v.push_back({7, pale < 100 ? T(L"Solid again", L"رجّعها مش شفافة") : T(L"See-through", L"شفافة")}), menu_more(v, 10, one, i.app.key);
        if (nest_has(i.app.key) && cfg.b("nest.on", true)) v.push_back({12, T(L"Forget its home", L"انسى بيته")});
        if (cfg.b("limit.on", true) && !dockdir_is(i.app)) v.push_back({14, T(L"Time limit...", L"حد وقت لليوم...")});
        if (!i.win.empty()) v.push_back({4, i.win.size() > 1 ? T(L"Close all windows", L"إغلاق كل النوافذ") : T(L"Close", L"إغلاق")});
        if (!i.win.empty() && stop_can(i.app.target)) v.push_back({9, T(L"End task", L"إنهاء المهمة (End task)")});
        v.push_back({0, L""}), v.push_back({8, T(L"Arrange by dragging", L"تعديل بالسحب")}), v.push_back({5, T(L"Dock settings", L"إعدادات الدوك")});
        int r = popup(host, p, v);
        if (r >= 200) lately_open(i.app, late[r - 200]);
        else if (r >= 100) activate(i.win[r - 100]);
        else if (r == 1) bounce[i.app.key] = GetTickCount64(), launch(i.app);
        else if (r == 2) launch(i.app, true);
        else if (r == 3) {
            if (i.pin) pin_off(i.app, mon);
            else {
                App a = i.app;
                for (auto& p : pins) if (p.key == a.key) a = p, a.on += L"," + mon_name(mon); // another dock has it
                if (!pinned(a.key) && cfg.b("dock.each", false) && several_docks()) a.on = mon_name(mon);
                pin(a, true);
            }
            shell_update(true);
        } else if (r == 13) pin_only(i.app, i.app.on.empty() ? mon : nullptr), shell_update(true), settings_touch();
        else if (r == 14) limit_menu(i.app, p);
        else if (r == 4) for (HWND w : i.win) PostMessageW(w, WM_CLOSE, 0, 0);
        else if (r == 9) stop_windows(i.win, i.app.name);
        else if (r == 5) settings_open(L"dock");
        else if (r == 8) arrange_open(1);
        else if (r == 6) win_top(one);
        else if (r == 10) pip_flip(one);
        else if (r == 11) nest_set(one);
        else if (r == 12) nest_drop(i.app.key);
        else if (r == 7) win_pale_set(one, pale < 100 ? 100 : 75);
    }
    void paint() override {
        float I = size(), G = 6, mag = cfg.f("dock.mag", .45f), B = bar();
        bool over = covered();
        if (hot) lately_ready();
        float act = to(id("act"), hot && !arranging && carry.kind != 2 ? 1.f : 0.f, 18), off = to(id("off"), over && !hot ? 1.f : 0.f, 16);
        float down = off * (B + 12);
        if (over) /* also while it is out, or a mouse that rests there would send it up and down */ fill({0, H() - 3, W(), 3}, 0, rgb(0, 1.2f / 255)), hit(id("edge"), {0, H() - 3, W(), 3}, nullptr, CLICK);
        struct Slot { int kind, n; float w, x, k; }; // kind 0 start 1 app 2 line 3 bin
        vector<Slot> v;
        if (cfg.b("dock.start", true)) v.push_back({0, 0});
        bool line_ = false, any = false;
        for (int n = 0; n < (int)items.size(); ++n) {
            if (!items[n].pin && !line_ && any) v.push_back({2, 0}), line_ = true;
            v.push_back({1, n}), any = true;
        }
        if (cfg.b("dock.bin", true)) v.push_back({2, 1}), v.push_back({3, 0});
        float all = 0, bars = 0; // smaller icons rather than some beyond the edge of the screen
        for (auto& q : v) q.kind == 2 ? bars += 9 : all += 1;
        if (all > 0) I = std::clamp((W() - bars - 2 * pad() - 24) / all - G, 18.f, I);
        all = 0;
        for (auto& q : v) q.w = q.kind == 2 ? 9 : I + G, q.x = all, all += q.w;
        float x0 = W() / 2 - all / 2, grown = 0;
        for (auto& q : v) {
            float d = (mx - (x0 + q.x + q.w / 2)) / (I * 1.35f);
            q.k = q.kind == 2 || mx < -1e5f ? 0 : act * mag * expf(-d * d);
            grown += q.k * I;
        }
        if (mx < -1e5f) for (auto& q : v) q.k = 0;
        P2 o = oled_shift(mon);
        float x = W() / 2 - (all + grown) / 2 + o.x / s, by = H() - B - 6 + down + std::clamp(o.y / s, -4.f, 4.f);
        Rc back{x - pad(), by, all + grown + 2 * pad(), B};
        if (h) { // for the characters, which walk on it
            const std::pair<const wchar_t*, float> at[] = {{L"BarqL", px + back.x * s}, {L"BarqT", py + back.y * s}, {L"BarqR", px + back.r() * s}};
            for (auto& [n, v] : at) SetPropW(h, n, (HANDLE)(INT_PTR)((int)std::lround(v) + 100000));
            season_dock();
        }
        float bx = to(id("bx"), back.x, 26), bw_ = to(id("bw"), back.w, 26);
        room = back, spots.clear();
        back.x = bx, back.w = bw_;
        shadow(back, 20 * th.radius, 12, .09f);
        glass(back, 20 * th.radius);
        float low = std::max(B, H() - by); // down to the edge of the screen: the gap below belongs to it
        if (low > B) fill({back.x, back.b(), back.w, H() - back.b()}, 0, rgb(0, 1.2f / 255)); // what is quite clear does not feel the mouse
        hit(id("dockback"), {back.x, back.y, back.w, low}, [](const Ev& e) { if (e.kind == RCLICK) menu_shell(e.screen, L"dock", 1); }, RCLICK);
        for (auto& q : v) {
            float z = I * (1 + q.k), w = q.w + q.k * I;
            if (q.kind == 2) {
                line(x + w / 2, by + 14, x + w / 2, by + B - 14, th.line, 1);
                x += w;
                continue;
            }
            uint64_t k = q.kind == 1 ? idw("dock", items[q.n].app.key) : id("dockfix", q.kind);
            float px_ = to(k ^ 77, x, 26), lift = 0;
            Rc r{px_ + (w - z) / 2, by + B - pad() - 4 - (size() - I) / 2 - z, z, z};
            if (q.kind == 0) {
                Rc g = r.in(z * .06f);
                fill(g, g.h * .28f * th.radius, mix(th.accent, rgb(0xffffff), .10f * hov(k)));
                glyph(0xE945, g, g.h * .56f, th.on_accent);
                if (own_any) { float dw = to(k ^ 99, own_on ? 16.f : 5.f, 22); fill({px_ + w / 2 - dw / 2, by + B - 6.5f, dw, 3.5f}, 2, own_on ? th.accent : fade(th.text, .55f)); }
                hit(k, {px_, by, w, low}, [m = mon](const Ev& e) { if (e.kind == RCLICK) start_menu(e.screen); else panel_open(L"start", e.rect, m); }, CLICK | RCLICK, T(L"Start", L"ابدأ"));
                if (arranging) hit(k, {px_, by, w, low}, nullptr), arrange_badge(*this, id("startx"), r.x - 5, r.y - 5, [] { cfg.set("dock.start", false); });
            } else if (q.kind == 3) {
                static const wstring bin = L"::{645FF040-5081-101B-9F08-00AA002F954E}";
                if (auto* b = icon(bin)) img(b, r);
                else glyph(0xE74D, r, z * .5f, th.text);
                hit(k, {px_, by, w, low}, [](const Ev& e) {
                    if (e.kind == CLICK) return run(L"explorer.exe", L"shell:RecycleBinFolder");
                    if (popup(host, e.screen, {{1, T(L"Empty the Recycle Bin...", L"تفريغ سلة المحذوفات...")}}) == 1) bg([] { SHEmptyRecycleBinW(nullptr, nullptr, 0); }); // Windows asks first
                }, CLICK | RCLICK, T(L"Recycle Bin", L"سلة المحذوفات"));
                if (arranging) hit(k, {px_, by, w, low}, nullptr), arrange_badge(*this, id("binx"), r.x - 5, r.y - 5, [] { cfg.set("dock.bin", false); });
            } else {
                auto& i = items[q.n];
                if (i.pin) spots.push_back({i.app.key, x + w / 2});
                bool held_ = carry.kind == 2 && carry.app.key == i.app.key; // it hangs on the mouse, here is its place
                if (auto f = bounce.find(i.app.key); f != bounce.end()) { // jumps until it is there
                    float t = (GetTickCount64() - f->second) / 1000.f;
                    if (t > 2.4f || (t > .45f && !i.win.empty())) bounce.erase(f);
                    else lift = 16 * std::abs(sinf(t * 6.6f)), set_to(id("tick"), 0), to(id("tick"), 1);
                }
                r.y -= lift;
                if (held_) fill(r.in(z * .06f), z * .26f * th.radius, fade(th.accent, .20f)), stroke(r.in(z * .06f), z * .26f * th.radius, fade(th.accent, .75f), 1.4f);
                else if (auto* b = icon(i.app.target)) img(b, r);
                else {
                    fill(r.in(z * .08f), z * .24f, th.fill2);
                    text(i.app.name.substr(0, 1), r, z * .42f, th.text, CENTER, 600);
                }
                if (!i.win.empty()) {
                    float dw = to(k ^ 99, i.on ? 16.f : 5.f, 22);
                    fill({px_ + w / 2 - dw / 2, by + B - 6.5f, dw, 3.5f}, 2, i.flash ? rgb(0xffa726) : i.on ? th.accent : fade(th.text, .55f));
                }
                if (i.flash) fill({r.r() - 11, r.y - 1, 11, 11}, 5.5f, rgb(0xff5252));
                hit(k, {px_, by - 6, w, low + 6}, [this, i, x](const Ev& e) {
                    if (e.kind == DOWN) { grab = {e.x, e.y}; return; }
                    if (e.kind == DRAG) {
                        if ((i.pin || arranging || toss_on()) && i.app.key != OWN && std::hypot(e.x - grab.x, e.y - grab.y) > 9) peek_hide(true), carry_begin({i.pin || arranging ? 2 : 4, false, false, i.app.key, i.app.name, i.app, 0, this, true}, e.screen);
                        return;
                    }
                    if (e.kind == RCLICK) menu(i, e.screen);
                    else if (!arranging) use(i, e);
                }, CLICK | RCLICK | MCLICK | WHEEL | DOWN | DRAG, i.win.empty() || !cfg.b("dock.peek", true) ? i.app.name : L"");
                if (arranging && i.pin && !carry.kind) arrange_badge(*this, k ^ 55, r.x - 5, r.y - 5, [a = i.app, m = mon] { pin_off(a, m), shell_update(true); });
                if (hot == k && peeked != k && !held && !arranging && !files_over) {
                    peeked = k;
                    if (!i.win.empty() && cfg.b("dock.peek", true)) {
                        RECT rr{px + (int)(px_ * s), py + (int)(by * s), px + (int)((px_ + w) * s), py + ph};
                        peek_show(this, i, rr);
                    } else peek_hide();
                }
            }
            x += w;
        }
        if (hot == id("dockback") || !hot) peeked = 0;
    }
};

// ================================================================ live pictures of the windows above the dock
struct Peek : Surface {
    DockItem item;
    vector<HTHUMBNAIL> thumbs;
    static constexpr float TW = 208, TH = 128;
    int most = 6;
    void clear() { for (auto t : thumbs) DwmUnregisterThumbnail(t); thumbs.clear(); }
    void closed() override { clear(); }
    void left() override { peek_hide(); }
    LRESULT message(UINT m, WPARAM, LPARAM, bool&) override { if (m == WM_MOUSEMOVE) KillTimer(host, 79); return 0; }
    void set(const DockItem& i, RECT near_, HMONITOR m) {
        clear();
        item = i, mon = m, s = dpi_of(m);
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        most = std::clamp((int)((mi.rcMonitor.right - mi.rcMonitor.left) / s - 34) / (int)(TW + 10), 1, 6); // an upright screen has room for fewer
        int n = std::min(most, (int)i.win.size());
        int w = (int)((n * (TW + 10) + 26) * s), hh = (int)((TH + 62) * s);
        int x = std::clamp((int)(near_.left + near_.right) / 2 - w / 2, (int)mi.rcMonitor.left + 4, std::max((int)mi.rcMonitor.left + 4, (int)mi.rcMonitor.right - w - 4));
        place(x, near_.top - hh - 2, w, hh);
        show(false), touch();
        SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        for (int k = 0; k < n; ++k) {
            HTHUMBNAIL t;
            if (lock_hides(i.win[k]) || FAILED(DwmRegisterThumbnail(h, i.win[k], &t))) continue;
            thumbs.push_back(t);
            SIZE z{1, 1};
            DwmQueryThumbnailSourceSize(t, &z);
            float q = std::min(TW / std::max(1L, z.cx), TH / std::max(1L, z.cy)), tw_ = z.cx * q, th_ = z.cy * q;
            float X = 18 + k * (TW + 10) + (TW - tw_) / 2, Y = 40 + (TH - th_) / 2;
            DWM_THUMBNAIL_PROPERTIES p{DWM_TNP_VISIBLE | DWM_TNP_RECTDESTINATION | DWM_TNP_OPACITY | DWM_TNP_SOURCECLIENTAREAONLY};
            p.fVisible = TRUE, p.opacity = 255, p.fSourceClientAreaOnly = FALSE;
            p.rcDestination = {(int)(X * s), (int)(Y * s), (int)((X + tw_) * s), (int)((Y + th_) * s)};
            DwmUpdateThumbnailProperties(t, &p);
        }
    }
    void paint() override {
        glass({6, 6, W() - 12, H() - 12}, 18 * th.radius, .25f);
        for (int k = 0; k < std::min(most, (int)item.win.size()); ++k) {
            HWND w = item.win[k];
            Rc c{13 + k * (TW + 10), 10, TW + 10, H() - 20};
            uint64_t i = id("peek", k), q = id("peekx", k);
            fill(c, 13 * th.radius, fade(th.fill2, std::max(hov(i), hov(q))));
            wchar_t t[128]{};
            GetWindowTextW(w, t, 128);
            text(t, {c.x + 10, c.y + 2, c.w - 42, 26}, 12.5f, th.text, LEFT, 500);
            hit(i, c, [w](const Ev& e) { peek_hide(true); if (e.kind == MCLICK) PostMessageW(w, WM_CLOSE, 0, 0); else activate(w); }, CLICK | MCLICK);
            iconbtn(q, {c.r() - 30, c.y + 3, 24, 24}, 0xE711, [w] { PostMessageW(w, WM_CLOSE, 0, 0), peek_hide(true); }, L"", 10);
        }
    }
};
static Peek* peek = nullptr;
static struct { Dock* d; DockItem i; RECT r; } peek_next;
static void peek_show(Dock* d, const DockItem& i, RECT r) {
    if (demo) return;
    peek_next = {d, i, r};
    KillTimer(host, 79);
    bool open_ = peek && peek->shown;
    SetTimer(host, 78, open_ ? 60 : 380, [](HWND h, UINT, UINT_PTR t, DWORD) {
        KillTimer(h, t);
        if (!peek_next.d || !peek_next.d->hot) return;
        if (!peek) peek = new Peek, peek->create(true);
        peek->set(peek_next.i, peek_next.r, peek_next.d->mon);
    });
}
static void peek_hide(bool now) {
    KillTimer(host, 78);
    if (!peek || !peek->shown) return;
    if (now) { KillTimer(host, 79); peek->hide(); return; }
    SetTimer(host, 79, 220, [](HWND h, UINT, UINT_PTR t, DWORD) {
        KillTimer(h, t);
        if (peek && !peek->hot) peek->hide();
    });
}

// ================================================================ all screens
struct Screen { HMONITOR m; Bar* bar = nullptr; Island* isl = nullptr; Dock* dock = nullptr; bool full = false; };
static vector<Screen> screens;

static wstring screen_name(HMONITOR m) {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof mi;
    GetMonitorInfoW(m, &mi);
    return mi.szDevice;
}
// What is right already stays where it is: a larger dock is no reason for the bar to go and come back.
void shell_build(bool anew) {
    if (demo) return;
    peek_hide(true);
    auto drop = [](auto*& x) { if (x) unreserve(x->h), x->hide(), x->dead = true, x = nullptr; };
    vector<HMONITOR> ms;
    EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR m, HDC, LPRECT, LPARAM l) -> BOOL { ((vector<HMONITOR>*)l)->push_back(m); return TRUE; }, (LPARAM)&ms);
    for (auto& s : screens) if (anew || std::find(ms.begin(), ms.end(), s.m) == ms.end()) drop(s.bar), drop(s.isl), drop(s.dock), s.m = nullptr;
    std::erase_if(screens, [](auto& s) { return !s.m; });
    wstring where_bar = cfg.s("bar.screens", L"all"), where_dock = cfg.s("dock.screens", L"all");
    for (HMONITOR m : ms) {
        auto old = std::find_if(screens.begin(), screens.end(), [&](auto& s) { return s.m == m; });
        if (old == screens.end()) screens.push_back({m}), old = screens.end() - 1;
        Screen& sc = *old;
        MONITORINFO mi{sizeof mi};
        GetMonitorInfoW(m, &mi);
        bool main = mi.dwFlags & MONITORINFOF_PRIMARY;
        RECT r = mi.rcMonitor;
        float s = dpi_of(m);
        auto ok = [&](const wstring& w) { return w == L"all" || (w == L"main" && main) || (w == L"side" && !main); };
        auto there = [&](auto*& x, bool want, bool topmost, const wchar_t* title) { // true: it is a new one
            if (!want) return drop(x), false;
            if (x) return false;
            x = new std::remove_reference_t<decltype(*x)>, x->mon = m, x->s = s, x->create(topmost, title);
            return true;
        };
        bool fresh = there(sc.bar, ok(where_bar) && cfg.b("bar.on", true), true, L"Barq");
        if (int full = (int)((bar_h() + 2 * gap_top) * s); sc.bar && (fresh || sc.bar->ph != full)) {
            sc.bar->place(r.left, r.top, r.right - r.left, full);
            reserve(sc.bar->h, m, ABE_TOP, full - (int)(gap_top / 2 * s), nullptr);
            fresh && !sc.full ? sc.bar->show() : sc.bar->touch();
        }
        if (there(sc.isl, ok(where_bar) && cfg.b("island.on", true), true, L"Barq")) {
            int w = (int)(460 * s);
            sc.isl->place((r.left + r.right - w) / 2, r.top, w, (int)((bar_h() + gap_top + 24) * s));
            if (!sc.full) sc.isl->show();
            shelf_open_for(sc.isl);
        } else if (sc.isl) sc.isl->touch();
        fresh = there(sc.dock, ok(where_dock) && cfg.b("dock.on", true), true, L"Barq dock");
        if (!sc.dock) continue;
        if (fresh) dockdir_take(sc.dock);
        bool roomy = cfg.s("dock.mode", L"smart") == L"always";
        if (!roomy && sc.dock->roomy) unreserve(sc.dock->h);
        if (!roomy) sc.dock->settled = true;
        sc.dock->strip = r, sc.dock->roomy = roomy, sc.dock->sig.clear();
        if (roomy) sc.dock->keep_room();
        sc.dock->build();
        if (fresh && !sc.full) sc.dock->show();
    }
    shell_full_screen();
}
void shell_room() { // Explorer was not there when it was asked for the first time
    for (auto& s : screens) {
        if (s.bar) reserve(s.bar->h, s.m, ABE_TOP, s.bar->ph - (int)(gap_top / 2 * s.bar->s), nullptr);
        if (s.dock && s.dock->roomy) s.dock->tries = 0, s.dock->keep_room(), s.dock->build();
    }
}
void shell_settle() {
    for (auto& s : screens) {
        if (!s.dock || s.dock->settled || s.full) continue;
        int n = ++s.dock->tries;
        if (n > 12 && n % 60) continue;
        taskbar_nudge(n == 5);
        s.dock->keep_room(), s.dock->build();
    }
}
void shell_update(bool layout) {
    for (auto& s : screens) {
        if (s.bar) if (auto g = s.bar->signature(); g != s.bar->sig) s.bar->sig = g, s.bar->touch();
        if (s.isl && !layout) s.isl->touch();
        if (s.dock && layout) s.dock->build();
    }
}
void shell_arrange() {
    for (auto& s : screens) for (Surface* x : {(Surface*)s.bar, (Surface*)s.dock}) if (x) x->touch();
}
static wstring next_of(const vector<std::pair<wstring, float>>& v, float x, const wstring& but) {
    for (auto& [k, c] : v) if (k != but && c > x) return k;
    return L"";
}
int bar_spot(POINT p, wstring& before) {
    for (auto& s : screens) {
        if (!s.bar || !s.bar->shown) continue;
        float x = (p.x - s.bar->px) / s.bar->s, y = (p.y - s.bar->py) / s.bar->s;
        if (x < 0 || y < 0 || x >= s.bar->W() || y > s.bar->H() + 24) continue;
        int z = x > s.bar->W() / 2;
        before = next_of(s.bar->spots[z], x, carry.id);
        return z;
    }
    return -1;
}
bool dock_under(Surface* d, POINT p, App& a, vector<HWND>& win, RECT& at) {
    auto* k = dynamic_cast<Dock*>(d);
    if (!k) return false;
    float x = (p.x - k->px) / k->s, y = (p.y - k->py) / k->s;
    for (size_t n = k->hits.size(); n-- > 0;) {
        auto& h = k->hits[n];
        if (!h.r.has(x, y)) continue;
        for (auto& i : k->items) if (h.id == idw("dock", i.app.key)) {
            if (i.app.key == Dock::OWN) return false;
            a = i.app, win = i.win, at = {k->px + (int)(h.r.x * k->s), k->py + (int)(h.r.y * k->s), k->px + (int)(h.r.r() * k->s), k->py + (int)(h.r.b() * k->s)};
            return true;
        }
    }
    return false;
}
void dock_held(Surface* d, const POINT* p) { // no messages of the mouse come while something is dragged: this stands in for them
    if (auto* k = dynamic_cast<Dock*>(d)) k->files_over = p != nullptr;
    d->mx = p ? (p->x - d->px) / d->s : -1e6f, d->my = p ? (p->y - d->py) / d->s : -1e6f, d->hot = 0;
    if (p) { d->hot = id("files"); for (size_t n = d->hits.size(); n-- > 0;) if (d->hits[n].r.has(d->mx, d->my)) { d->hot = d->hits[n].id; break; } }
    d->touch();
}
bool dock_spot(POINT p, wstring& before, HMONITOR* m) {
    for (auto& s : screens) {
        if (!s.dock || !s.dock->shown) continue;
        float x = (p.x - s.dock->px) / s.dock->s, y = (p.y - s.dock->py) / s.dock->s, by = Dock::size() + 6;
        if (x < s.dock->room.x - by || x > s.dock->room.r() + by || y < s.dock->room.y - 44 || y > s.dock->H()) continue;
        if (m) *m = s.m;
        return before = next_of(s.dock->spots, x, carry.app.key), true;
    }
    return false;
}
// Windows sometimes leaves a window that belongs above all others below ordinary ones, although it still says it is on top.
static HWND over_it(HWND h) { // the ordinary window that lies above it
    static vector<HWND> always;                  // some of Windows' own are above everything; nothing helps against them
    HWND who = nullptr;
    auto look = [&] {
        who = nullptr;
        int n = 0;
        for (HWND a = GetWindow(h, GW_HWNDPREV); a && n < 200 && !who; a = GetWindow(a, GW_HWNDPREV), ++n) {
            DWORD cloaked = 0;
            if (!IsWindowVisible(a) || GetWindowLongW(a, GWL_EXSTYLE) & WS_EX_TOPMOST || std::find(always.begin(), always.end(), a) != always.end()) continue;
            if (FAILED(DwmGetWindowAttribute(a, DWMWA_CLOAKED, &cloaked, sizeof cloaked)) || !cloaked) who = a;
        }
        return who != nullptr;
    };
    if (!look() && GetWindowLongW(h, GWL_EXSTYLE) & WS_EX_TOPMOST) return nullptr;
    const UINT f = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, f);
    if (look()) SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, f), SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, f);
    if (look()) { if (always.size() > 40) always.clear(); always.push_back(who); }
    return who;
}
static void rise(Surface* x) { if (x && x->shown && !x->closing && x->h) over_it(x->h); }
void shell_full_screen() {
    bool join = cfg.b("bar.join", true);
    for (auto& s : screens) {
        if (s.bar) {
            bool j = join && std::any_of(wins.begin(), wins.end(), [&](auto& w) { return w.mon == s.m && !w.min && IsZoomed(w.h); });
            if (j != s.bar->joined) s.bar->joined = j, s.bar->touch();
        }
        if (s.dock) if (bool v = s.dock->covered(); v != s.dock->veil) s.dock->veil = v, s.dock->touch();
        bool f = calm_on || full_screen(s.m);
        if (!f && !s.full) rise(s.bar), rise(s.isl), rise(s.dock);
        if (f == s.full) continue;
        s.full = f;
        for (Surface* x : {(Surface*)s.bar, (Surface*)s.isl, (Surface*)s.dock})
            if (x) f ? x->hide() : x->show();
    }
}
bool islands_wave(bool draw) {
    bool any = false;
    for (auto& s : screens) if (s.isl && !s.full && s.isl->shown && !s.isl->closing && (s.isl->state == Island::REST || s.isl->state == Island::MUSIC || s.isl->state == Island::TRACK)) { any = true; if (draw) waves_over(*s.isl, true, 0); }
    return any;
}
bool islands_level(bool draw) {
    bool any = false;
    for (auto& s : screens) if (s.isl && !s.full && s.isl->shown && !s.isl->closing && s.isl->state == Island::REST) { any = true; if (draw) waves_over(*s.isl, true, 1); }
    return any;
}
static P2 bar_ends(HMONITOR m) { for (auto& s : screens) if (s.m == m && s.bar && s.bar->shown && s.bar->ends[0] >= 0) return {s.bar->W() / 2 - s.bar->ends[0], s.bar->ends[1] - s.bar->W() / 2}; return {1e4f, 1e4f}; }
bool island_hot(HMONITOR m) { for (auto& s : screens) if (s.m == m && s.isl && s.isl->hot && !isle_is_second(s.isl->hot)) return true; return false; }
bool island_seen_on(HMONITOR m) { for (auto& s : screens) if (s.m == m && s.isl && s.isl->shown && !s.full) return true; return false; }
void isle_drop() {
    say_until = 0, isle_copy = {};
    for (auto& s : screens) if (s.isl) s.isl->still = s.isl->hot != 0, s.isl->touch();
}
static void said_over() { // what nobody can press any more is forgotten, with the pictures and words in it
    for (auto& s : screens) if (s.isl && s.isl->held_open()) return;
    ULONGLONG n = GetTickCount64();
    if (n >= say_until) isle_copy = {};
    if (n >= note_until && !note_acts.empty()) note_acts.clear(), note_body = nullptr;
}
void island_touch_all() { for (auto& s : screens) if (s.isl) s.isl->touch(); }
bool island_seen() { return std::any_of(screens.begin(), screens.end(), [](auto& s) { return s.isl && s.isl->shown && !s.full; }); }
void island_touch() { for (auto& s : screens) if (s.isl && s.isl->state != Island::REST) s.isl->touch(); }
static void page_turn(int by) {
    static ULONGLONG last;
    if (GetTickCount64() - last < 140) return; // one page for one turn of the wheel
    last = GetTickCount64();
    auto v = pages();
    int n = (int)v.size(), at = page_at(v);
    if (n < 2) return;
    Page q = v[at < 0 ? by > 0 ? 0 : n - 1 : (at + by + n) % n];
    if (q.app) isl_app = q.key; else isl_app.clear(), media_pick(q.key);
    say_until = 0;
    for (auto& s : screens) if (s.isl) s.isl->set_to(id("turn"), by > 0 ? 1.f : -1.f), s.isl->touch();
}
static void pages_tick() { // who makes a sound is asked only while somebody looks
    static ULONGLONG seen;
    bool open_ = false;
    for (auto& s : screens) open_ |= s.isl && s.isl->hot && s.isl->state >= Island::MUSIC;
    if (open_) { seen = GetTickCount64(); if (vols_wanted) vols_read(); }
    else if (vols_wanted && GetTickCount64() - seen > 2500) vols_wanted = false, isl_app.clear(), vols_drop();
}
void shell_tick() {
    static wstring last_time;
    pages_tick();
    wstring now = time_text();
    PrayNow p;
    Fast fa;
    bool live = (media.any && media.playing) || (pray_watch(p) && p.stage == 2) || (fast_watch(fa) && fa.left < 602) || !down_line().empty() || !match_line().empty();
    for (auto& s : screens) {
        if (s.full) continue;
        if (s.bar) if (auto g = s.bar->signature(); g != s.bar->sig) s.bar->sig = g, s.bar->touch();
        if (s.isl && (now != last_time || live || timers_any() || s.isl->state < Island::REST)) s.isl->touch();
    }
    last_time = now;
}
void note_say(const Note& n, int ms, bool all) {
    if (demo || isle_shows || (hushed() && !n.now)) return;
    POINT p{};
    GetCursorPos(&p);
    note_acts.clear(), note_body = nullptr;
    tone(TONE_NOTE);
    note_now = n, note_until = GetTickCount64() + ms, note_on = all ? nullptr : MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    say_until = 0;
    for (auto& s : screens) if (s.isl) s.isl->touch();
    SetTimer(host, 93, ms + 30, [](HWND h, UINT, UINT_PTR t, DWORD) {
        KillTimer(h, t), said_over();
        for (auto& s : screens) if (s.isl) s.isl->touch();
    });
}
void note_ask(const Note& n, int ms, vector<NoteAct> acts, std::function<void()> body, bool all) { Note m = n; m.now = true, note_say(m, ms, all), note_acts = std::move(acts), note_body = std::move(body); }
void note_drop() { for (auto& s : screens) if (s.isl && s.isl->hot) s.isl->still = true; note_until = 0, note_acts.clear(), note_body = nullptr; for (auto& s : screens) if (s.isl) s.isl->touch(); }
bool note_busy() { return GetTickCount64() < note_until; }
static const ULONGLONG born = GetTickCount64(); // when Barq started
void island_say(int what) {
    if (what == 4 && GetTickCount64() < note_until) return; // the note says more than "copied"
    static const char* sw[] = {"island.volume", "island.track", "island.timer", "island.lang", "island.copy"};
    const bool more = what == 4 && !isle_copy.acts.empty();
    if ((!cfg.b(sw[what], true) && !more) || demo || (what == 1 && hushed())) return;
    if (GetTickCount64() - born < 3000) return; // the first look at everything is not news
    const int ms[] = {1500, 3200, 8000, 1300, more ? isle_copy_ms() : 1100};
    POINT p{};
    GetCursorPos(&p);
    say_what = what, say_until = GetTickCount64() + ms[what];
    say_on = what == 2 ? nullptr : MonitorFromPoint(p, MONITOR_DEFAULTTONEAREST);
    for (auto& s : screens) if (s.isl) s.isl->touch();
    SetTimer(host, 80, ms[what] + 30, [](HWND h, UINT, UINT_PTR t, DWORD) {
        KillTimer(h, t), said_over();
        for (auto& s : screens) if (s.isl) s.isl->touch();
    });
}

// ================================================================ menus
int popup(HWND owner, POINT p, const vector<std::pair<int, wstring>>& items, int checked) {
    HMENU m = CreatePopupMenu();
    for (auto& [i, t] : items)
        if (t.empty()) AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
        else {
            wstring e = t;
            for (size_t k = 0; (k = e.find(L'&', k)) != wstring::npos; k += 2) e.insert(k, 1, L'&');
            AppendMenuW(m, MF_STRING | (i == checked ? MF_CHECKED : 0), i, e.c_str());
        }
    tip_hide();
    SetForegroundWindow(owner);
    int r = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | (ar ? TPM_LAYOUTRTL | TPM_RIGHTALIGN : 0), p.x, p.y, 0, owner, nullptr);
    DestroyMenu(m);
    return r;
}
void menu_shell(POINT p, const wstring& item, int zone) {
    vector<std::pair<int, wstring>> v;
    auto l = cfg.list("bar.left", bar_left), r = cfg.list("bar.right", bar_right);
    auto il = std::find(l.begin(), l.end(), item), ir = std::find(r.begin(), r.end(), item);
    bool L_ = il != l.end(), R_ = ir != r.end();
    if (L_ || R_) {
        for (auto& k : bar_kinds) if (item == k.id) v.push_back({1, wstring(T(L"Remove ", L"إزالة ")) + T(k.en, k.arb)});
        v.push_back({2, T(L"Move left", L"تحريك لليسار")}), v.push_back({3, T(L"Move right", L"تحريك لليمين")});
        v.push_back({4, L_ ? T(L"To the right side", L"للجهة اليمين") : T(L"To the left side", L"للجهة اليسار")}), v.push_back({0, L""});
    }
    const HWND front_ = item == L"title" ? fg : nullptr; // the program that is named there
    if (wstring path = window_path(front_); front_ && stop_can(path)) {
        vector<std::pair<int, wstring>> f{{17, T(L"Close", L"إغلاق")}, {18, T(L"End task", L"إنهاء المهمة (End task)")}};
        wstring key;
        for (auto& w : wins) if (w.h == front_) key = w.key;
        Dock::menu_more(f, 19, front_, key), f.push_back({0, L""}), v.insert(v.begin(), f.begin(), f.end());
    }
    v.push_back({15, T(L"Arrange by dragging", L"تعديل بالسحب")});
    v.push_back({10, zone == 1 ? T(L"Dock settings", L"إعدادات الدوك") : item == L"island" ? T(L"Island settings", L"إعدادات الجزيرة") : T(L"Add or change widgets", L"إضافة أو تعديل القطع")});
    v.push_back({11, T(L"All settings", L"كل الإعدادات")}), v.push_back({12, T(L"Task Manager", L"مدير المهام")}), v.push_back({0, L""});
    if (!try_mode) v.push_back({13, cfg.b("bar.replace", true) ? T(L"Bring the Windows taskbar back", L"رجّع شريط مهام الويندوز") : T(L"Hide the Windows taskbar", L"إخفاء شريط مهام الويندوز")});
    v.push_back({14, T(L"Quit Barq", L"إغلاق برق")});
    bool all = !cfg.b("dock.here", true);
    if (zone == 1 && screens.size() > 1) v.insert(v.begin(), {{16, T(L"The same windows on every screen", L"نفس النوافذ على كل الشاشات")}, {0, L""}});
    int c = popup(host, p, v, all ? 16 : -1);
    if (c == 16) cfg.set("dock.here", all);
    if (c == 17) PostMessageW(front_, WM_CLOSE, 0, 0);
    if (c == 19) pip_flip(front_);
    if (c == 20) nest_set(front_);
    if (c == 18) { wstring n; for (auto& w : wins) if (w.h == front_) n = app_name(w); stop_windows({front_}, n); }
    auto& from = L_ ? l : r;
    auto& to_ = L_ ? r : l;
    int at = L_ ? (int)(il - l.begin()) : (int)(ir - r.begin());
    if (c == 1 || c == 4) {
        from.erase(from.begin() + at);
        if (c == 4) to_.insert(L_ ? to_.begin() : to_.end(), item);
    } else if (c == 2 && at > 0) std::swap(from[at], from[at - 1]);
    else if (c == 3 && at + 1 < (int)from.size()) std::swap(from[at], from[at + 1]);
    if (c >= 1 && c <= 4) cfg.setlist("bar.left", l), cfg.setlist("bar.right", r);
    if (c == 10) settings_open(zone == 1 ? L"dock" : item == L"island" ? L"island" : L"bar");
    if (c == 11) settings_open();
    if (c == 15) arrange_open(zone == 1 ? 1 : 0);
    if (c == 12) tasks_open();
    if (c == 13) cfg.set("bar.replace", !cfg.b("bar.replace", true));
    if (c == 14) PostMessageW(host, WM_CLOSE, 0, 0);
}

// ================================================================ sample pictures
Surface* demo_surface(const wchar_t* which, int x, int y, float scale) {
    wstring w = which;
    if (w == L"bar") { auto* b = new Bar; b->create(true), b->place(0, 0, 1920, 46); return b; }
    if (w == L"dock") {
        auto* d = new Dock;
        d->create(true), d->strip = {0, 0, 1920, 1080};
        d->build();
        if (x >= 0) d->mx = x - d->px + 0.f, d->my = d->H() - 30, d->hot = 1;
        return d;
    }
    auto* i = new Island;
    i->create(true), i->force = _wtoi(which), i->s = scale, i->place(x, y, (int)(460 * scale), (int)(170 * scale)), i->before();
    return i;
}
