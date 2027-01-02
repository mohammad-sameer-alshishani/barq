// The settings window. Every option is one row, every change shows on the screen at once.
#include "core.h"
#include <commdlg.h>
#include <psapi.h>

void settings_cities(vector<City> v);

// Little pictures of the wallpapers. They can not be painted while the window is being painted.
static std::map<wstring, ComPtr<ID2D1Bitmap>> thumbs;
static std::map<HMONITOR, wstring> wall_files;
static bool thumbs_asked = false;
static void thumbs_make() {
    thumbs_asked = false;
    for (auto& k : scene_kinds) {
        if (thumbs.count(k.id)) continue;
        auto px = pic_pixels(384, 216, [&](Pic& p) { p.push(0, 0, .5f, .5f), scene_still(p, k.id == wstring(L"day") ? L"day:sample" : k.id, 768, 432), p.pop(); });
        for (auto& p : px) p |= 0xff000000;
        thumbs[k.id] = make_bitmap(px.data(), 384, 216);
    }
    static std::map<wstring, long long> made; // those of layers, as they were painted the last time
    for (auto& [k, name] : made_list()) if (long long t = made_stamp(k); made[k] != t) {
        auto px = pic_pixels(384, 216, [&](Pic& p) { p.push(0, 0, .5f, .5f), scene_still(p, k, 768, 432), p.pop(); });
        for (auto& p : px) p |= 0xff000000;
        made[k] = t, thumbs[k] = make_bitmap(px.data(), 384, 216);
    }
    auto file = [&](const wstring& f) {
        vector<uint32_t> px;
        if (!f.empty() && !thumbs.count(f)) thumbs[f] = picture_read(f, 384, 216, px) || film_still(f, 384, 216, px) ? make_bitmap(px.data(), 384, 216) : nullptr;
    };
    if (demo) { auto px = demo_wall(384, 216); thumbs[L"demo"] = make_bitmap(px.data(), 384, 216); return; }
    for (HMONITOR m : screens_all()) {
        if (!wall_files.count(m)) wall_files[m] = wall_now(m);
        file(wall_files[m]);
        if (auto k = cfg.s(live_key(m).c_str()); !live_file(k).empty()) file(live_file(k));
    }
    if (cfg.b("wall.hours", false)) for (int i = 0; i < 4; ++i) file(cfg.s(("wall.h" + std::to_string(i)).c_str()));
}
static bool ask_file(HWND h, const wchar_t* filter, wstring& out) {
    wchar_t f[MAX_PATH * 2]{};
    OPENFILENAMEW o{sizeof o, h};
    o.lpstrFilter = filter, o.lpstrFile = f, o.nMaxFile = _countof(f), o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&o) && (out = f, true);
}

void config_all_on(bool on); // util.cpp
struct Settings : Window, Rows {
    wstring page = L"look";
    float scroll = 0, most = 0;
    int sure = 0; // the page's dangerous button was pressed once
    Edit city, day_name, day_date, own, spot, mode_name, habit;
    wstring mode_at; // the mode that is being changed
    bool bad_date = false, bad_pic = false;
    HMONITOR at_mon = nullptr; // whose wallpaper is chosen; none: all of them
    vector<City> cities;
    vector<Startup> starts;
    static constexpr float SW = 224;
    // the search
    Edit find;
    vector<Lookup> all;      // everything there is
    vector<int> found;
    int sel = 0;             // the one that Enter opens
    bool asked = false;      // the words are other ones: to be looked for with the next picture
    wstring goal;            // what was chosen there: the page rolls to it, and it glows for a moment
    int goal_nth = 0, goal_kind = 0;
    bool goal_new = false;
    ULONGLONG glow = 0;

    Settings() {
        focusable = true, rtl = ar;
        day_name.enter = day_date.enter = [this] { add_day(); };
        own.enter = [this] {
            wstring t = trim(own.t);
            std::erase(t, L'|');
            if (t.empty()) return;
            auto v = cfg.list("zikr.mine", L"", L'|');
            v.push_back(t), own.put(L""), cfg.setlist("zikr.mine", v, L'|');
        };
        mode_name.changed = [this] { cfg.set(mode_key(mode_at, "name"), trim(mode_name.t)); };
        spot.enter = [this] { layout_keep(spot.t), spot.put(L""); };
        find.changed = [this] { look_up(); };
        city.enter = [this] { city_find(trim(city.t), [](vector<City> v) { settings_cities(v); }); };
    }
    void closed() override;
    void add_day() {
        SYSTEMTIME d;
        wstring n = trim(day_name.t);
        std::erase_if(n, [](wchar_t c) { return c == L'|' || c == L';'; });
        bad_date = !date_read(day_date.t, d);
        if (bad_date || n.empty()) return;
        auto v = cfg.list("soon.list", L"", L';');
        v.push_back(occ_write(occ_new(n, d)));
        day_name.put(L""), day_date.put(L""), cfg.setlist("soon.list", v, L';');
    }
    bool key(WPARAM k) override {
        const bool ctrl = GetKeyState(VK_CONTROL) < 0, alt = GetKeyState(VK_MENU) < 0;
        if (k == VK_ESCAPE) {
            if (focus == &find || !find.t.empty()) return find.put(L""), look_up(), focus = nullptr, true;
            return hide(true), true;
        }
        if (ctrl && !alt && k == 'F') return focus = &find, find.a = 0, find.c = find.t.size(), true;
        if (!find.t.empty() && !found.empty()) {
            int n = (int)found.size();
            if (k == VK_DOWN || k == VK_UP) return sel = std::clamp(sel + (k == VK_DOWN ? 1 : -1), 0, n - 1), scroll = std::clamp(scroll, (sel + 1) * 62.f - 560, sel * 62.f), true;
            if (k == VK_RETURN) return open(all[found[std::min(sel, n - 1)]]), true;
        }
        // whoever simply begins to type is looking for something; on an Arabic keyboard letters are also where signs are
        if (!focus && !ctrl && !alt && (k >= 'A' && k <= 'Z' || k >= '0' && k <= '9' || k >= VK_OEM_1 && k <= VK_OEM_3 || k >= VK_OEM_4 && k <= VK_OEM_7)) focus = &find;
        return false;
    }
    void wheel(int d) override { scroll = std::clamp(scroll - d * 84.f, 0.f, most); }

    // ------------------------------------------------------------ rows
    void title(const wchar_t* t, const wchar_t* sub) {
        text(t, {x, y, w, 38}, 27, th.text, LEFT, 700), y += 40;
        text(sub, {x, y, w, 22}, 13.5f, th.dim), y += 36;
        if (row_heard) row_heard(LK_PAGE, t, sub, {x, y - 76, w, 62});
    }
    void head(const wchar_t* t) { if (row_heard) row_heard(LK_HEAD, t, L"", {x, y + 10, w, 26}); y += 12, text(t, {x + 4, y, w, 22}, 13, th.accent, LEFT, 700), y += 28; }
    Rc row(const wstring& t, const wstring& sub, float h_ = 58, float right = 210, wchar_t ic = 0) {
        Rc r{x, y, w, h_};
        if (row_heard) row_heard(LK_ROW, t, sub, r);
        fill(r, 14 * th.radius, th.fill);
        float tx = r.x + 18;
        if (ic) glyph(ic, {r.x + 14, r.y, 24, r.h}, 16, th.accent), tx += 34;
        float tw_ = r.r() - tx - right;
        if (sub.empty()) text(t, {tx, r.y, tw_, r.h - 1}, 14, th.text, LEFT, 600);
        else text(t, {tx, r.cy() - 20, tw_, 20}, 14, th.text, LEFT, 600), text(sub, {tx, r.cy() + 1, tw_, 18}, 12, th.dim);
        y += h_ + 6;
        return r;
    }
    void sw(const wchar_t* t, const wchar_t* sub, const char* k, bool def) {
        Rc r = row(t, sub, 58, 80);
        toggle(id(k), {r.r() - 62, r.cy() - 12, 44, 24}, cfg.b(k, def), [k](bool v) { cfg.set(k, v); });
    }
    void num(const wchar_t* t, const wchar_t* sub, const char* k, float lo, float hi, float def, const wchar_t* f, float step = 1, float show = 1) {
        Rc r = row(t, sub, 58, 270);
        float v = cfg.f(k, def);
        text(fmt(f, v * show), {r.r() - 262, r.y, 56, r.h}, 13, th.dim, RIGHT, 600);
        slider(id(k), {r.r() - 192, r.cy() - 3, 172, 6}, (v - lo) / (hi - lo), [=](float n) { cfg.set(k, lo + std::round(n * (hi - lo) / step) * step); });
    }
    void pick(const wchar_t* t, const wchar_t* sub, const char* k, const wchar_t* def, vector<std::pair<const wchar_t*, const wchar_t*>> o, float wide_ = 0) {
        float sw_ = wide_ > 0 ? wide_ : std::min(w * .62f, o.size() * 100.f);
        Rc r = row(t, sub, 58, sw_ + 24);
        vector<wstring> l;
        int cur = -1;
        wstring now = cfg.s(k, def);
        for (size_t i = 0; i < o.size(); ++i) { l.push_back(o[i].second); if (now == o[i].first) cur = (int)i; }
        segs(id(k), {r.r() - sw_ - 12, r.cy() - 18, sw_, 36}, l, cur, [k, o](int i) { cfg.set(k, wstring(o[i].first)); });
    }
    // One of many: the name between two arrows.
    void turn(const wchar_t* t, const wchar_t* sub, const char* k, const wstring& now, const vector<std::pair<wstring, wstring>>& o) {
        Rc r = row(t, sub, 58, 320);
        int n = (int)o.size(), at = 0;
        for (int i = 0; i < n; ++i) if (o[i].first == now) at = i;
        Rc q{r.r() - 312, r.cy() - 18, 300, 36};
        if (row_heard) for (auto& e : o) row_heard(LK_EXTRA, e.second, L"", r);
        fill(q, 10 * th.radius, th.fill), text(o[at].second, q.in(40, 0), 12.5f, th.text, CENTER, 600);
        auto go_ = [k, o, n](int i) { cfg.set(k, o[(i + n) % n].first); };
        iconbtn(id(k, 1), {q.x + 3, q.y + 3, 30, 30}, rtl ? 0xE76C : 0xE76B, [=] { go_(at - 1); }, L"", 11), iconbtn(id(k, 2), {q.r() - 33, q.y + 3, 30, 30}, rtl ? 0xE76B : 0xE76C, [=] { go_(at + 1); }, L"", 11);
    }
    void drop_row(uint64_t k, const wstring& t, const wstring& sub, wchar_t ic, std::function<void()> f) {
        Rc r = row(t, sub, sub.empty() ? 46.f : 54.f, 60, ic);
        iconbtn(k, {r.r() - 44, r.cy() - 16, 32, 32}, 0xE711, f, T(L"Remove", L"إزالة"), 11);
    }
    // A row of a list that can be sorted: up, down, other side, away.
    void entry(uint64_t k, wchar_t ic, ID2D1Bitmap* pic, const wstring& name, float ex, float ew, std::function<void(int)> move, std::function<void()> away, std::function<void()> side) {
        Rc r{ex, y, ew, 42};
        fill(r, 12 * th.radius, mix(th.fill, th.fill2, hov(k)));
        hit(k, r, nullptr);
        if (row_heard) row_heard(LK_BUTTON, name, L"", r);
        if (pic) img(pic, {r.x + 11, r.cy() - 10, 20, 20});
        else glyph(ic, {r.x + 10, r.y, 22, r.h}, 14, th.accent);
        int n = side ? 4 : 3;
        text(name, {r.x + 42, r.y, r.w - 50 - n * 28, r.h - 1}, 13, th.text, LEFT, 500);
        float bx = r.r() - 6 - 28;
        iconbtn(k + 1, {bx, r.y + 7, 28, 28}, 0xE711, away, T(L"Remove", L"إزالة"), 10), bx -= 28;
        if (side) iconbtn(k + 2, {bx, r.y + 7, 28, 28}, 0xE8AB, side, T(L"To the other side", L"للجهة الثانية"), 12), bx -= 28;
        iconbtn(k + 3, {bx, r.y + 7, 28, 28}, 0xE70D, [move] { move(1); }, L"", 11), bx -= 28;
        iconbtn(k + 4, {bx, r.y + 7, 28, 28}, 0xE70E, [move] { move(-1); }, L"", 11);
        y += 46;
    }
    void chips(vector<std::pair<wstring, std::function<void()>>> v, uint64_t seed) {
        float cx = x;
        for (size_t i = 0; i < v.size(); ++i) {
            float cw = tw(v[i].first, 13, 500) + 46;
            if (cx + cw > x + w) cx = x, y += 40;
            Rc r{cx, y, cw, 34};
            uint64_t k = id("chip", seed + i);
            if (row_heard) row_heard(LK_BUTTON, v[i].first, L"", r);
            fill(r, 17 * th.radius, mix(th.fill, th.accent, hov(k) * .9f));
            Col c = mix(th.text, th.on_accent, hov(k));
            glyph(0xE710, {r.x + 10, r.y, 16, r.h}, 11, c), text(v[i].first, {r.x + 31, r.y, cw - 34, r.h - 1}, 13, c, LEFT, 500);
            hit(k, r, [f = v[i].second](const Ev&) { f(); });
            cx += cw + 8;
        }
        if (!v.empty()) y += 44;
    }

    // ------------------------------------------------------------ pages
    void glass_rows() {
        head(T(L"Window glass", L"زجاج النوافذ"));
        sw(T(L"Glass behind windows", L"زجاج خلف النوافذ"), T(L"Everything goes back to normal when you switch it off or quit Barq", L"كل إشي بيرجع طبيعي لما تطفيها أو تسكّر برق"), "glass.on", false);
        num(T(L"How much", L"القوة"), T(L"More glass makes text a little paler", L"كل ما زاد الزجاج بهتت الكتابة شوي"), "glass.much", .1f, 1, .5f, L"%.0f%%", .1f, 100);
        head(T(L"For these programs", L"للبرامج هاي"));
        auto v = cfg.list("glass.apps", L"explorer.exe,notepad.exe");
        for (int i = 0; i < (int)v.size(); ++i) {
            Rc r = row(v[i], L"", 46, 60, 0xE737);
            iconbtn(id("gx", i), {r.r() - 44, r.y + 7, 32, 32}, 0xE711, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("glass.apps", v); }, L"", 11);
        }
        vector<std::pair<wstring, std::function<void()>>> c;
        vector<wstring> had;
        for (auto& q : wins) {
            wstring e = q.key.substr(q.key.find_last_of(L'\\') + 1);
            if (q.path.size() < 3 || q.path[1] != L':') continue;
            if (std::find(v.begin(), v.end(), e) != v.end() || std::find(had.begin(), had.end(), e) != had.end()) continue;
            had.push_back(e), c.push_back({app_name(q), [v, e]() mutable { v.push_back(e), cfg.setlist("glass.apps", v); }});
        }
        if (!c.empty()) head(T(L"Open right now", L"المفتوحة هسا")), chips(c, 300);
    }
    void p_look() {
        title(T(L"Look", L"المظهر"), T(L"Colours and glass for everything. You see it at once.", L"الألوان والزجاج لكل القطع. التغيير بيبيّن فوراً."));
        themes_rows(*this, *this);
        pick(T(L"Language", L"اللغة"), L"", "general.lang", L"auto", {{L"auto", T(L"Windows", L"ويندوز")}, {L"ar", L"العربية"}, {L"en", L"English"}});
        pick(T(L"Style", L"الستايل"), L"", "look.style", L"glass", {{L"glass", T(L"Glass", L"زجاج")}, {L"black", T(L"Black", L"أسود")}, {L"light", T(L"Light", L"فاتح")}, {L"neon", T(L"Neon", L"نيون")}});
        sw(T(L"Light by day, dark by night", L"فاتح بالنهار وغامق بالليل"), T(L"Turns at sunrise and sunset. The style above is the one for the night.", L"بيقلب مع الشروق والمغرب. والستايل اللي فوق هو ستايل الليل."), "look.auto", false);
        if (cfg.b("look.auto", false)) sw(T(L"Windows as well", L"وويندوز كمان"), T(L"All programs that follow the Windows setting", L"وكل البرامج اللي بتتبع إعداد ويندوز"), "look.autowin", false);
        sw(T(L"Colours of the hour", L"ألوان حسب الوقت"), T(L"The glass slowly turns from dawn to noon, sunset and night", L"الزجاج بيتغيّر بهدوء من الفجر للظهر للمغرب لليل"), "look.time", false);
        // accent
        Rc r = row(T(L"Accent", L"لون التمييز"), T(L"The first one follows your wallpaper, or the hour", L"الأول بيتبع خلفيتك، أو الوقت"), 58, 340);
        const wchar_t* cs[] = {L"auto", L"7c8cff", L"3ea6ff", L"22c7a9", L"6fd34f", L"ffc53d", L"ff8a3d", L"ff5d6c", L"f26bd0", L"b07cff"};
        wstring now = cfg.s("look.accent", L"auto");
        for (int i = 0; i < 10; ++i) {
            Rc c{r.r() - 14 - (10 - i) * 32.f, r.cy() - 13, 26, 26};
            uint64_t k = id("acc", i);
            float g = hov(k) * 1.5f;
            fill(c.in(-g), 13 + g, i ? rgb(wcstoul(cs[i], nullptr, 16)) : wall_accent);
            if (!i) glyph(0xE790, c, 12, rgb(0x101014));
            if (now == cs[i]) stroke(c.in(-4), 17, th.text, 2);
            hit(k, c, [v = wstring(cs[i])](const Ev&) { cfg.set("look.accent", v); });
        }
        song_rows(*this, *this);
        season_rows(*this, *this);
        head(T(L"Glass and shape", L"الزجاج والشكل"));
        num(T(L"See-through", L"الشفافية"), T(L"How much of the wallpaper shines through", L"قديش بتبين الخلفية"), "look.glass", 0, 1, .5f, L"%.0f%%", .05f, 100);
        num(T(L"Blur", L"قوة البلور"), L"", "look.blur", .1f, 1, .5f, L"%.0f%%", .1f, 100);
        num(T(L"Round corners", L"تدوير الزوايا"), L"", "look.radius", 0, 1, 1, L"%.0f%%", .1f, 100);
        sw(T(L"Shadows", L"الظلال"), L"", "look.shadow", true);
        sw(T(L"Movement", L"الحركة"), T(L"Off: everything jumps into place, for the slowest PCs", L"إذا طفيتها كل إشي بيظهر مباشرة، للأجهزة الضعيفة"), "look.motion", true);
        pick(T(L"Clock", L"الساعة"), L"", "general.clock", L"auto", {{L"auto", T(L"Windows", L"ويندوز")}, {L"12", T(L"12 hours", L"12 ساعة")}, {L"24", T(L"24 hours", L"24 ساعة")}});
        glass_rows();
    }
    vector<std::pair<const wchar_t*, const wchar_t*>> where() { return {{L"all", T(L"All", L"الكل")}, {L"main", T(L"Main", L"الرئيسية")}, {L"side", T(L"Others", L"الباقي")}}; }
    void p_bar() {
        title(T(L"Bar", L"البار"), T(L"Add, remove and sort. Right-click a widget on the bar does the same.", L"أضف وشيل ورتّب. وكليك يمين على أي قطعة بالبار بيعمل نفس الإشي."));
        button(id("arr"), {x, y, 260, 40}, 0xE7C2, T(L"Arrange by dragging", L"تعديل بالسحب"), [this] { hide(true), arrange_open(0); }, true), y += 50;
        sw(T(L"Show the bar", L"إظهار البار"), L"", "bar.on", true);
        auto L_ = cfg.list("bar.left", bar_left), R_ = cfg.list("bar.right", bar_right);
        float top = y, low = y, cw = (w - 12) / 2;
        for (int z = 0; z < 2; ++z) {
            y = top;
            auto& a = z ? R_ : L_;
            auto& b = z ? L_ : R_;
            const char *ka = z ? "bar.right" : "bar.left", *kb = z ? "bar.left" : "bar.right";
            float ex = x + ((z == 1) != rtl ? cw + 12 : 0); // left stays left, in Arabic as well
            y += 12, text(z ? T(L"Right side", L"الجهة اليمين") : T(L"Left side", L"الجهة اليسار"), {ex + 4, y, cw, 22}, 13, th.accent, LEFT, 700), y += 28;
            for (int i = 0; i < (int)a.size(); ++i)
                for (auto& k : bar_kinds) {
                    if (a[i] != k.id) continue;
                    entry(idw("be", a[i]), k.icon, nullptr, T(k.en, k.arb), ex, cw,
                        [a, i, ka](int d) mutable { int t = i + d; if (t >= 0 && t < (int)a.size()) std::swap(a[i], a[t]), cfg.setlist(ka, a); },
                        [a, i, ka]() mutable { a.erase(a.begin() + i), cfg.setlist(ka, a); },
                        [a, b, i, ka, kb]() mutable { b.push_back(a[i]), a.erase(a.begin() + i), cfg.setlist(ka, a), cfg.setlist(kb, b); });
                }
            low = std::max(low, y);
        }
        y = low;
        vector<std::pair<wstring, std::function<void()>>> c;
        for (auto& k : bar_kinds)
            if (std::find(L_.begin(), L_.end(), k.id) == L_.end() && std::find(R_.begin(), R_.end(), k.id) == R_.end())
                c.push_back({T(k.en, k.arb), [R_, n = wstring(k.id)]() mutable { R_.insert(R_.begin(), n), cfg.setlist("bar.right", R_); }});
        if (!c.empty()) head(T(L"Add", L"إضافة")), chips(c, 100);
        head(T(L"Shape", L"الشكل"));
        pick(T(L"Form", L"القالب"), L"", "bar.shape", L"islands", {{L"islands", T(L"Islands", L"جزر")}, {L"pills", T(L"Pills", L"كبسولات")}, {L"full", T(L"Full width", L"عرض كامل")}});
        num(T(L"Height", L"الارتفاع"), L"", "bar.h", 26, 48, 34, L"%.0f", 1);
        pick(T(L"Screens", L"الشاشات"), L"", "bar.screens", L"all", where());
        sw(T(L"Join maximised windows", L"التحم مع النوافذ المكبّرة"), T(L"The bar fills its strip, so no wallpaper shows around it", L"البار بيعبّي مكانه كامل، وما بيبيّن فراغ حواليه"), "bar.join", true);
        sw(T(L"Window title", L"عنوان النافذة"), T(L"Beside the name of the program", L"جنب اسم البرنامج"), "bar.titles", false);
        vector<std::pair<const wchar_t*, const wchar_t*>> d;
        static wchar_t names[8][4], keys[8][2];
        for (size_t i = 0; i < std::min<size_t>(8, stats.disks.size()); ++i) swprintf_s(names[i], L"%c:", stats.disks[i].letter), keys[i][0] = stats.disks[i].letter, d.push_back({keys[i], names[i]});
        if (d.size() > 1) pick(T(L"Which disk", L"أي قرص"), L"", "bar.disk", L"C", d, d.size() * 52.f);
    }
    void p_dock() {
        title(T(L"Dock", L"الدوك"), T(L"Your programs, at the bottom of the screen.", L"برامجك أسفل الشاشة."));
        button(id("arr"), {x, y, 260, 40}, 0xE7C2, T(L"Arrange by dragging", L"تعديل بالسحب"), [this] { hide(true), arrange_open(1); }, true), y += 50;
        sw(T(L"Show the dock", L"إظهار الدوك"), L"", "dock.on", true);
        num(T(L"Size", L"الحجم"), L"", "dock.size", 28, 72, 44, L"%.0f", 2);
        num(T(L"Magnification", L"التكبير تحت الماوس"), L"", "dock.mag", 0, 1, .45f, L"%.0f%%", .05f, 100);
        pick(T(L"Hiding", L"الإخفاء"), T(L"Smart: only while a window needs the room", L"الذكي: بس لما نافذة تحتاج المساحة"), "dock.mode", L"smart", {{L"always", T(L"Never", L"ظاهر دايماً")}, {L"smart", T(L"Smart", L"ذكي")}, {L"auto", T(L"Always", L"مخفي دايماً")}}, 320);
        pick(T(L"Screens", L"الشاشات"), L"", "dock.screens", L"all", where());
        pick(T(L"Open windows", L"النوافذ المفتوحة"), T(L"What the dock on each screen shows", L"شو بيعرض الدوك على كل شاشة"), "dock.here", L"1", {{L"1", T(L"Its own screen", L"تبعت شاشته بس")}, {L"0", T(L"All, the same everywhere", L"الكل، نفس الإشي")}}, 330);
        sw(T(L"Preview windows", L"معاينة النوافذ"), T(L"Live pictures when you point at a program", L"صورة حية لما توقف على البرنامج"), "dock.peek", true);
        sw(T(L"End task", L"إنهاء المهمة (End task)"), T(L"In the menu of a right click on an open program. It ends at once, and what is not saved is lost.", L"بقائمة الكليك اليمين على برنامج مفتوح. بيسكّر فوراً، واللي مش محفوظ بيروح."), "dock.end", true);
        sw(T(L"Drag a program onto a screen", L"اسحب برنامج على شاشة"), T(L"Take it from the dock or from Start and let go over a screen: it opens there. One that is open moves there, with Ctrl it gets a new window.", L"امسكه من الدوك أو من ستارت وأفلته فوق أي شاشة، وبيفتح هناك. المفتوح أصلًا بينتقل لهناك، ومع Ctrl بيفتح نافذة جديدة."), "toss.on", true);
        sw(T(L"Files onto a program", L"ملف على أيقونة برنامج"), T(L"Drag a file onto a program in the dock, and it opens with it", L"اسحب ملف فوق برنامج بالدوك وبيفتح فيه"), "dock.drop", true);
        if (screens_all().size() > 1 || demo) sw(T(L"Every screen its own programs", L"كل شاشة إلها برامجها"), T(L"Pinning changes only the dock of that screen. While arranging, drag from one dock to another.", L"التثبيت والشيل بيغيّر دوك هالشاشة بس. وبالتعديل بالسحب بتنقل من دوك لدوك."), "dock.each", false);
        sw(T(L"Last files of a program", L"آخر ملفات البرنامج"), T(L"In the same menu. Windows keeps this list, Barq only asks for it at the click. Not every program tells Windows.", L"بنفس القائمة. ويندوز هو اللي حافظها، وبرق بيسأله وقت الكبسة بس. ومش كل البرامج بتسجّل ملفاتها."), "dock.late", true);
        sw(T(L"Start button", L"زر ابدأ"), L"", "dock.start", true);
        sw(T(L"Recycle Bin", L"سلة المحذوفات"), L"", "dock.bin", true);
        head(T(L"Pinned programs", L"البرامج المثبتة"));
        for (int i = 0; i < (int)pins.size(); ++i)
            entry(idw("pe", pins[i].key), 0xE8FC, icon(pins[i].target), pins[i].name, x, w,
                [i](int d) { int t = i + d; if (t >= 0 && t < (int)pins.size()) std::swap(pins[i], pins[t]), pins_save(), shell_update(true); },
                [i] { pins.erase(pins.begin() + i), pins_save(), shell_update(true); }, nullptr);
        y += 4;
        button(id("padd"), {x, y, 190, 38}, 0xE710, T(L"Add a program", L"إضافة برنامج"), [this] {
            wchar_t f[MAX_PATH]{};
            OPENFILENAMEW o{sizeof o, h};
            o.lpstrFilter = L"*.exe\0*.exe\0", o.lpstrFile = f, o.nMaxFile = MAX_PATH, o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
            if (!GetOpenFileNameW(&o)) return;
            Win q{nullptr, L"", lower(f), f};
            pin({app_name(q), f, L"", app_key(f), L""}, true), shell_update(true);
        }, true);
        text(T(L"or right-click any program in Start", L"أو كليك يمين على أي برنامج بقائمة ابدأ"), {x + 204, y, w - 210, 38}, 12.5f, th.dim);
        y += 48;
        head(T(L"Folders in the dock", L"مجلدات بالدوك"));
        sw(T(L"Show what is in them", L"ورجيني شو فيها"), T(L"A click opens it above the dock. A folder can also be dropped onto the dock.", L"الكبسة بتفتحها فوق الدوك. وبتقدر كمان ترمي مجلد على الدوك."), "dock.folders", true);
        button(id("pdir"), {x, y + 4, 190, 38}, 0xE8B7, T(L"Add a folder", L"إضافة مجلد"), [this] { dockdir_ask(h); }, true), y += 52;
    }
    void p_isle() {
        title(T(L"Island buttons", L"كبسات الجزيرة"), T(L"Buttons, the timer, calls, what you copy. Every part has its own switch.", L"كبسات ومؤقت ومكالمات وشو نسخت. وكل إشي إله مفتاحه."));
        isle_rows(*this, *this);
    }
    void p_island() {
        title(T(L"Island", L"الجزيرة"), T(L"The pill in the middle grows when something happens.", L"الكبسولة اللي بالنص بتكبر لما يصير إشي."));
        sw(T(L"Show the island", L"إظهار الجزيرة"), L"", "island.on", true);
        pick(T(L"Colour", L"اللون"), L"", "island.look", L"black", {{L"black", T(L"Dark", L"غامق")}, {L"glass", T(L"Glass", L"زجاج")}});
        sw(T(L"Grow when you point at it", L"تكبر لما توقف عليها"), T(L"Player, or date and weather", L"مشغل الموسيقى، أو التاريخ والطقس"), "island.hover", true);
        sw(T(L"Scroll between sounds", L"سكرول بين الأصوات"), T(L"When several things play. The wheel with Ctrl still changes the volume.", L"لما يكون أكثر من إشي شغّال. ومع Ctrl السكرول بيضل يغيّر الصوت."), "island.scroll", true);
        if (cfg.b("island.scroll", true)) sw(T(L"Calls and games as well", L"المكالمات والألعاب كمان"), T(L"Programs without a song: name, volume and mute", L"البرامج اللي ما إلها أغنية: الاسم والصوت والكتم"), "island.apps", true);
        sw(T(L"Springy", L"حركة مرنة"), L"", "island.bounce", true);
        waves_rows(*this, *this);
        sw(T(L"Date beside the clock", L"التاريخ جنب الساعة"), L"", "island.date", true);
        sw(T(L"Shelf for files", L"رف للملفات"), T(L"Drop files onto the island and take them out later. They stay where they are.", L"ارمي ملفات على الجزيرة وخذها بعدين. الملفات نفسها بتضل مكانها."), "shelf.on", true);
        if (cfg.b("shelf.on", true)) sw(T(L"Off the shelf once dropped somewhere", L"تنشال عن الرف لما ترميها بمكان"), L"", "shelf.clear", true);
        if (hijri_on()) sw(T(L"Hijri date beside the clock", L"التاريخ الهجري جنب الساعة"), L"", "island.hijri", true);
        head(T(L"What it tells you", L"شو بتخبرك"));
        sw(T(L"Volume", L"مستوى الصوت"), L"", "island.volume", true);
        sw(T(L"New song", L"أغنية جديدة"), T(L"In a browser only long ones, so reels stay quiet", L"من المتصفح بس الطويلة، عشان الريلز ما تحرّكها"), "island.track", true);
        if (cfg.b("island.track", true)) sw(T(L"Reels and short clips as well", L"الريلز والمقاطع القصيرة كمان"), T(L"It moves with every clip you flick to", L"بتتحرك مع كل مقطع بتقلب عليه"), "island.clips", false);
        sw(T(L"Keyboard language", L"لغة الكيبورد"), T(L"Arabic or English, the moment you switch", L"عربي أو إنجليزي، لحظة ما تبدّل"), "island.lang", true);
        sw(T(L"Copied", L"تم النسخ"), L"", "island.copy", true);
        sw(T(L"Timer is over", L"انتهاء المؤقت"), L"", "island.timer", true);
        tones_rows(*this, *this);
        halo_rows(*this, *this);
        head(T(L"Notifications of Windows", L"إشعارات الويندوز"));
        sw(T(L"Show them in the island", L"تظهر بالجزيرة"), T(L"Barq shows them and forgets them. Windows asks for your permission once.", L"برق بيعرضها وبينساها، وما بيحفظ إشي منها. والويندوز بيسألك الإذن مرة."), "news.on", false);
        if (cfg.b("news.on", false)) {
            if (news_state == 2 && !demo) {
                row(T(L"Windows does not allow it yet", L"الويندوز لسا مش سامح"), T(L"Allow access to notifications, then try again", L"اسمح بالوصول للإشعارات، وبعدها جرّب كمان مرة"), 58, 260, 0xE7BA);
                button(id("nws"), {x + w - 246, y - 58, 116, 38}, 0, T(L"Open", L"افتح"), [] { ShellExecuteW(nullptr, nullptr, L"ms-settings:privacy-notifications", nullptr, nullptr, SW_SHOWNORMAL); });
                button(id("nwa"), {x + w - 124, y - 58, 110, 38}, 0, T(L"Try again", L"جرّب"), [] { news_again(); }, true);
            }
            sw(T(L"With the words of the message", L"مع نص الرسالة"), T(L"Off: only which program it is", L"إذا طفيتها بيبيّن اسم البرنامج بس"), "news.text", true);
            sw(T(L"During games as well", L"وقت اللعب كمان"), L"", "news.game", false);
            num(T(L"How long they stay", L"قديش بتضل"), T(L"Seconds", L"ثواني"), "news.secs", 2, 15, 5, L"%.0f", 1);
            auto a = cfg.list("news.apps", L"", L'|'), m = cfg.list("news.mute", L"", L'|');
            text(a.empty() ? T(L"Programs show up here after their first notification, so you can silence each one.", L"البرامج بتطلع هون بعد أول إشعار منها، وبتقدر تسكّت كل واحد لحاله.")
                           : T(L"Which programs may:", L"مين مسموحله:"), {x + 4, y, w - 8, 24}, 12.5f, th.dim), y += 28;
            for (size_t i = 0; i < a.size(); ++i) {
                size_t c = a[i].find(L'>');
                if (c == wstring::npos) continue;
                wstring who = a[i].substr(0, c);
                bool on = std::find(m.begin(), m.end(), who) == m.end();
                Rc r = row(a[i].substr(c + 1), L"", 46, 80);
                toggle(id("nwsw", i), {r.r() - 60, r.cy() - 12, 44, 24}, on, [m, who](bool v) mutable { if (v) std::erase(m, who); else m.push_back(who); cfg.setlist("news.mute", m, L'|'); });
            }
        }
    }
    void p_panels() {
        title(T(L"Start, keys and weather", L"ستارت والأزرار والطقس"), T(L"The town, the search of Start, the clipboard, shortcuts and strokes.", L"مدينتك، وبحث ستارت، والحافظة، والاختصارات وحركات الماوس."));
        head(T(L"Weather", L"الطقس"));
        row(town(), T(L"From open-meteo.com: free, no account. Only the position of the town is sent.", L"من open-meteo.com: مجاني وبدون حساب. بنبعت بس موقع المدينة."), 58, 20, 0xE819);
        field(id("city"), {x, y, w - 130, 42}, city, T(L"Another town", L"مدينة ثانية"), 0xE721);
        button(id("cgo"), {x + w - 120, y, 120, 42}, 0, T(L"Find", L"ابحث"), [this] { city.enter(); }, true), y += 50;
        for (size_t i = 0; i < cities.size(); ++i) {
            auto& c = cities[i];
            Rc r{x, y, w, 36};
            uint64_t k = id("city", 50 + i);
            fill(r, 10 * th.radius, fade(th.fill2, .4f + .6f * hov(k))), text(c.name, r.in(16, 0), 13.5f, th.text);
            hit(k, r, [this, c](const Ev&) {
                cfg.v["weather.lat"] = fmt(L"%.4f", c.lat), cfg.v["weather.lon"] = fmt(L"%.4f", c.lon);
                cfg.set("weather.city", c.name), weather_load();
                ui([] { settings_cities({}); });
            });
            y += 40;
        }
        pick(T(L"Unit", L"الوحدة"), L"", "weather.unit", L"c", {{L"c", L"°C"}, {L"f", L"°F"}});
        head(T(L"Search and calendar", L"البحث والتقويم"));
        sw(T(L"Commands in Start", L"أوامر بقائمة ابدأ"), T(L"\"shut down in an hour\", \"volume 30\", \"timer 10\", \"mute\"", L"\"طفّي بعد ساعة\"، \"الصوت 30\"، \"مؤقت 10\"، \"اكتم\""), "start.orders", true);
        often_rows(*this, *this);
        sw(T(L"Open windows", L"النوافذ المفتوحة"), T(L"A word of the title is enough to go to a window, on any screen", L"كلمة من عنوان النافذة بتكفي عشان تروح عليها، على أي شاشة"), "start.windows", true);
        sw(T(L"Typed in the wrong language", L"لو كتبت باللغة الغلط"), T(L"Start also looks for what the same keys mean in the other language", L"ابدأ بتدوّر كمان عاللي كان قصدك تكتبه باللغة الثانية"), "start.twist", true);
        sw(T(L"Files in Start's search", L"ملفات ببحث قائمة ابدأ"), T(L"From the index Windows keeps anyway. Nothing leaves this PC.", L"من فهرس ويندوز الموجود أصلاً. وما بيطلع إشي من جهازك."), "start.files", true);
        pick(T(L"Search the web with", L"محرك البحث"), L"", "start.web", L"https://www.google.com/search?q=", {{L"https://www.google.com/search?q=", L"Google"}, {L"https://duckduckgo.com/?q=", L"DuckDuckGo"}, {L"https://www.bing.com/search?q=", L"Bing"}}, 320);
        sw(T(L"The week begins on Sunday", L"الأسبوع بيبدأ الأحد"), L"", "general.sunday", true);
        money_rows(*this, *this);
        head(T(L"Clipboard", L"الحافظة"));
        sw(T(L"Remember what I copy", L"تذكّر اللي بنسخه"), T(L"In memory only. Passwords from password managers are left out.", L"بالذاكرة بس. وكلمات السر من برامج كلمات السر ما بتنحفظ."), "clip.on", true);
        sw(T(L"Paste with one click", L"لصق بكبسة وحدة"), T(L"Into the window you were in", L"بالنافذة اللي كنت فيها"), "clip.paste", true);
        num(T(L"How many", L"كم عنصر"), L"", "clip.max", 5, 100, 25, L"%.0f", 5);
        line_rows(*this, *this);
        plain_rows(*this, *this);
        head(T(L"Keys", L"الأزرار"));
        sw(T(L"The Windows key opens Barq's Start", L"زر الويندوز بيفتح قائمة برق"), T(L"Win+V opens Barq's clipboard. All other shortcuts stay as they are.", L"و Win+V بيفتح حافظة برق. باقي الاختصارات زي ما هي."), "keys.win", true);
        keys_rows(*this, *this), wheel_rows(*this, *this), strokes_rows(*this, *this);
        twist_rows(*this, *this);
        speak_rows(*this, *this);
    }
    // ------------------------------------------------------------ wallpapers
    ID2D1Bitmap* thumb(const wstring& k) {
        auto i = thumbs.find(k);
        if (i != thumbs.end()) return i->second.Get();
        if (!thumbs_asked && !demo && !gathering) thumbs_asked = true, ui([] { thumbs_make(), settings_touch(); });
        return nullptr;
    }
    void p_wall() {
        title(T(L"Wallpapers", L"الخلفيات"), T(L"A picture for each screen, or one that moves behind your icons.", L"صورة لكل شاشة، أو خلفية بتتحرك ورا الأيقونات."));
        auto ms = demo ? vector<HMONITOR>{nullptr} : screens_all();
        if (std::find(ms.begin(), ms.end(), at_mon) == ms.end()) at_mon = nullptr;
        auto now = [&](HMONITOR m) { return demo ? wstring(L"zombies") : cfg.s(live_key(m).c_str()); };
        if (ms.size() > 1) { // the screens as they stand on the desk
            RECT all{};
            vector<RECT> rs;
            for (HMONITOR m : ms) { MONITORINFO mi{sizeof mi}; GetMonitorInfoW(m, &mi), rs.push_back(mi.rcMonitor), UnionRect(&all, &all, &rs.back()); }
            float k = std::min((w - 170) / (all.right - all.left), 112.f / (all.bottom - all.top)), h_ = (all.bottom - all.top) * k;
            fill({x, y, w, h_ + 28}, 16 * th.radius, th.fill);
            float x0 = x + 14;
            for (size_t i = 0; i < ms.size(); ++i) {
                Rc r{x0 + (rs[i].left - all.left) * k, y + 14 + (rs[i].top - all.top) * k, (rs[i].right - rs[i].left) * k, (rs[i].bottom - rs[i].top) * k};
                if (rtl) r.x = 2 * x0 + (all.right - all.left) * k - r.r(); // left stays left
                r = r.in(2);
                uint64_t id_ = id("scr", i);
                wstring l = now(ms[i]);
                fill(r, 7, th.fill2), img(thumb(l.empty() || !cfg.b("live.on", true) ? wall_files[ms[i]] : live_file(l).empty() ? l : live_file(l)), r, 7);
                bool on = !at_mon || at_mon == ms[i];
                stroke(r.in(on ? -2.f : 0), 9, on ? th.accent : mix(th.line, th.text, hov(id_) * .5f), on ? 2.5f : 1);
                Rc n{r.cx() - 11, r.cy() - 11, 22, 22};
                fill(n, 11, rgb(0x101018, .72f)), text(std::to_wstring(i + 1), {n.x, n.y, 22, 21}, 12, rgb(0xffffff), CENTER, 700);
                hit(id_, r, [this, m = ms[i]](const Ev&) { at_mon = at_mon == m ? nullptr : m; });
            }
            button(id("scrall"), {x + w - 136, y + (h_ + 28) / 2 - 18, 122, 36}, 0, T(L"All screens", L"كل الشاشات"), [this] { at_mon = nullptr; }, !at_mon);
            y += h_ + 40;
        }
        HMONITOR first = at_mon ? at_mon : ms[0];
        bool same = true;
        for (HMONITOR m : ms) same &= at_mon || now(m) == now(first);
        wstring cur = same && (demo || cfg.b("live.on", true)) ? now(first) : same ? L"" : L"?";
        auto use = [this, ms](const wstring& k) {
            for (HMONITOR m : ms) if (!at_mon || at_mon == m) cfg.set(live_key(m).c_str(), k);
            if (!k.empty() && !cfg.b("live.on", true)) cfg.set("live.on", true);
        };
        struct Tile { wstring k, n; ID2D1Bitmap* b; };
        vector<Tile> v{{L"", T(L"The one of Windows", L"خلفية الويندوز"), thumb(demo ? L"demo" : wall_files[first])}};
        for (auto& k : scene_kinds) v.push_back({k.id, T(k.en, k.arb), thumb(k.id)});
        const size_t moves = v.size() + made_list().size();
        for (auto& [k, name] : made_list()) v.push_back({k, name, thumb(k)});
        if (!live_file(cur).empty()) v.push_back({cur, T(L"Your own", L"خلفيتك المتحركة"), thumb(live_file(cur))});
        float tw_ = (w - 24) / 3, th_ = tw_ * 9 / 16;
        for (size_t i = 0; i < v.size(); ++i) {
            Rc r{x + (i % 3) * (tw_ + 12), y + (i / 3) * (th_ + 34), tw_, th_};
            uint64_t k = idw("walltile", v[i].k);
            if (row_heard) row_heard(LK_BUTTON, v[i].n, L"", r);
            bool on = cur == v[i].k;
            float g = hov(k);
            fill(r, 14 * th.radius, th.fill2), img(v[i].b, r.in(-g), 14 * th.radius);
            stroke(r.in(on ? -3.f : 0), (on ? 17 : 14) * th.radius, on ? th.accent : fade(th.text, .10f + .25f * g), on ? 3.f : 1.f);
            if (i && i < moves) { Rc q{r.r() - 34, r.b() - 30, 24, 20}; fill(q, 10, rgb(0x101018, .66f)), glyph(0xE768, q, 9, rgb(0xffffff)); }
            text(v[i].n, {r.x + 4, r.b() + 5, tw_ - 8, 22}, 12.5f, on ? th.text : th.dim, LEFT, on ? 700 : 500);
            hit(k, r, [use, kk = v[i].k](const Ev&) { use(kk); });
        }
        y += ((v.size() + 2) / 3) * (th_ + 34) + 6;
        button(id("wmake"), {x, y, 300, 38}, 0xE790, T(L"Make one from layers", L"اعمل وحدة من طبقات"), [this] { barq_go(L"workshop"); });
        text(T(L"The workshop: sky, mountains, a city, rain, who walks by", L"الورشة: سما وجبال ومدينة ومطر ومين بيمشي"), {x + 312, y, w - 316, 38}, 12.5f, th.dim), y += 46;
        button(id("wpic"), {x, y, 146, 38}, 0xEB9F, T(L"My picture", L"صورة من عندي"), [this, use] {
            wstring f;
            if (ask_file(h, L"JPG, PNG, BMP, WEBP, HEIC\0*.jpg;*.jpeg;*.png;*.bmp;*.webp;*.heic;*.jxl;*.tif\0", f)) use(L""), wall_set(at_mon, f);
        }, true);
        button(id("wgif"), {x + 154, y, 146, 38}, 0xE8B9, T(L"My GIF", L"GIF من عندي"), [this, use] {
            wstring f;
            if (!ask_file(h, L"GIF\0*.gif\0", f)) return;
            Gif g;
            bad_pic = !g.open(f);
            if (!bad_pic) use(L"gif:" + f), thumbs_asked = false;
        });
        button(id("wvid"), {x + 308, y, 146, 38}, 0xE8B2, T(L"My film", L"فيديو من عندي"), [this, use] {
            wstring f;
            if (ask_file(h, L"MP4, MOV, WMV, MKV\0*.mp4;*.m4v;*.mov;*.wmv;*.mkv;*.avi;*.webm\0", f)) use(L"vid:" + f), thumbs_asked = false;
        });
        y += 46, button(id("wdeep"), {x, y, 300, 38}, 0xE81E, T(L"My picture, with depth", L"صورتي، مع عمق"), [this, use] {
            wstring f;
            if (ask_file(h, L"JPG, PNG, BMP, WEBP, HEIC\0*.jpg;*.jpeg;*.png;*.bmp;*.webp;*.heic;*.jxl;*.tif\0", f)) use(L"pic:" + f), thumbs_asked = false;
        });
        text(T(L"It moves a little with the mouse", L"بتتحرك شوي مع الماوس"), {x + 312, y, w - 316, 38}, 12.5f, th.dim), y -= 46;
        if (!demo && wall_had(at_mon)) button(id("wold"), {x + 462, y, std::min(200.f, w - 462), 38}, 0xE7A7, T(L"The one from before", L"رجّع القديمة"), [this, use] { use(L""), wall_back(at_mon); });
        y += 94;
        if (bad_pic) text(T(L"This file can not be read as a picture.", L"هاد الملف ما قدرت أقرأه كصورة."), {x + 4, y, w, 24}, 13, rgb(0xff6b6b)), y += 28;
        pick(T(L"My picture on the screen", L"الصورة على الشاشة"), L"", "wall.fit", L"fill", {{L"fill", T(L"Fill", L"تعبّي")}, {L"fit", T(L"Whole", L"كاملة")}, {L"stretch", T(L"Stretch", L"تنمط")}, {L"center", T(L"Middle", L"بالنص")}});
        head(T(L"Through the day", L"على مدار اليوم"));
        if (sw(T(L"A picture for each part of the day", L"صورة لكل وقت من اليوم"), T(L"On all screens. It changes with the prayer times of your town.", L"على كل الشاشات. بتتغير حسب مواقيت مدينتك."), "wall.hours", false); cfg.b("wall.hours", false)) {
            const wchar_t* names[][2] = {{L"Morning", L"الصبح"}, {L"Day", L"النهار"}, {L"Evening", L"المسا"}, {L"Night", L"الليل"}};
            float cw = (w - 36) / 4, ch = cw * 9 / 16;
            for (int i = 0; i < 4; ++i) {
                Rc r{x + i * (cw + 12), y, cw, ch};
                string key = "wall.h" + std::to_string(i);
                wstring f = cfg.s(key.c_str());
                uint64_t k = id("hour", i);
                fill(r, 12 * th.radius, mix(th.fill, th.fill2, hov(k)));
                if (f.empty()) glyph(0xE710, r, 16, th.dim);
                else img(thumb(f), r, 12 * th.radius);
                stroke(r, 12 * th.radius, fade(th.text, .10f + .25f * hov(k)), 1);
                text(T(names[i][0], names[i][1]), {r.x, r.b() + 4, cw, 22}, 12.5f, th.dim, CENTER, 500);
                hit(k, r, [this, key, f](const Ev& e) {
                    wstring n;
                    if (e.kind == RCLICK) cfg.set(key.c_str(), wstring());
                    else if (ask_file(h, L"JPG, PNG, BMP, WEBP, HEIC\0*.jpg;*.jpeg;*.png;*.bmp;*.webp;*.heic;*.jxl;*.tif\0", n)) cfg.set(key.c_str(), n), thumbs_asked = false;
                }, CLICK | RCLICK, T(L"Click to choose, right-click to empty", L"اكبس لتختار، وكليك يمين لتفضّيها"));
            }
            y += ch + 36;
        }
        head(T(L"Moving wallpapers", L"الخلفيات المتحركة"));
        sw(T(L"Moving wallpapers", L"تشغيل الخلفيات المتحركة"), T(L"Off: the picture of Windows is back at once, and no memory is used", L"إذا طفيتها بترجع خلفية الويندوز فوراً وما بتاخذ رام"), "live.on", true);
        pick(T(L"Smoothness", L"نعومة الحركة"), T(L"Smoother needs more of the processor", L"كل ما زادت أخذت من المعالج أكثر"), "live.fps", L"15", {{L"8", T(L"Light", L"خفيفة")}, {L"15", T(L"Normal", L"عادية")}, {L"24", T(L"Smooth", L"ناعمة")}});
        sw(T(L"They notice the mouse", L"بينتبهوا للماوس"), T(L"Eyes follow it, fish swim away", L"العيون بتلحقه، والسمك بيهرب منه"), "live.mouse", true);
        sw(T(L"Depth", L"عمق"), T(L"The drawn ones move in layers with the mouse, and a soft light goes with it", L"الخلفيات المرسومة بتتحرك طبقات مع الماوس، وضو خفيف بيلحقه"), "live.depth", false);
        sw(T(L"Rest on battery", L"توقف على البطارية"), L"", "live.bat", true);
        if (static wstring fit; !demo) { wstring f = cfg.s("wall.fit", L"fill"); if (!fit.empty() && f != fit) wall_set(nullptr, L""); fit = f; }
        text(T(L"A film needs the most, about as much as watching it. Its sound stays off.\nThey stand still by themselves while windows cover the screen, in a game, and when the PC is locked.", L"الفيديو أكثر واحد بياخذ من الجهاز، تقريباً زي ما تحضره. وصوته مطفي.\nبتوقف لحالها لما النوافذ تغطي الشاشة، ووقت اللعب، ولما الجهاز يكون مقفول."), {x + 4, y, w - 8, 40}, 12.5f, th.dim, LEFT, 400, TF_WRAP), y += 44;
    }
    // ------------------------------------------------------------ characters
    void p_pets() {
        title(T(L"Characters", L"الشخصيات"), T(L"They walk about on your screen. Pick them up, throw them, click to pet them.", L"بتمشي على شاشتك. امسكها وارميها، واكبس عليها تدلّلها."));
        sw(T(L"Characters on the screen", L"شخصيات على الشاشة"), T(L"Off: they are gone, and use nothing", L"إذا طفيتها بيختفوا وما بياخذوا إشي من الجهاز"), "pet.on", false);
        auto v = cfg.list("pet.list", L"cat");
        head(T(L"Who comes along", L"مين بدك يمشي"));
        struct Tile { wstring k, n; };
        vector<Tile> t;
        for (auto& k : pet_kinds) t.push_back({k.id, T(k.en, k.arb)});
        auto mine = cfg.list("pet.mine", L"", L'|');
        for (auto& f : mine) t.push_back({L"own:" + f, f.substr(0, f.find_last_of(L'.'))});
        const int cols = 4;
        float cw = (w - (cols - 1) * 10) / cols, ch = 128;
        for (size_t i = 0; i < t.size(); ++i) {
            Rc r{x + (i % cols) * (cw + 10), y + (i / cols) * (ch + 10), cw, ch};
            uint64_t k = idw("pet", t[i].k);
            bool on = std::find(v.begin(), v.end(), t[i].k) != v.end();
            float g = hov(k);
            fill(r, 16 * th.radius, mix(th.fill, th.fill2, std::max(g, on ? 1.f : 0.f)));
            if (on) stroke(r, 16 * th.radius, th.accent, 2.5f);
            Rc q{r.cx() - 42, r.y + 6, 84, 84};
            if (t[i].k.rfind(L"own:", 0) == 0) {
                if (!thumbs.count(t[i].k)) {
                    Gif gf;
                    ComPtr<ID2D1Bitmap> b;
                    if (gf.open(pet_file(t[i].k))) { gf.next(); auto px = gf.px; cut_out(px, gf.w, gf.h); b = make_bitmap(px.data(), gf.w, gf.h); }
                    thumbs[t[i].k] = b;
                }
                if (auto* b = thumbs[t[i].k].Get()) { auto z = b->GetSize(); float f = std::min(78 / z.width, 78 / z.height); img(b, {q.cx() - z.width * f / 2, q.b() - 4 - z.height * f, z.width * f, z.height * f}); }
            } else {
                Pose o;
                float a = to(k ^ 5, hot == k ? 1.f : 0.f, 8);
                if (hot == k) { // shows what it can do while you point at it
                    static ULONGLONG t0 = GetTickCount64();
                    o.t = (GetTickCount64() - t0) / 1000.f, o.phase = o.t * 8, o.st = PET_WALK, set_to(id("walks"), 0), to(id("walks"), 1);
                } else o.st = i % 3 == 1 ? PET_SIT : PET_IDLE, o.t = .8f, o.happy = on && a < .5f && i % 2 == 0;
                pic(q, 120, [&](Pic& p) { pet_draw(p, t[i].k, o); });
            }
            if (row_heard) row_heard(LK_BUTTON, t[i].n, L"", r);
            text(t[i].n, {r.x + 8, r.b() - 32, r.w - 16, 22}, 12.5f, on ? th.text : th.dim, CENTER, on ? 700 : 500);
            hit(k, r, [v, kk = t[i].k, on](const Ev&) mutable {
                if (on) std::erase(v, kk); else if (v.size() < 8) v.push_back(kk);
                cfg.setlist("pet.list", v);
                if (!on && !cfg.b("pet.on", false)) cfg.set("pet.on", true);
            });
            if (i >= pet_kinds.size()) iconbtn(k + 1, {r.r() - 32, r.y + 6, 26, 26}, 0xE711, [v, mine, f = t[i].k.substr(4)]() mutable {
                std::erase(v, L"own:" + f), std::erase(mine, f), thumbs.erase(L"own:" + f);
                cfg.setlist("pet.list", v), cfg.setlist("pet.mine", mine, L'|'), DeleteFileW(pet_file(L"own:" + f).c_str()); // our copy, not the picture itself
            }, T(L"Remove", L"إزالة"), 10);
        }
        y += ((t.size() + cols - 1) / cols) * (ch + 10) + 4;
        button(id("petadd"), {x, y, 260, 38}, 0xE710, T(L"Add a character of my own", L"أضف شخصية من عندي"), [this, v, mine]() mutable {
            wstring f;
            if (!ask_file(h, L"PNG, GIF, JPG, WEBP\0*.png;*.gif;*.jpg;*.jpeg;*.webp;*.bmp\0", f)) return;
            Gif g;
            bad_pic = !g.open(f) || g.w > 4096 || g.h > 4096;
            if (bad_pic) return;
            g.shut();
            SHCreateDirectoryExW(nullptr, (data_dir() + L"\\pets").c_str(), nullptr);
            wstring n = f.substr(f.find_last_of(L'\\') + 1);
            for (auto& c : n) if (c == L',' || c == L'|') c = L' '; // lists are written with these
            size_t dot = n.find_last_of(L'.');
            wstring stem = n.substr(0, dot), ext = dot == wstring::npos ? L"" : n.substr(dot);
            for (int i = 2; PathFileExistsW(pet_file(L"own:" + n).c_str()); ++i) n = stem + fmt(L" %d", i) + ext;
            bad_pic = !CopyFileW(f.c_str(), pet_file(L"own:" + n).c_str(), TRUE);
            if (bad_pic) return;
            mine.push_back(n), cfg.setlist("pet.mine", mine, L'|');
            if (v.size() < 8) v.push_back(L"own:" + n), cfg.setlist("pet.list", v);
            if (!cfg.b("pet.on", false)) cfg.set("pet.on", true);
        }, true);
        text(bad_pic ? T(L"This file can not be read as a picture.", L"هاد الملف ما قدرت أقرأه كصورة.") : T(L"A PNG or a GIF. A plain background goes away by itself.", L"صورة PNG أو GIF. والخلفية السادة بتنشال لحالها."), {x + 274, y, w - 278, 38}, 12.5f, bad_pic ? rgb(0xff6b6b) : th.dim);
        y += 50;
        head(T(L"How they live", L"كيف بيعيشوا"));
        num(T(L"Size", L"الحجم"), L"", "pet.size", .5f, 2, 1, L"%.0f%%", .1f, 100);
        num(T(L"Speed", L"السرعة"), L"", "pet.speed", .4f, 2, 1, L"%.0f%%", .1f, 100);
        pick(T(L"Screens", L"الشاشات"), T(L"You can also carry one to another screen", L"وبتقدر تحملها بإيدك لشاشة ثانية"), "pet.screen", L"main", where());
        sw(T(L"Climb on windows", L"بيطلعوا على النوافذ"), T(L"They jump up and walk along the top edge", L"بينطّوا لفوق وبيمشوا على حافتها"), "pet.climb", true);
        sw(T(L"Run after the mouse", L"بيلحقوا الماوس"), L"", "pet.follow", false);
        sw(T(L"Play together", L"بيلعبوا مع بعض"), T(L"When two of them meet: they greet, chase each other, play ball or sit side by side", L"لما يلتقوا اثنين: بيسلّموا، بيركضوا ورا بعض، بيلعبوا طابة أو بيقعدوا جنب بعض"), "pet.play", false);
        sw(T(L"Say something now and then", L"بيحكوا كلمة من وقت لوقت"), T(L"A small bubble that suits the moment. Never in games or full screen, or while focusing.", L"فقاعة صغيرة بتناسب اللحظة. أبداً مش بالألعاب ولا بملء الشاشة ولا وقت التركيز."), "pet.talk", false);
        dance_rows(*this);
        if (cfg.b("pet.talk", false)) pick(T(L"How often", L"كل قديش"), L"", "pet.often", L"some", {{L"rare", T(L"Rarely", L"نادراً")}, {L"some", T(L"Now and then", L"أحياناً")}, {L"often", T(L"More often", L"أكثر شوي")}}, 330);
        grow_rows(*this, *this);
        head(T(L"Snow and rain", L"ثلج ومطر"));
        sw(T(L"Let it fall over the screen", L"خليه ينزل على الشاشة"), T(L"Clicks pass through. It rests in games and full screen.", L"الكبسات بتمر من خلاله. وبيوقف بالألعاب وبملء الشاشة."), "snow.on", false);
        if (cfg.b("snow.on", false)) {
            bool same = cfg.s("snow.what", L"snow") == L"auto";
            pick(T(L"What falls", L"شو بينزل"), same ? T(L"Only when it snows or rains where you are", L"بس لما تكون عم تثلج أو تشتي عندك") : L"", "snow.what", L"snow", {{L"snow", T(L"Snow", L"ثلج")}, {L"rain", T(L"Rain", L"مطر")}, {L"auto", T(L"As outside", L"زي برّا")}}, 330);
            if (!same) num(T(L"How much", L"قديش"), L"", "snow.much", 1, 3, 2, L"%.0f", 1);
            pick(T(L"Wind", L"الهوا"), L"", "snow.wind", L"0.15", {{L"-0.6", T(L"To the left", L"لليسار")}, {L"0", T(L"None", L"بدون")}, {L"0.15", T(L"A breeze", L"نسمة")}, {L"0.6", T(L"To the right", L"لليمين")}}, 400);
            auto at = where();
            at.push_back({L"board", T(L"The board", L"اللوحة")});
            bool board = cfg.s("snow.screen", L"main") == L"board";
            pick(T(L"Screens", L"الشاشات"), !board ? L"" : cfg.b("side.on", false) ? T(L"Only while the board is to be seen", L"بس لما تكون اللوحة ظاهرة") : T(L"The board is off: Desktop cards, A screen as a board", L"اللوحة مطفية: كروت سطح المكتب، شاشة كلوحة"), "snow.screen", L"main", at, 400);
            sw(T(L"Snow settles on the dock", L"الثلج بيتجمع على الدوك"), T(L"Soft heaps that grow slowly, and sparkle now and then", L"كومات ناعمة بتكبر شوي شوي، وبتلمع من وقت لوقت"), "snow.pile", true);
            sw(T(L"Rest on battery", L"يوقف على البطارية"), L"", "snow.bat", true);
        }
        sw(T(L"In front of windows", L"قدّام النوافذ"), T(L"Off: they stay on the desktop, behind everything", L"إذا طفيتها بيضلوا على سطح المكتب ورا كل إشي"), "pet.top", true);
        text(T(L"They fall asleep when you are away, and hide while you play or watch in full screen.", L"بيناموا لما تبعد عن الجهاز، وبيتخبّوا وقت اللعب والأفلام."), {x + 4, y, w, 24}, 12.5f, th.dim), y += 30;
    }
    void p_cards() {
        title(T(L"Desktop cards", L"كروت سطح المكتب"), T(L"Drag them where you like. Right-click one to change or remove it.", L"اسحبها وين ما بدك. وكليك يمين على الكرت بتغيّره أو بتشيله."));
        button(id("arr"), {x, y, 260, 40}, 0xE7C2, T(L"Arrange by dragging", L"تعديل بالسحب"), [this] { hide(true), arrange_open(2); }, true), y += 50;
        sw(T(L"Show the cards", L"إظهار الكروت"), L"", "cards.on", true);
        num(T(L"Glass", L"الزجاج"), T(L"All the way down: only the text", L"على الصفر: الكتابة بس"), "cards.glass", 0, 1, 1, L"%.0f", 1);
        auto v = cfg.list("cards", L"", L';');
        if (!v.empty()) head(T(L"On your desktop", L"الموجودة عندك"));
        for (int i = 0; i < (int)v.size(); ++i) {
            auto f = split(v[i], L':');
            if (f.size() < 3) continue;
            for (auto& k : card_kinds) {
                if (f[0] != k.id) continue;
                float z = f.size() > 3 ? (float)_wtof(f[3].c_str()) : 1;
                Rc r = row(T(k.en, k.arb), L"", 50, 300, k.icon);
                text(fmt(L"%.0f%%", z * 100), {r.r() - 290, r.y, 56, r.h}, 13, th.dim, RIGHT, 600);
                slider(id("cz", i), {r.r() - 222, r.cy() - 3, 150, 6}, (z - .7f) / 1.5f, [v, i, f](float n) mutable { v[i] = f[0] + L":" + f[1] + L":" + f[2] + fmt(L":%.2f", .7f + n * 1.5f) + (f.size() > 4 ? L":" + f[4] : L""), cfg.setlist("cards", v, L';'); });
                iconbtn(id("cx", i), {r.r() - 46, r.y + 9, 32, 32}, 0xE711, [v, i]() mutable { v.erase(v.begin() + i), cfg.setlist("cards", v, L';'); }, T(L"Remove", L"إزالة"), 11);
            }
        }
        head(T(L"Add", L"إضافة"));
        vector<std::pair<wstring, std::function<void()>>> c;
        for (auto& k : card_kinds) c.push_back({T(k.en, k.arb), [n = wstring(k.id)] { card_add(n); }});
        chips(c, 200);
        mine_rows(*this, *this);
        also_card_rows(*this, *this);
        head(T(L"Photos", L"الصور"));
        {
            wstring p = cfg.s("photo.path");
            Rc r = row(p.empty() ? T(L"A photo, or a folder of photos", L"صورة، أو مجلد صور") : T(L"On the card", L"على الكرت"), p.empty() ? L"" : L"\u200E" + p + L"\u200E", 58, p.empty() ? 270.f : 360.f, 0xEB9F);
            if (!p.empty()) button(id("phx"), {r.r() - 338, r.cy() - 18, 82, 36}, 0, T(L"Remove", L"شيلها"), [] { cfg.set("photo.path", wstring()); });
            button(id("phf"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Folder", L"مجلد"), [this] { photo_ask(h, true); }, true);
            button(id("php"), {r.r() - 248, r.cy() - 18, 114, 36}, 0, T(L"One photo", L"صورة"), [this] { photo_ask(h, false); });
        }
        pick(T(L"Shape", L"الشكل"), L"", "photo.shape", L"wide", {{L"wide", T(L"Wide", L"عريض")}, {L"square", T(L"Square", L"مربع")}, {L"tall", T(L"Tall", L"طويل")}}, 300);
        pick(T(L"Another one every", L"غيّر الصورة كل"), T(L"Or click the card", L"أو اكبس على الكرت"), "photo.every", L"30", {{L"5", T(L"5 min", L"5 دقايق")}, {L"30", T(L"30 min", L"30 دقيقة")}, {L"240", T(L"4 hours", L"4 ساعات")}, {L"1440", T(L"Day", L"يوم")}, {L"0", T(L"Never", L"أبداً")}}, 430);
        sw(T(L"In a mixed order", L"بدون ترتيب"), L"", "photo.mix", true);
        head(T(L"Notes", L"ورق الملاحظات"));
        pick(T(L"Paper", L"لون الورقة"), T(L"A removed note keeps its text and brings it back", L"الورقة اللي بتشيلها بيضل نصها، وبيرجع معها"), "note.paper", L"0", {{L"0", T(L"Glass", L"زجاج")}, {L"1", T(L"Yellow", L"أصفر")}, {L"2", T(L"Pink", L"زهري")}, {L"3", T(L"Green", L"أخضر")}, {L"4", T(L"Blue", L"أزرق")}}, 340);
        num(T(L"Letters", L"حجم الخط"), L"", "note.size", 12, 30, 16, L"%.0f", 1);
    }
    void quran_rows() {
        head(T(L"Daily portion of the Quran", L"وِرد القرآن"));
        num(T(L"Pages a day", L"كم صفحة باليوم"), T(L"20 a day: the whole Quran in a month", L"20 باليوم: ختمة كل شهر"), "quran.pages", 1, 40, 4, L"%.0f", 1);
        num(T(L"Where I am", L"وين وصلت"), T(L"The page that comes next, of 604", L"الصفحة الجاية، من 604"), "quran.page", 1, 604, 1, L"%.0f", 1);
        text(T(L"The card is under Desktop cards.", L"الكرت موجود بصفحة كروت سطح المكتب."), {x + 4, y, w, 22}, 12.5f, th.dim), y += 28;
    }
    void p_pray() {
        title(T(L"Prayer and Ramadan", L"الصلاة ورمضان"), T(L"Worked out on this PC from the place of your town. Nobody is asked online.", L"بتنحسب على جهازك من موقع مدينتك، وبدون نت."));
        sw(T(L"Prayer times", L"مواقيت الصلاة"), T(L"The island tells you when it is time", L"الجزيرة بتخبرك لما يحين الوقت"), "pray.on", pray_home());
        Rc r = row(pray_ready() ? town() : wstring(T(L"Which town are you in?", L"بأي مدينة أنت؟")), T(L"The same town as for the weather", L"نفس مدينة الطقس"), 58, 150, 0xE819);
        button(id("ptown"), {r.r() - 136, r.cy() - 18, 124, 36}, 0, T(L"Change", L"تغيير"), [this] { go(L"panels"); }, !pray_ready());
        vector<std::pair<wstring, wstring>> ms{{L"auto", wstring(T(L"By my region: ", L"حسب بلدي: ")) + T(pray_method().en, pray_method().arb)}};
        if (cfg.s("pray.method", L"auto") != L"auto") ms[0].second = T(L"By my region", L"حسب بلدي");
        for (auto& m : pray_methods) ms.push_back({m.id, T(m.en, m.arb)});
        turn(T(L"Method", L"طريقة الحساب"), T(L"Differs a few minutes", L"بتفرق كم دقيقة"), "pray.method", cfg.s("pray.method", L"auto"), ms);
        sw(T(L"Later Asr (Hanafi)", L"العصر على المذهب الحنفي"), L"", "pray.hanafi", false);
        if (pray_ready()) {
            head(T(L"Today: move a time by minutes, or silence it", L"اليوم: قدّم أو أخّر بالدقايق، أو طفّي التنبيه"));
            PrayNow p = pray_now();
            auto off = cfg.list("pray.not");
            static const char* fk[] = {"pray.fix0", "pray.fix1", "pray.fix2", "pray.fix3", "pray.fix4", "pray.fix5"};
            for (int i = 0; i < 6; ++i) {
                Rc c = row(pray_name(i), L"", 46, 330);
                int f = (int)cfg.f(fk[i], 0);
                text(clock_text(p.m[i]), {c.r() - 330, c.y, 90, c.h - 1}, 15, i == p.next ? th.accent : th.text, RIGHT, 650);
                iconbtn(id("pf-", i), {c.r() - 214, c.y + 8, 30, 30}, 0xE738, [k = fk[i], f] { cfg.set(k, std::to_wstring(std::max(-60, f - 1))); }, L"", 11);
                text(f ? fmt(L"\u200E%+d", f) : L"0", {c.r() - 184, c.y, 44, c.h - 1}, 13, f ? th.accent : th.dim, CENTER, 600);
                iconbtn(id("pf+", i), {c.r() - 140, c.y + 8, 30, 30}, 0xE710, [k = fk[i], f] { cfg.set(k, std::to_wstring(std::min(60, f + 1))); }, L"", 11);
                if (i == 1) continue; // sunrise is only shown
                wstring me = std::to_wstring(i);
                bool on = std::find(off.begin(), off.end(), me) == off.end();
                toggle(id("pn", i), {c.r() - 62, c.cy() - 12, 44, 24}, on, [off, me](bool v) mutable { if (v) std::erase(off, me); else off.push_back(me); cfg.setlist("pray.not", off); });
            }
        }
        head(T(L"Iqamah", L"الإقامة"));
        sw(T(L"Iqamah", L"وقت الإقامة"), T(L"After the call Barq counts down to it", L"بعد الأذان برق بيعدّ لحد الإقامة"), "iqama.on", true);
        if (cfg.b("iqama.on", true)) {
            text(T(L"Minutes after the call. Every mosque has its own, so set them like yours.", L"كم دقيقة بعد الأذان. كل مسجد وعادته، فحطها زي مسجدك."), {x + 4, y, w, 22}, 12.5f, th.dim), y += 28;
            static const char* ik[] = {"iqama.0", "iqama.2", "iqama.3", "iqama.4", "iqama.5", "iqama.6"};
            static const int in_[] = {0, 2, 3, 4, 5, 2};
            PrayNow p = pray_now();
            float cw = (w - 8) / 2;
            for (int i = 0; i < 6; ++i) {
                Rc c{x + (i % 2) * (cw + 8), y + (i / 2) * 52.f, cw, 46};
                int n = in_[i], v = iqama_min(n, i == 5);
                fill(c, 14 * th.radius, th.fill);
                text(i == 5 ? T(L"Jumu'ah", L"الجمعة") : n == 2 ? T(L"Dhuhr", L"الظهر") : pray_name(n), {c.x + 16, c.y, 90, c.h - 1}, 14, th.text, LEFT, 600);
                if (pray_ready()) text(v ? clock_text(p.m[n] + v) : T(L"none", L"بدون"), {c.r() - 196, c.y, 76, c.h - 1}, 13, th.dim, RIGHT, 600);
                iconbtn(id("iq-", i), {c.r() - 112, c.y + 8, 30, 30}, 0xE738, [k = ik[i], v] { cfg.set(k, std::to_wstring(std::max(0, v - 1))); }, L"", 11);
                text(std::to_wstring(v), {c.r() - 82, c.y, 40, c.h - 1}, 15, th.accent, CENTER, 700);
                iconbtn(id("iq+", i), {c.r() - 42, c.y + 8, 30, 30}, 0xE710, [k = ik[i], v] { cfg.set(k, std::to_wstring(std::min(90, v + 1))); }, L"", 11);
            }
            y += 3 * 52.f;
            num(T(L"Remind me again before it", L"ذكّرني مرة ثانية قبلها"), T(L"Minutes. 0: no", L"بالدقايق. 0: لأ"), "iqama.near", 0, 15, 5, L"%.0f", 1);
        }
        num(T(L"How long the call takes", L"مدة الأذان"), T(L"Minutes. Until then it says that it is time for the call.", L"بالدقايق. لحد ما يخلص بيضل كاتب حان وقت الأذان"), "pray.adhan", 1, 10, 4, L"%.0f", 1);
        head(T(L"Countdown", L"العد التنازلي"));
        pick(T(L"In the bar", L"بالبار"), L"", "pray.show", L"both", {{L"both", T(L"Time and what is left", L"الوقت وقديش ضايل")}, {L"left", T(L"What is left", L"قديش ضايل")}, {L"time", T(L"Time", L"الوقت")}}, 400);
        sw(T(L"In the island", L"بالجزيرة"), T(L"In place of the date, from the reminder until the iqamah", L"مكان التاريخ، من وقت التذكير لحد الإقامة"), "pray.isl", true);
        head(T(L"Reminder", L"التذكير"));
        num(T(L"Before the time", L"قبل الأذان"), T(L"Minutes. 0: only when it is time", L"بالدقايق. 0: بس لما يحين الوقت"), "pray.before", 0, 60, 10, L"%.0f", 5);
        sw(T(L"Pause music and videos", L"وقّف الأغاني والفيديو"), T(L"When it is time for prayer", L"لما يحين وقت الأذان"), "pray.pause", true);
        sw(T(L"Also over games", L"تنبيه فوق اللعبة"), T(L"For games in a borderless window. The game keeps the keyboard.", L"للألعاب بوضع Borderless. واللعبة ما بتفقد التركيز."), "pray.game", true);
        sw(T(L"In the home panel", L"بلوحة البيت"), T(L"A row with the five times", L"سطر بالمواقيت الخمسة"), "pray.home", true);
        button(id("ptry"), {x, y + 4, 190, 38}, 0xE7F4, T(L"See the reminder", L"شوف تنبيه الأذان"), [] { pray_say(pray_now().next, SAY_ADHAN, 0, false); }, true);
        if (cfg.b("iqama.on", true)) button(id("ptry2"), {x + 200, y + 4, 190, 38}, 0xE7F4, T(L"And for the iqamah", L"شوف تنبيه الإقامة"), [] { int n = pray_now().next; pray_say(n, SAY_TOGO, std::max(1, iqama_min(n, false) - (int)cfg.f("pray.adhan", 4)), false); });
        y += 54;
        head(T(L"Ramadan", L"رمضان"));
        pick(T(L"Ramadan mode", L"وضع رمضان"), pray_ready() ? T(L"By itself with the Hijri date", L"لحاله حسب التاريخ الهجري") : T(L"Choose your town first", L"اختار مدينتك أول"), "ramadan.mode", L"auto", {{L"auto", T(L"By itself", L"لحاله")}, {L"on", T(L"On", L"شغّال")}, {L"off", T(L"Off", L"مطفي")}}, 300);
        if (cfg.s("ramadan.mode", L"auto") != L"off") {
            pick(T(L"Countdown in the island", L"العد بالجزيرة"), T(L"To iftar, and to the end of suhoor", L"للإفطار، وللإمساك"), "ramadan.isl", L"all", {{L"all", T(L"All day", L"طول النهار")}, {L"near", T(L"The last hour", L"آخر ساعة")}, {L"off", T(L"No", L"بدون")}}, 330);
            num(T(L"Imsak before Fajr", L"الإمساك قبل الفجر"), T(L"Minutes", L"دقايق"), "ramadan.imsak", 0, 30, 10, L"%.0f", 1);
            sw(T(L"Tell me at imsak", L"ذكّرني وقت الإمساك"), L"", "ramadan.say", true);
            num(T(L"Tarawih after Isha", L"التراويح بعد العشاء"), T(L"A reminder so many minutes after the call. 0: none", L"تذكير بعد الأذان بكم دقيقة. 0: بدون"), "ramadan.tarawih", 0, 120, 20, L"%.0f", 5);
        }
    }
    void p_day() {
        title(T(L"Your day", L"يومك"), T(L"Reminders, habits, focus and rest, timers and football.", L"التذكيرات والعادات والتركيز والراحة والمؤقتات والمباريات."));
        morning_rows(*this, *this);
        head(T(L"Reminders", L"التذكيرات"));
        sw(T(L"Reminders", L"التذكيرات"), T(L"Type in Start: remind me tomorrow at 5 meeting", L"اكتب بقائمة ابدأ: ذكرني بكرا الساعة 5 اجتماع"), "remind.on", true);
        if (cfg.b("remind.on", true)) {
            sw(T(L"With a sound", L"مع صوت"), T(L"One short sound of Windows", L"صوت ويندوز قصير مرة وحدة"), "remind.sound", true);
            pick(T(L"Put off by", L"تأجيل"), T(L"The second button in the island", L"الزر الثاني بالجزيرة"), "remind.snooze", L"10", {{L"5", T(L"5 min", L"5 د")}, {L"10", T(L"10 min", L"10 د")}, {L"15", T(L"15 min", L"15 د")}, {L"30", T(L"30 min", L"30 د")}}, 300);
            button(id("rop"), {x, y + 4, 230, 38}, 0xEA8F, T(L"All reminders", L"كل التذكيرات"), [] { remind_open(L""); }, true), y += 50;
        }
        head(T(L"Habits", L"العادات"));
        auto hs = habit_names();
        for (size_t i = 0; i < hs.size(); ++i) drop_row(id("hab", (int)i), hs[i], L"", 0xE73E, [i] { habit_drop(i); });
        habit.enter = [this] { habit_add(habit.t), habit.put(L""); };
        field(id("habn"), {x, y, w - 120, 42}, habit, T(L"Something for every day: water, a walk...", L"إشي لكل يوم: شرب مي، مشي..."), 0xE710);
        button(id("haba"), {x + w - 112, y, 112, 42}, 0, T(L"Add", L"أضف"), [this] { habit.enter(); }, true), y += 50;
        text(T(L"They show up on the card. A click there says that it is done today.", L"بتطلع على كرت العادات، وكبسة هناك يعني عملتها اليوم."), {x + 4, y, w, 22}, 12.5f, th.dim), y += 28;
        head(T(L"Work and rest in turns", L"تركيز وراحة"));
        sw(T(L"One after the other", L"ورا بعض لحالهم"), T(L"Focus, then a short rest, and every fourth time a long one", L"تركيز، بعده راحة قصيرة، وكل رابع مرة راحة طويلة"), "focus.cycle", true);
        num(T(L"Focus", L"التركيز"), T(L"Minutes", L"دقايق"), "focus.work", 5, 90, 25, L"%.0f", 5);
        num(T(L"Rest", L"الراحة"), T(L"Minutes", L"دقايق"), "focus.rest", 1, 30, 5, L"%.0f", 1);
        num(T(L"Long rest", L"الراحة الطويلة"), T(L"Minutes", L"دقايق"), "focus.long", 5, 60, 15, L"%.0f", 5);
        sw(T(L"Barq keeps quiet while you focus", L"برق ما يزعجك وإنت مركّز"), L"", "focus.quiet", true);
        button(id("fgo"), {x, y + 4, 200, 38}, timer_.on && timer_.focus ? 0xE71A : 0xE7C8, timer_.on && timer_.focus ? T(L"Stop", L"وقّف") : T(L"Start now", L"ابدأ هسا"), [] { timer_.on && timer_.focus ? timer_start(0, false) : focus_start(); }, true), y += 54;
        hum_rows(*this, *this);
        head(T(L"Rest for the eyes", L"راحة العيون"));
        sw(T(L"Remind me to look away", L"ذكّرني أريّح عيوني"), T(L"Not during games or full screen", L"مش وقت اللعب ولا ملء الشاشة"), "eyes.on", false);
        if (cfg.b("eyes.on", false)) num(T(L"Every", L"كل"), T(L"Minutes in front of the screen", L"دقايق قدام الشاشة"), "eyes.every", 10, 90, 20, L"%.0f", 5), num(T(L"For", L"لمدة"), T(L"Seconds", L"ثواني"), "eyes.secs", 10, 60, 20, L"%.0f", 5);
        head(T(L"Off after a while", L"إطفاء بعد وقت"));
        pick(T(L"What", L"شو يعمل"), L"", "off.what", L"3", {{L"3", T(L"Switch off", L"إطفاء")}, {L"1", T(L"Sleep", L"سكون")}, {L"2", T(L"Restart", L"إعادة تشغيل")}}, 300);
        if (off_left()) {
            Rc r = row(off_words(), T(L"It tells you 5 minutes and 1 minute before", L"بيخبرك قبل بـ 5 دقايق وبدقيقة"), 58, 150, 0xE7E8);
            button(id("offx"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Call it off", L"إلغاء"), off_cancel, true);
        } else {
            static const int ms[] = {15, 30, 60, 90, 120, 180};
            float bw = (w - 5 * 8) / 6;
            for (int i = 0; i < 6; ++i) button(id("offm", i), {x + i * (bw + 8), y, bw, 40}, 0, ms[i] < 60 ? fmt(T(L"%d min", L"%d دقيقة"), ms[i]) : ms[i] == 60 ? T(L"1 hour", L"ساعة") : ms[i] == 90 ? T(L"1½ hours", L"ساعة ونص") : ms[i] == 120 ? T(L"2 hours", L"ساعتين") : T(L"3 hours", L"3 ساعات"), [m = ms[i]] { off_in(m); });
            y += 50;
        }
        also_day_rows(*this, *this);
        match_rows(*this, *this);
        badges_rows(*this, *this);
    }
    void p_shots() {
        title(T(L"Screenshots", L"لقطات وتسجيل"), T(L"Pictures, text and colours from the screen, drawing on it, and recordings.", L"صور ونصوص وألوان من الشاشة، والرسم عليها، والتسجيل."));
        auto go_row = [&](const wchar_t* t, const wstring& sub, wchar_t ic, uint64_t k, const wchar_t* b, std::function<void()> f) {
            Rc r = row(t, sub, 58, 150, ic);
            button(k, {r.r() - 126, r.cy() - 18, 114, 36}, 0, b, f, true);
        };
        go_row(T(L"Screenshot to draw on", L"لقطة شاشة مع رسم"), T(L"Arrows, boxes, pen, text and blurring, then copy or save", L"أسهم ومربعات وقلم ونص وتغبيش، وبعدها نسخ أو حفظ"), 0xE722, id("ts"), T(L"Open", L"افتح"), [] { shot_open(); });
        pick(T(L"Its shortcut", L"اختصارها"), shot_key_free ? L"" : T(L"Another program has it: choose another one", L"برنامج ثاني ماخذه، اختار غيره"), "shot.key", L"s", {{L"s", L"\u200ECtrl+Alt+S"}, {L"print", L"\u200EPrtSc"}, {L"ctrlprint", L"\u200ECtrl+PrtSc"}, {L"off", T(L"Off", L"بدون")}}, 400);
        if (cfg.s("shot.key", L"s") == L"print" && reg_dw(HKEY_CURRENT_USER, L"Control Panel\\Keyboard", L"PrintScreenKeyForSnippingEnabled", 1)) // Windows 11 takes it unless told otherwise
            go_row(T(L"Windows uses this key too", L"ويندوز كمان بيستعمل هالزر"), T(L"Switch off \"Use the Print screen key to open screen capture\" there", L"طفّي من هناك فتح أداة القص بزر Print screen"), 0xE765, id("tp"), T(L"Go there", L"وديني"), [] { run(L"ms-settings:easeofaccess-keyboard"); });
        {
            wstring d = shot_dir();
            Rc r = row(T(L"Saved in", L"بتنحفظ بـ"), L"\u200E" + d + L"\u200E", 58, 270, 0xE8B7);
            button(id("tsd"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Change", L"تغيير"), [this] { shot_dir_ask(h); }, true);
            button(id("tso"), {r.r() - 248, r.cy() - 18, 114, 36}, 0, T(L"Show", L"ورجيني"), [d] { run(PathFileExistsW(d.c_str()) ? d : d.substr(0, d.find_last_of(L'\\'))); });
        }
        float_rows(*this, *this);
        head(T(L"Drawing and recording", L"رسم وتسجيل"));
        go_row(T(L"Draw on the screen", L"الرسم على الشاشة"), T(L"Pen, marker, arrows and boxes over everything. Esc leaves.", L"قلم وفسفوري وأسهم ومربعات فوق كل إشي. وEsc للخروج."), 0xEDC6, id("tdraw"), T(L"Open", L"افتح"), [] { fun_soon(0); });
        sw(T(L"With Ctrl+Alt+X", L"مع Ctrl+Alt+X"), fun_key_free[0] ? L"" : T(L"Another program has it already", L"برنامج ثاني ماخذ هالاختصار"), "ink.key", true);
        sw(T(L"Drawings fade by themselves", L"الرسم بيختفي لحاله"), T(L"Good for explaining something", L"منيح لما تشرح إشي لحدا"), "ink.fade", false);
        if (cfg.b("ink.fade", false)) num(T(L"After", L"بعد"), T(L"Seconds", L"ثواني"), "ink.secs", 1, 20, 4, L"%.0f", 1);
        go_row(T(L"Whiteboard", L"لوح الرسم"), T(L"Pages to draw and write on, kept for the next time", L"صفحات للرسم والكتابة، بتضل محفوظة للمرة الجاية"), 0xE70F, id("tboard"), T(L"Open", L"افتح"), [this] { hide(true), board_open(); });
        go_row(T(L"Record a GIF", L"تسجيل GIF"), T(L"A part of the screen, up to 15 seconds, without sound", L"جزء من الشاشة، لحد 15 ثانية، بدون صوت"), 0xE8B2, id("tgif"), T(L"Open", L"افتح"), [] { fun_soon(1); });
        sw(T(L"With Ctrl+Alt+G", L"مع Ctrl+Alt+G"), fun_key_free[1] ? T(L"Once more stops it", L"وكمان مرة بتوقّفه") : T(L"Another program has it already", L"برنامج ثاني ماخذ هالاختصار"), "gif.key", true);
        num(T(L"At most", L"أطول إشي"), T(L"Seconds", L"ثواني"), "gif.secs", 3, 15, 15, L"%.0f", 1);
        pick(T(L"Pictures a second", L"كم صورة بالثانية"), T(L"More is smoother, and a larger file", L"الأكثر أنعم، بس الملف أكبر"), "gif.fps", L"12", {{L"10", L"10"}, {L"12", L"12"}, {L"15", L"15"}}, 240);
        pick(T(L"Size", L"الحجم"), T(L"Of the longer side, in dots", L"للضلع الأطول، بالنقاط"), "gif.size", L"1000", {{L"640", L"640"}, {L"1000", L"1000"}, {L"1600", L"1600"}, {L"0", T(L"As it is", L"زي ما هو")}}, 360);
        sw(T(L"Show the mouse in it", L"يبين الماوس فيه"), L"", "gif.mouse", true);
        go_row(T(L"Copy text from the screen", L"نسخ نص من الشاشة"), fmt(T(L"Pictures and videos too. Read by Windows, without internet: %s", L"حتى من الصور والفيديو. ويندوز بيقرأه بدون نت: %s"), read_languages().c_str()), 0xE8D2, id("t0"), T(L"Open", L"افتح"), [] { lens_open(0); });
        go_row(T(L"Read a QR code", L"اقرأ رمز QR"), T(L"From the screen, on this PC. It only shows what is in it, nothing opens by itself.", L"من الشاشة وعلى الجهاز نفسه. بس بيعرضلك شو فيه، وما بيفتح إشي لحاله."), 0xED14, id("t0qr"), T(L"Open", L"افتح"), [] { readqr_soon(); });
        go_row(T(L"Pick a colour", L"لاقط ألوان"), T(L"Click any point of the screen, the code is copied", L"اكبس على أي نقطة بالشاشة، والكود بينتسخ"), 0xEF3C, id("t1"), T(L"Open", L"افتح"), [] { lens_open(1); });
        pick(T(L"Colour code", L"كود اللون"), L"", "pick.form", L"hex", {{L"hex", L"\u200E#3FA2C8"}, {L"rgb", L"\u200Ergb()\u200E"}, {L"hsl", L"\u200Ehsl()\u200E"}}, 270);
        sw(T(L"Keys", L"اختصارات"), T(L"Ctrl+Alt with T: text, C: colour, W: the first saved places of windows", L"Ctrl+Alt مع T: نص، C: لون، W: أول ترتيب نوافذ محفوظ"), "keys.tools", true);
        seek_rows(*this, *this);
        tall_rows(*this, *this);
    }
    void open_row(const wchar_t* t, const wchar_t* sub, wchar_t ic, const wchar_t* what) { // opens one of the windows for files
        Rc r = row(t, sub, 58, 150, ic);
        button(idw("fo", what), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Open", L"افتح"), [what] { files_go(what); }, true);
    }
    void file_rows() {
        head(T(L"Files", L"الملفات"));
        sw(T(L"Look into a file with the space bar", L"شوف الملف بالمسطرة"), T(L"In Explorer and on the desktop. Space or Esc closes it, the arrows go on.", L"بالملفات وعلى سطح المكتب. المسطرة أو Esc بتسكّر، والأسهم للي بعده."), "peekfile.on", false);
        sw(T(L"Downloads in the island", L"التنزيلات بالجزيرة"), T(L"Name, size and speed while something loads", L"الاسم والحجم والسرعة وهو بينزل"), "down.on", true);
        if (cfg.b("down.on", true)) sw(T(L"Tell me when it is there", L"خبرني لما يخلص"), T(L"With a button to open it", L"مع زر ليفتحه"), "down.done", true);
        {
            wstring d = demo ? L"C:\\Downloads" : downloads_dir();
            Rc r = row(T(L"The folder for downloads", L"مجلد التنزيلات"), L"\u200E" + d + L"\u200E", 58, 270, 0xE8B7);
            button(id("fdd"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Change", L"تغيير"), [this] { downloads_ask(h); });
            if (!cfg.s("downloads.dir").empty()) button(id("fdw"), {r.r() - 248, r.cy() - 18, 114, 36}, 0, T(L"As Windows", L"زي ويندوز"), [] { cfg.set("downloads.dir", L""); });
        }
        open_row(T(L"Tidy Downloads", L"ترتيب التنزيلات"), T(L"Shows first what would go where. It can be undone.", L"بيورجيك أول شو بيروح وين. وبترجع."), 0xE896, L"tidy");
        open_row(T(L"Rename many files", L"تغيير أسماء ملفات كثيرة"), T(L"Numbers, dates, replace this by that. It can be undone.", L"أرقام وتواريخ وبدّل هاي بهاي. وبترجع."), 0xE8AC, L"rename");
        open_row(T(L"Smaller pictures", L"تصغير الصور"), T(L"To JPG or PNG, as new files beside the old ones", L"لـ JPG أو PNG، ملفات جديدة جنب القديمة"), 0xEB9F, L"pictures");
    }
    void disk_rows() {
        head(T(L"Disks", L"الأقراص"));
        open_row(T(L"What takes up the room", L"شو ماخذ المساحة"), T(L"The biggest folders and files. It only looks.", L"أكبر المجلدات والملفات. بس بيشوف."), 0xEDA2, L"disk");
        open_row(T(L"Files that are there twice", L"ملفات مكررة"), T(L"Finds what is there more than once. Only what you choose goes, to the Recycle Bin.", L"بيلاقي اللي موجود أكثر من مرة. وبيروح بس اللي بتختاره، على السلة."), 0xE8C8, L"twins");
        open_row(T(L"How the disks are doing", L"كيف وضع الأقراص"), T(L"Health, temperature and wear, as far as Windows tells", L"الصحة والحرارة والعمر، قد ما ويندوز بيحكي"), 0xE95E, L"health");
        sw(T(L"Warn me when a disk fails", L"نبهني إذا قرص بده يخرب"), T(L"A look every six hours, a note in the island", L"نظرة كل ست ساعات، وخبر بالجزيرة"), "disk.watch", true);
    }
    // ------------------------------------------------------------ modes and screen time
    void mode_go(const wstring& i) { mode_at = i, focus = nullptr; for (auto& m : modes_list()) if (m.id == i) mode_name.put(m.name); }
    void p_modes() {
        title(T(L"Modes and screen time", L"الأوضاع ووقت الشاشة"), T(L"One click sets the PC up for what you are about to do. Another brings it back.", L"كبسة بتجهّز الجهاز للي بدك تعمله، وكبسة ثانية بترجّعه."));
        auto l = modes_list();
        if (std::none_of(l.begin(), l.end(), [&](auto& m) { return m.id == mode_at; })) mode_go(l.empty() ? L"" : l[0].id);
        wstring now = cfg.s("mode.now");
        const int cols = 4;
        float cw = (w - (cols - 1) * 10) / cols, ch = 84;
        for (size_t i = 0; i <= l.size(); ++i) {
            if (i == l.size() && i >= 9) break; // as many as there are keys
            Rc r{x + (i % cols) * (cw + 10), y + (i / cols) * (ch + 10), cw, ch};
            uint64_t k = i < l.size() ? idw("modet", l[i].id) : id("modenew");
            if (row_heard) row_heard(LK_BUTTON, i < l.size() ? l[i].name : T(L"Your own", L"وضع من عندك"), L"", r);
            bool on = i < l.size() && l[i].id == mode_at;
            fill(r, 16 * th.radius, mix(th.fill, th.fill2, std::max(hov(k), on ? 1.f : 0.f)));
            if (on) stroke(r, 16 * th.radius, th.accent, 2.5f);
            glyph(i < l.size() ? l[i].icon : 0xE710, {r.x, r.y + 12, r.w, 32}, 22, on ? th.accent : th.dim);
            text(i < l.size() ? l[i].name : T(L"Your own", L"وضع من عندك"), {r.x + 8, r.b() - 34, r.w - 16, 22}, 13, on ? th.text : th.dim, CENTER, on ? 700 : 500);
            if (i < l.size() && now == l[i].id) fill({r.r() - 20, r.y + 10, 9, 9}, 4.5f, rgb(0x34c77b));
            hit(k, r, [this, i, l](const Ev&) { mode_go(i < l.size() ? l[i].id : mode_add()); });
        }
        y += (std::min<size_t>(l.size(), 8) / cols + 1) * (ch + 10) + 4;
        if (!l.empty()) {
            const wstring m = mode_at;
            bool on = now == m;
            field(id("mname"), {x, y, w - 340, 42}, mode_name, T(L"Name", L"الاسم"), 0xE70F);
            button(id("mgo"), {x + w - 330, y, 160, 42}, 0xE768, on ? T(L"Set it up again", L"جهّزه كمان مرة") : T(L"Start it", L"شغّله"), [m] { mode_start(m); }, !on);
            button(id("mback"), {x + w - 160, y, 160, 42}, 0xE7A7, T(L"Bring it back", L"رجّع زي ما كان"), [] { mode_start(L""); }, on);
            y += 50;
            Rc q = row(T(L"Sign", L"الرمز"), L"", 50, 440);
            wchar_t ic = 0;
            for (auto& e : l) if (e.id == m) ic = e.icon;
            for (int i = 0; i < 12; ++i) {
                Rc c{q.r() - 12 - (12 - i) * 35.f, q.cy() - 16, 32, 32};
                bool me = ic == mode_icons[i];
                fill(c, 9 * th.radius, me ? th.accent : fade(th.fill2, hov(id("mi", i)))), glyph(mode_icons[i], c, 15, me ? th.on_accent : th.dim);
                hit(id("mi", i), c, [m, i](const Ev&) { cfg.set(mode_key(m, "icon"), (float)i); });
            }
            wstring wl = cfg.s(mode_key(m, "wall")), out = cfg.s(mode_key(m, "out"));
            vector<std::pair<wstring, wstring>> o{{L"", T(L"Leave it", L"خليها")}, {L"-", T(L"The one of Windows", L"خلفية الويندوز")}};
            for (auto& k : scene_kinds) o.push_back({k.id, T(k.en, k.arb)});
            for (auto& k : made_list()) o.push_back(k);
            vector<wstring> gifs{wl};
            if (!demo) for (HMONITOR s_ : screens_all()) gifs.push_back(cfg.s(live_key(s_).c_str()));
            for (auto& g : gifs) if (!live_file(g).empty() && std::none_of(o.begin(), o.end(), [&](auto& e) { return e.first == g; })) o.push_back({g, g.substr(g.find_last_of(L'\\') + 1)});
            turn(T(L"Wallpaper", L"الخلفية"), T(L"On all screens", L"على كل الشاشات"), mode_key(m, "wall"), wl, o);
            o = {{L"", T(L"Leave it", L"خليه")}};
            for (auto& d : sound.outs) o.push_back(d);
            if (std::none_of(o.begin(), o.end(), [&](auto& e) { return e.first == out; })) o.push_back({out, T(L"Not connected now", L"مش موصول هسا")});
            turn(T(L"Sound output", L"مخرج الصوت"), T(L"Speakers or headphones", L"السماعات أو سماعة الرأس"), mode_key(m, "out"), out, o);
            const char* kv = mode_key(m, "vol");
            float v = cfg.f(kv, -1);
            q = row(T(L"Volume", L"مستوى الصوت"), v < 0 ? T(L"Stays as it is", L"بضل زي ما هو") : L"", 58, 330);
            if (v >= 0) text(fmt(L"%.0f", v), {q.r() - 318, q.y, 50, q.h}, 13, th.dim, RIGHT, 600), slider(id("mvol"), {q.r() - 250, q.cy() - 3, 164, 6}, v / 100, [kv](float f) { cfg.set(kv, std::round(f * 20) * 5); });
            toggle(id("mvon"), {q.r() - 62, q.cy() - 12, 44, 24}, v >= 0, [kv](bool b) { cfg.set(kv, b ? 40.f : -1.f); });
            sw(T(L"Barq keeps quiet", L"برق ما يزعجك"), T(L"No songs, batteries and other news in the island", L"بدون أغاني وبطاريات وأخبار ثانية بالجزيرة"), mode_key(m, "hush"), m == L"study");
            head(T(L"Programs it opens", L"البرامج اللي بيفتحها"));
            auto v_ = mode_apps(m);
            for (size_t i = 0; i < v_.size(); ++i) {
                Rc r = row(L"", L"", 46, 60);
                if (auto* p = icon(v_[i].app.target)) img(p, {r.x + 14, r.cy() - 11, 22, 22});
                text(v_[i].app.name, {r.x + 48, r.y, 330, r.h - 1}, 14, th.text, LEFT, 600);
                size_t n = v_[i].at.size();
                text(n ? n > 1 ? fmt(T(L"%d windows, with their places", L"%d نوافذ، مع أماكنهم"), (int)n) : wstring(T(L"with its place", L"مع مكانه")) : T(L"opens where it likes", L"بيفتح وين ما بده"), {r.r() - 330, r.y, 270, r.h - 1}, 12, th.dim, RIGHT);
                iconbtn(id("mx", i), {r.r() - 44, r.y + 7, 32, 32}, 0xE711, [m, v_, i]() mutable { v_.erase(v_.begin() + i), mode_apps_set(m, v_); }, T(L"Remove", L"إزالة"), 11);
            }
            button(id("mnow"), {x, y, 330, 40}, 0xE7C4, T(L"Take what is open now, at its places", L"خذ اللي مفتوح هسا بأماكنه"), [m] { mode_apps_set(m, seen_now()); }, v_.empty());
            button(id("mfile"), {x + 340, y, 170, 40}, 0xE710, T(L"Add a program", L"إضافة برنامج"), [this, m, v_]() mutable {
                wstring f;
                if (!ask_file(h, L"*.exe\0*.exe\0", f)) return;
                Win q{nullptr, L"", app_key(f), f};
                std::erase_if(v_, [&](auto& s_) { return s_.app.key == q.key; }), v_.push_back({{app_name(q), f, L"", q.key, L""}, {}}), mode_apps_set(m, v_);
            });
            if (m.rfind(L"own", 0) == 0) button(id("mdel"), {x + w - 180, y, 180, 40}, 0xE74D, sure == 2 ? T(L"Really?", L"أكيد؟") : T(L"Delete this mode", L"احذف هالوضع"), [this, m] { if (sure != 2) { sure = 2; return; } sure = 0, mode_drop(m); });
            y += 48;
            vector<std::pair<wstring, std::function<void()>>> c;
            for (auto& q_ : wins) {
                if (std::any_of(v_.begin(), v_.end(), [&](auto& s_) { return s_.app.key == q_.key; }) || std::any_of(c.begin(), c.end(), [&](auto& e) { return e.first == app_name(q_); })) continue;
                c.push_back({app_name(q_), [m, v_, key = q_.key]() mutable { for (auto& s_ : seen_now()) if (s_.app.key == key) v_.push_back(s_), mode_apps_set(m, v_); }});
            }
            chips(c, 500);
        }
        head(T(L"All modes", L"كل الأوضاع"));
        sw(T(L"Buttons in the quick settings", L"أزرارها بالإعدادات السريعة"), T(L"Start finds them by name as well", L"وقائمة ابدأ بتلاقيها بالاسم كمان"), "mode.quick", true);
        sw(T(L"Keys", L"اختصارات"), T(L"Ctrl+Alt+1 for the first, 2 for the second. The same again brings it back.", L"Ctrl+Alt+1 للأول و 2 للثاني. ونفس الاختصار بيرجّع."), "keys.modes", true);
        sw(T(L"Move windows to their places", L"رجّع النوافذ لأماكنها"), T(L"Also those that are open already", L"حتى اللي مفتوحة أصلاً"), "mode.place", true);
        sw(T(L"Prayer times always come through", L"مواقيت الصلاة بتوصلك دايماً"), T(L"Also while Barq keeps quiet", L"حتى لو برق ساكت"), "mode.pray", true);
        rules_rows(*this, *this);
        head(T(L"Screen time", L"وقت الشاشة"));
        sw(T(L"Write down which programs I use, and how long", L"سجّل أي برامج بستخدم وكم"), T(L"Off until you want it, because it records what you do. Names and minutes, nothing else.", L"مطفي لحد ما بدك ياه، لأنه بيسجّل شو بتعمل. أسماء ودقايق، وبس."), "usage.on", false);
        if (cfg.b("usage.on", false)) {
            num(T(L"Nobody is there after", L"اعتبرني مش موجود بعد"), T(L"Minutes without mouse and keyboard. Films and calls still count.", L"دقايق بدون ماوس وكيبورد. الأفلام والمكالمات بتنحسب."), "usage.away", 1, 15, 3, L"%.0f", 1);
            num(T(L"Keep it for", L"احتفظ فيه"), T(L"Days. Older ones are deleted by themselves, one sum a month stays.", L"أيام. والأقدم بينمسح لحاله، وبيضل منه بس مجموع الشهر."), "usage.days", 7, 365, 60, L"%.0f", 1);
        }
        auto no = cfg.list("usage.not", L"", L'|');
        for (size_t i = 0; i < no.size(); ++i) drop_row(id("un", i), T(L"Never recorded: ", L"ما بينحسب: ") + no[i].substr(no[i].find_last_of(L'\\') + 1), L"", 0xE711, [no, i]() mutable { no.erase(no.begin() + i), cfg.setlist("usage.not", no, L'|'); });
        button(id("uopen"), {x, y + 4, 170, 38}, 0xE9D2, T(L"Open it", L"افتحه"), [] { usage_open(); }, true);
        button(id("udel"), {x + 180, y + 4, 240, 38}, 0xE74D, sure == 3 ? T(L"Really delete all of it?", L"أكيد بدك تمسحه كله؟") : T(L"Delete all of it", L"امسحه كله"), [this] { if (sure != 3) { sure = 3; return; } sure = 0, usage_delete(); });
        text(T(L"It never leaves this PC.", L"وما بيطلع من جهازك أبداً."), {x + 434, y + 4, w - 436, 38}, 12.5f, th.dim), y += 54;
        story_rows(*this, *this);
        limit_rows(*this, *this);
    }
    // ------------------------------------------------------------ windows
    void zone_pic(Rc r, const wstring& v, bool on) {
        fill(r, 8 * th.radius, on ? fade(th.accent, .3f) : th.fill2);
        for (auto& p : split(v, L';')) {
            auto f = split(p, L',');
            if (f.size() != 4) continue;
            auto n = [&](int i) { return (float)_wtof(f[i].c_str()) / 100; };
            Rc q{r.x + 3 + n(0) * (r.w - 6), r.y + 3 + n(1) * (r.h - 6), n(2) * (r.w - 6), n(3) * (r.h - 6)};
            fill(q.in(1.5f), 4 * th.radius, on ? th.accent : fade(th.dim, .55f));
        }
    }
    void p_wins() {
        title(T(L"Windows", L"النوافذ"), T(L"Places to drop them into, homes, arrangements and Alt+Tab.", L"أماكن ترميهم فيها، وبيت لكل برنامج، وترتيبات محفوظة، وAlt+Tab."));
        head(T(L"Zones", L"تقسيم الشاشة"));
        sw(T(L"Drop windows into zones", L"ارمي النوافذ بأماكنها"), T(L"Hold the key below while you move a window", L"وإنت بتحرّك النافذة اضغط الزر اللي تحت"), "zones.on", true);
        if (cfg.b("zones.on", true)) {
            pick(T(L"Key", L"الزر"), L"", "zones.key", L"shift", {{L"shift", L"Shift"}, {L"ctrl", L"Ctrl"}}, 180);
            num(T(L"Space between them", L"الفراغ بينهم"), L"", "zones.gap", 0, 30, 8, L"%.0f", 2);
            for (int tall = 0; tall < 2; ++tall) {
                const char *k = tall ? "zones.tall" : "zones.wide", *own = tall ? "zones.tall.own" : "zones.wide.own";
                text(tall ? T(L"Upright screens", L"الشاشات الطولية") : T(L"Wide screens", L"الشاشات العريضة"), {x + 4, y + 4, w, 24}, 13, th.dim, LEFT, 600), y += 32;
                wstring now = cfg.s(k, tall ? L"two" : L"middle");
                auto sets = zone_sets(tall);
                float n = (float)sets.size() + 1, pw_ = tall ? 48.f : 74.f, ph_ = tall ? 76.f : 46.f, g = std::min(12.f, (w - n * pw_) / (n - 1));
                bool r_ = rtl; // the pictures show the screen as it is
                for (int i = 0; i < (int)n; ++i) {
                    bool mine = i == (int)sets.size();
                    wstring id_ = mine ? L"own" : sets[i].id;
                    Rc c{x + i * (pw_ + g), y, pw_, ph_};
                    uint64_t q = id(k, i + 40);
                    if (hov(q) > .02f) stroke(Rc{c.x - 2, c.y - 2, c.w + 4, c.h + 4}, 10 * th.radius, fade(th.accent, hov(q) * .7f), 1.5f);
                    if (mine) fill(c, 8 * th.radius, now == L"own" ? fade(th.accent, .3f) : th.fill2), glyph(0xE70F, c, 16, now == L"own" ? th.accent : th.dim);
                    else rtl = false, zone_pic(r_ ? Rc{W() - c.r(), c.y, c.w, c.h} : c, sets[i].v, now == id_), rtl = r_;
                    hit(q, c, [k, id_](const Ev&) { cfg.set(k, id_); }, CLICK, mine ? T(L"My own", L"من تصميمي") : L"");
                }
                y += ph_ + 14;
                if (now != L"own") continue;
                float ew = tall ? 190.f : std::min(420.f, w), eh = tall ? 338.f : ew * 9 / 16;
                Rc c{x + (w - ew) / 2, y, ew, eh};
                wstring v = zones_now(tall);
                rtl = false, zone_pic(r_ ? Rc{W() - c.r(), c.y, c.w, c.h} : c, v, false), rtl = r_;
                hit(id(own), c, [this, own, v, r_](const Ev& e) { cfg.set(own, zones_split(v, 100 * (r_ ? 1 - e.fx : e.fx), 100 * e.fy, e.kind == RCLICK)); }, CLICK | RCLICK);
                y += eh + 8;
                text(T(L"Click: cut it there side by side. Right click: one above the other.", L"كبسة: بتقسمها هناك جنب بعض. وكليك يمين: فوق بعض."), {x + 4, y, w - 130, 34}, 12.5f, th.dim);
                button(id(own, 1), {x + w - 120, y, 120, 34}, 0, T(L"Start again", L"من الأول"), [own] { cfg.set(own, wstring(L"")); });
                y += 46;
            }
        }
        pip_rows(*this, *this), nest_rows(*this, *this);
        head(T(L"Places of windows", L"ترتيب النوافذ"));
        for (size_t i = 0; i < layouts.size(); ++i) {
            Rc r = row(layouts[i].name, fmt(T(L"%d windows", L"%d نافذة"), (int)layouts[i].v.size()), 54, 200, 0xE7C4);
            button(id("la", i), {r.r() - 170, r.cy() - 17, 118, 34}, 0, T(L"Bring back", L"رجّعه"), [i] { layout_apply(i); }, true);
            iconbtn(id("lx", i), {r.r() - 44, r.cy() - 16, 32, 32}, 0xE711, [i] { layout_drop(i); }, T(L"Remove", L"إزالة"), 11);
        }
        field(id("ln"), {x, y, w - 176, 42}, spot, T(L"Name: work, games...", L"الاسم: شغل، ألعاب..."), 0xE70F);
        button(id("ls"), {x + w - 168, y, 168, 42}, 0xE74E, T(L"Save as it is now", L"احفظ الوضع هسا"), [this] { spot.enter(); }, true), y += 50;
        text(T(L"Put your windows where you like them on all screens, then save.", L"رتّب نوافذك على كل الشاشات زي ما بدك، وبعدها احفظ."), {x + 4, y, w, 22}, 12.5f, th.dim), y += 26;
        past_rows(*this, *this);
        groups_rows(*this, *this);
        head(L"Alt+Tab");
        sw(T(L"In the look of Barq", L"بشكل برق"), T(L"With live pictures. While playing, the one of Windows stays.", L"مع صور حيّة. ووقت اللعب بيضل تبع الويندوز."), "keys.tabs", false);
        head(T(L"Always in front", L"فوق الكل"));
        sw(T(L"Keys", L"اختصارات"), T(L"Ctrl+Alt+P: the window stays in front. Ctrl+Alt+L: see-through, more each time.", L"Ctrl+Alt+P: النافذة بتضل فوق الكل. وCtrl+Alt+L: بتصير شفافة، وكل كبسة أكثر."), "top.key", true);
        text(T(L"Also with a right click on a program in the dock.", L"وكمان من كليك يمين على البرنامج بالدوك."), {x + 4, y, w, 22}, 12.5f, th.dim), y += 28;
        head(T(L"Hide everything at once", L"إخفاء سريع"));
        sw(T(L"Key: Ctrl+Alt+H", L"اختصار: Ctrl+Alt+H"), T(L"All windows go away. Once more brings them back.", L"كل النوافذ بتختفي. وكمان مرة بترجع."), "hide.key", true);
        sw(T(L"Mute the sound as well", L"واكتم الصوت كمان"), L"", "hide.mute", true);
        sw(T(L"Pause what plays", L"ووقّف اللي شغّال"), L"", "hide.pause", true);
    }
    void p_over() {
        title(T(L"Games", L"الألعاب"), T(L"Barq steps back while you play, and can show the load on top.", L"برق بيهدّي حاله وأنت بتلعب، وبيقدر يعرضلك الاستهلاك فوق اللعبة."));
        sw(T(L"Play mode", L"وضع اللعب"), T(L"While a game is in front, Barq updates only every ten seconds", L"طول ما اللعبة قدامك، برق بيحدّث حاله كل عشر ثواني بس"), "game.on", true);
        sw(T(L"Games fill the whole screen", L"الألعاب بتعبّي الشاشة كلها"), T(L"A borderless game that opens beside the corner or too small gets all of it, and the bar gives way", L"لعبة بوردرلس فتحت مزاحة أو أصغر شوي بتاخذ الشاشة كلها، والبار بيختفي"), "bar.games", true);
        sw(T(L"Write down how long I play", L"سجّل كم بلعب"), T(L"In your settings folder only", L"بمجلد إعداداتك بس"), "game.log", true);
        if (cfg.b("game.log", true)) sw(T(L"Tell me afterwards", L"احكيلي بعد ما أخلص"), T(L"From five minutes on", L"إذا لعبت أكثر من خمس دقايق"), "game.say", true);
        plays_rows(*this, *this);
        games_rows(*this, *this), help_rows(*this, *this), ping_rows(*this, *this);
        auto pl = played_list();
        if (!pl.empty()) {
            head(T(L"The last seven days", L"آخر سبع أيام"));
            for (size_t i = 0; i < std::min<size_t>(6, pl.size()); ++i) {
                Rc r = row(pl[i].name, pl[i].today ? wstring(T(L"Today ", L"اليوم ")) + span_text(std::max(1, pl[i].today - 59)) : L"", 50, 150, 0xE7FC);
                text(span_text(std::max(1, pl[i].week - 59)), {r.r() - 150, r.y, 132, r.h - 1}, 15, th.accent, RIGHT, 700);
            }
        }
        auto more = cfg.list("game.apps");
        head(T(L"Also count these as games", L"اعتبر هاي كمان ألعاب"));
        for (size_t i = 0; i < more.size(); ++i) drop_row(id("ga", i), more[i], L"", 0xE7FC, [more, i]() mutable { more.erase(more.begin() + i), cfg.setlist("game.apps", more); });
        vector<std::pair<wstring, std::function<void()>>> gc;
        for (auto& q : wins) {
            wstring e = q.key.substr(q.key.find_last_of(L'\\') + 1);
            if (q.path.size() < 3 || q.path[1] != L':' || std::find(more.begin(), more.end(), e) != more.end() || std::any_of(gc.begin(), gc.end(), [&](auto& c) { return c.first == app_name(q); })) continue;
            gc.push_back({app_name(q), [more, e]() mutable { more.push_back(e), cfg.setlist("game.apps", more); }});
        }
        chips(gc, 400);
        head(T(L"Monitor", L"المراقب"));
        sw(T(L"Load on top of games", L"الاستهلاك فوق اللعبة"), T(L"Ctrl+Alt+O. For borderless windows; clicks go through, the game is never touched.", L"Ctrl+Alt+O. لوضع Borderless، والكبسات بتمر من خلاله، وما بيلمس اللعبة."), "overlay.on", false);
        pick(T(L"Corner", L"الزاوية"), L"", "overlay.at", L"1", {{L"0", T(L"Top left", L"فوق يسار")}, {L"1", T(L"Top right", L"فوق يمين")}, {L"2", T(L"Low left", L"تحت يسار")}, {L"3", T(L"Low right", L"تحت يمين")}}, 380);
        num(T(L"Size", L"الحجم"), L"", "overlay.size", .8f, 1.8f, 1, L"%.0f%%", .1f, 100);
        num(T(L"Background", L"الخلفية"), L"", "overlay.back", 0, 1, .6f, L"%.0f%%", .1f, 100);
        head(T(L"What it shows", L"شو بيعرض"));
        struct { const wchar_t *k, *n; } it[] = {{L"gpu", T(L"Graphics and temperature (NVIDIA)", L"كرت الشاشة وحرارته (NVIDIA)")}, {L"vram", T(L"Graphics memory (NVIDIA)", L"ذاكرة كرت الشاشة (NVIDIA)")}, {L"cpu", T(L"Processor", L"المعالج")}, {L"ram", T(L"Memory", L"الرام")}, {L"net", T(L"Internet", L"النت")}, {L"clock", T(L"Clock", L"الساعة")}, {L"ping", T(L"Ping", L"البنج")}};
        auto v = cfg.list("overlay.items", L"gpu,vram,cpu,ram,net,clock");
        for (int i = 0; i < 7; ++i) {
            auto at = std::find(v.begin(), v.end(), it[i].k);
            bool on = at != v.end();
            Rc r = row(it[i].n, L"", 46, 80);
            toggle(id("oi", i), {r.r() - 62, r.cy() - 12, 44, 24}, on, [v, k = wstring(it[i].k)](bool n) mutable { if (n) v.push_back(k); else std::erase(v, k); cfg.setlist("overlay.items", v); });
        }
    }
    void p_clean() {
        if (junk.empty() && !junk_busy && !demo && !gathering) junk_scan();
        title(T(L"Cleaning and programs", L"التنظيف والبرامج"), T(L"Only things programs build again by themselves. Nothing goes before you say so.", L"بس الأشياء اللي البرامج بتعيد بناءها لحالها. وما بينحذف إشي قبل ما توافق."));
        for (auto& d : stats.disks) {
            if (d.letter != L'C') continue;
            Rc r{x, y, w, 74};
            float f = (float)(1 - d.free_ / d.total);
            fill(r, 16 * th.radius, th.fill);
            text(fmt(T(L"%s free on C:", L"الفاضي على C: %s"), size_text(d.free_).c_str()), {r.x + 18, r.y + 10, 320, 26}, 16, th.text, LEFT, 650);
            text(size_text(d.total), {r.r() - 160, r.y + 10, 142, 26}, 13, th.dim, RIGHT);
            fill({r.x + 18, r.y + 46, r.w - 36, 10}, 5, th.fill2), fill({r.x + 18, r.y + 46, (r.w - 36) * f, 10}, 5, f > .92f ? rgb(0xff6b6b) : th.accent);
            y += 84;
        }
        double sum = 0;
        for (size_t i = 0; i < junk.size(); ++i) {
            auto& j = junk[i];
            if (j.on && j.bytes > 0) sum += j.bytes;
            Rc r = row(j.name, j.sub, 56, 190);
            text(j.bytes < 0 ? L"..." : size_text(j.bytes), {r.r() - 180, r.y, 100, r.h}, 14, th.text, RIGHT, 650);
            toggle(id("jk", i), {r.r() - 62, r.cy() - 12, 44, 24}, j.on, [this, i](bool v) { junk[i].on = v, sure = 0; });
        }
        y += 8;
        wstring t = junk_busy ? T(L"Looking...", L"بفحص...") : sure ? fmt(T(L"Yes, delete %s for good", L"أكيد، احذف %s نهائياً"), size_text(sum).c_str()) : fmt(T(L"Clean %s", L"نظّف %s"), size_text(sum).c_str());
        button(id("jgo"), {x, y, 270, 42}, junk_busy ? 0 : 0xE74D, t, [this, sum] { if (junk_busy || sum <= 0) return; if (!sure) { sure = 1; return; } sure = 0, junk_clean(); }, true);
        button(id("jre"), {x + 280, y, 130, 42}, 0xE72C, T(L"Look again", L"افحص من جديد"), [this] { sure = 0, junk_scan(); });
        if (junk_freed > 0) text(fmt(T(L"%s freed", L"تحرّر %s"), size_text(junk_freed).c_str()), {x + 424, y, 200, 42}, 14, th.accent, LEFT, 650);
        y += 52;
        open_row(T(L"Updates of programs", L"تحديث البرامج"), T(L"What has a newer version, through winget of Microsoft. Only what you choose is updated.", L"شو إله إصدار أجدد، عن طريق winget من مايكروسوفت. وبيتحدّث بس اللي بتختاره."), 0xE895, L"updates");
        leave_rows(*this, *this);
        head(T(L"Task Manager", L"مدير المهام"));
        sw(T(L"The one of Barq", L"تبع برق"), T(L"From the processor and memory in the bar, and from every menu", L"من المعالج والرام اللي بالبار، ومن كل القوائم"), "tasks.own", true);
        if (cfg.b("tasks.own", true)) {
            sw(T(L"Also with Ctrl+Shift+Esc", L"وكمان مع Ctrl+Shift+Esc"), T(L"In place of the one of Windows. That one stays in Ctrl+Alt+Del.", L"بدل تبع ويندوز. وهداك بيضل موجود بـ Ctrl+Alt+Del"), "keys.tasks", true);
            button(id("topen"), {x, y + 4, 170, 38}, 0xE9D9, T(L"Open it", L"افتحه"), [] { tasks_open(); }, true), y += 54;
        }
        heavy_rows(*this, *this);
    }
    void p_light() {
        title(T(L"Quieter Windows", L"تخفيف الويندوز"), T(L"The value from before is written down, so each switch goes back exactly.", L"القيمة القديمة بتنحفظ أول، فكل مفتاح بيرجع زي ما كان بالضبط."));
        for (size_t i = 0; i < tweaks.size(); ++i) {
            auto& t = tweaks[i];
            if (t.admin && !tweaks[i - 1].admin) head(T(L"Windows asks for an administrator", L"الويندوز بيطلب صلاحية مسؤول"));
            Rc r = row(T(t.en, t.arb), T(t.en2, t.arb2), 58, 80, t.admin ? 0xEA18 : 0);
            toggle(id("tw", i), {r.r() - 62, r.cy() - 12, 44, 24}, demo ? i % 3 != 1 : tweak_on(t), [i](bool v) { tweak_set(tweaks[i], v); });
        }
    }
    void p_start() {
        title(T(L"Startup programs", L"برامج بدء التشغيل"), T(L"The fewer start with Windows, the faster it is ready. Nothing is deleted.", L"كل ما قلّوا، الجهاز بيجهز أسرع. وما بينحذف إشي."));
        early_rows(*this, *this);
        head(T(L"Where you left off", L"وين وقفت"));
        sw(T(L"Pick up where I left off", L"كمّل من وين وقفت"), T(L"After you sign in, Barq offers to open what was open last time", L"لما تفتح الجهاز، برق بيقترح يفتح اللي كان مفتوح آخر مرة"), "again.on", true);
        if (cfg.b("again.on", true)) {
            sw(T(L"At the same places", L"وبنفس أماكنهم"), T(L"Every window goes back to its screen and size", L"كل نافذة بترجع لشاشتها وحجمها"), "again.place", true);
            auto no = cfg.list("again.not", L"", L'|');
            for (size_t i = 0; i < no.size(); ++i) drop_row(id("an", i), T(L"Never: ", L"ما بينقترح: ") + no[i].substr(no[i].find_last_of(L'\\') + 1), L"", 0xE711, [no, i]() mutable { no.erase(no.begin() + i), cfg.setlist("again.not", no, L'|'); });
            button(id("agtry"), {x, y + 4, 190, 38}, 0xE7F4, T(L"See what it looks like", L"شوف شكل السؤال"), [] { again_sample(); }), y += 54;
        }
        boots_rows(*this, *this);
        head(T(L"What starts with Windows", L"اللي بيفتح مع الويندوز"));
        newcomers_rows(*this);
        if (starts.empty() && !demo && !gathering) starts = startup_list();
        for (size_t i = 0; i < starts.size(); ++i) {
            auto& s_ = starts[i];
            wstring n = s_.name;
            if (n.size() > 4 && lower(n).ends_with(L".lnk")) n.resize(n.size() - 4);
            Rc r = row(n, s_.cmd, 56, 80, s_.root == HKEY_LOCAL_MACHINE ? 0xEA18 : 0xE7E8);
            toggle(id("su", i), {r.r() - 62, r.cy() - 12, 44, 24}, s_.on, [this, i](bool v) { startup_set(starts[i], v), starts.clear(); });
        }
        text(T(L"A shield means it is there for all users, so Windows asks for an administrator.", L"الدرع يعني إنه لكل المستخدمين، فالويندوز بيطلب صلاحية مسؤول."), {x + 4, y, w, 24}, 12.5f, th.dim), y += 30;
    }
    void calm_rows() {
        head(T(L"Calm screen", L"شاشة الهدوء"));
        sw(T(L"Calm screen", L"شاشة الهدوء"), T(L"Never during films, calls and games", L"ما بتطلع وقت الأفلام والمكالمات والألعاب"), "calm.on", true);
        num(T(L"After", L"بعد"), T(L"Minutes without mouse and keyboard", L"دقائق بدون ماوس وكيبورد"), "calm.min", 1, 60, 5, L"%.0f", 1);
        sw(T(L"Clock on the main screen only", L"الساعة على الشاشة الرئيسية بس"), T(L"The others are just blurred", L"الباقي بس بلور"), "calm.main", true);
        button(id("calmnow"), {x, y + 6, 170, 38}, 0xE7F8, T(L"Try it now", L"جرّبها هسا"), [] { cfg.v["calm.now"] = L"1"; }, true), y += 56;
        oled_rows(*this, *this);
    }
    void p_screens() {
        title(T(L"Screens", L"الشاشات"), T(L"Mouse, corners and light of all your screens, and what they show when nobody uses them.", L"الماوس والزوايا والإضاءة لكل شاشاتك، وشو بتعرض لما ما حدا يستعملها."));
        across_rows(*this, *this);
        head(T(L"Dim the other screens", L"تعتيم الشاشات الثانية"));
        sw(T(L"Only the screen in use stays bright", L"بس الشاشة اللي بتستعملها بتضل مضوية"), T(L"It follows you from screen to screen", L"وبتلحقك من شاشة لشاشة"), "dim.on", false);
        num(T(L"How dark", L"قديش عتمة"), L"", "dim.much", .1f, .95f, .6f, L"%.0f%%", .05f, 100);
        sw(T(L"Key: Ctrl+Alt+D", L"اختصار: Ctrl+Alt+D"), L"", "dim.key", true);
        head(T(L"Corners of the main screen", L"زوايا الشاشة الرئيسية"));
        const vector<std::pair<wstring, wstring>> o{{L"none", T(L"Nothing", L"ولا إشي")}, {L"windows", T(L"All windows", L"كل النوافذ")}, {L"desktop", T(L"Desktop", L"سطح المكتب")}, {L"start", T(L"Start", L"ابدأ")}, {L"quick", T(L"Quick settings", L"إعدادات سريعة")},
            {L"home", T(L"Home", L"اللوحة الرئيسية")}, {L"clip", T(L"Clipboard", L"الحافظة")}, {L"shelf", T(L"Shelf", L"الرف")}, {L"calm", T(L"Calm screen", L"شاشة الهدوء")}, {L"hide", T(L"Hide everything", L"إخفاء كل إشي")}, {L"lock", T(L"Lock", L"قفل")}};
        const wchar_t* cn[] = {T(L"Top left", L"فوق شمال"), T(L"Top right", L"فوق يمين"), T(L"Bottom left", L"تحت شمال"), T(L"Bottom right", L"تحت يمين")};
        for (int i = 0; i < 4; ++i) turn(cn[i], L"", corner_keys[i], cfg.s(corner_keys[i], L"none"), o);
        side_rows(*this, *this);
        head(T(L"Night light", L"ضو الليل"));
        sw(T(L"Warmer colours in the evening", L"ألوان أدفى المسا"), T(L"From Maghrib on, slowly. Switch the night light of Windows off.", L"من المغرب، شوي شوي. وطفّي الإضاءة الليلية تبعت ويندوز."), "night.on", false);
        num(T(L"How warm", L"قديش دافي"), L"", "night.k", .1f, 1, .5f, L"%.0f %%", .05f, 100);
        if (cfg.b("night.on", false)) {
            pick(T(L"Until", L"لحد"), L"", "night.end", L"fajr", {{L"fajr", T(L"Fajr", L"الفجر")}, {L"rise", T(L"Sunrise", L"الشروق")}}, 220);
            num(T(L"How slowly", L"على مهل"), T(L"Minutes from the one to the other", L"كم دقيقة لحد ما يكمل"), "night.slow", 5, 120, 45, L"%.0f", 5);
            sw(T(L"Off while a game runs", L"مطفي وقت اللعب"), L"", "night.game", true);
        }
        button(id("ntry"), {x, y + 4, 230, 38}, 0xE706, T(L"See it for five seconds", L"شوفه خمس ثواني"), [] { night_try(); }), y += 50;
        calm_rows();
    }
    void p_days() {
        title(T(L"Adhkar and occasions", L"الأذكار والمناسبات"), T(L"Remembrance, the daily portion, the Hijri date and the days that are coming.", L"الأذكار ووِرد القرآن والتاريخ الهجري والمناسبات الجاية."));
        head(T(L"Morning and evening adhkar", L"أذكار الصباح والمساء"));
        sw(T(L"A card at their time", L"كرت بوقتهم"), T(L"Click to count. It goes away when you are through.", L"اكبس عشان تعد. وبيختفي لما تخلص."), "adhkar.on", false);
        if (cfg.b("adhkar.on", false)) {
            sw(T(L"In the morning", L"الصبح"), T(L"After Fajr, until Dhuhr", L"بعد الفجر، لحد الظهر"), "adhkar.am", true);
            if (cfg.b("adhkar.am", true)) num(T(L"After Fajr", L"بعد الفجر"), T(L"Minutes", L"دقايق"), "adhkar.am.after", 0, 120, 20, L"%.0f", 5);
            sw(T(L"In the evening", L"المسا"), T(L"After Asr, until Isha", L"بعد العصر، لحد العشاء"), "adhkar.pm", true);
            if (cfg.b("adhkar.pm", true)) num(T(L"After Asr", L"بعد العصر"), T(L"Minutes", L"دقايق"), "adhkar.pm.after", 0, 120, 20, L"%.0f", 5);
        }
        button(id("aop"), {x, y + 4, 230, 38}, 0xE734, T(L"Show the card now", L"شوف الكرت هسا"), [] { adhkar_open(); }), y += 50;
        head(T(L"Remembrance and beads", L"الأذكار والمسبحة"));
        num(T(L"A new one every", L"ذكر جديد كل"), T(L"Minutes", L"دقايق"), "zikr.min", 1, 60, 10, L"%.0f", 1);
        pick(T(L"Beads", L"المسبحة"), L"", "zikr.mode", L"after", {{L"after", L"33 · 33 · 34"}, {L"free", T(L"Up to 100", L"لحد 100")}}, 240);
        auto z = cfg.list("zikr.mine", L"", L'|');
        for (size_t i = 0; i < z.size(); ++i) drop_row(id("zx", i), z[i], L"", 0xE734, [z, i]() mutable { z.erase(z.begin() + i), cfg.setlist("zikr.mine", z, L'|'); });
        field(id("zo"), {x, y, w - 126, 42}, own, T(L"Words of your own", L"ذكر أو دعاء من عندك"), 0xE710);
        button(id("za"), {x + w - 118, y, 118, 42}, 0, T(L"Add", L"أضف"), [this] { own.enter(); }, true), y += 50;
        quran_rows();
        head(T(L"Hijri date", L"التاريخ الهجري"));
        sw(T(L"Show it", L"إظهاره"), T(L"In the island, the calendar and on the cards", L"بالجزيرة والتقويم والكروت"), "hijri.on", pray_home());
        num(hijri_text(true).c_str(), T(L"Move it by days if the moon was seen on another day", L"قدّمه أو أخّره يوم حسب رؤية الهلال"), "hijri.shift", -2, 2, 0, L"\u200E%+.0f", 1);
        head(T(L"Days that are coming", L"المناسبات الجاية"));
        sw(T(L"Ramadan and both Eids", L"رمضان والعيدين"), L"", "soon.islam", pray_home());
        occ_more_rows(*this, *this), occ_rows(*this, *this);
        field(id("dn"), {x, y, w - 300, 42}, day_name, T(L"Exam, trip, birthday", L"امتحان، سفرة، عيد ميلاد"), 0xE710);
        field(id("dd"), {x + w - 292, y, 166, 42}, day_date, T(L"day/month/year", L"يوم/شهر/سنة"));
        button(id("da"), {x + w - 118, y, 118, 42}, 0, T(L"Add", L"أضف"), [this] { add_day(); }, true), y += 48;
        if (bad_date) text(T(L"Write the date like 25/6/2027", L"اكتب التاريخ مثل 25/6/2027"), {x + 4, y, w, 22}, 12.5f, rgb(0xff6b6b)), y += 26;
    }
    void p_files() {
        title(T(L"Files and disks", L"الملفات والأقراص"), T(L"Looking into them, tidying, and what takes up the room.", L"تشوف الملفات وترتبها، وتعرف شو ماخذ المساحة."));
        file_rows(), disk_rows();
    }
    void p_safe() {
        title(T(L"Privacy and safety", L"الخصوصية والأمان"), T(L"Who listens, who goes online, what is locked, and a copy of your settings.", L"مين بيسمع، ومين بيفوت عالنت، وشو مقفول، ونسخة من إعداداتك."));
        uses_rows(*this, *this);
        head(T(L"Microphone", L"المايك"));
        sw(T(L"Mute it from anywhere", L"كتم المايك من أي مكان"), T(L"Ctrl+Alt+M, or the button in the quick settings. It holds for every program.", L"Ctrl+Alt+M، أو الزر بالإعدادات السريعة. وبينكتم عن كل البرامج."), "mic.on", true);
        if (cfg.b("mic.on", true)) sw(T(L"Red sign in the island", L"إشارة حمرا بالجزيرة"), T(L"As long as nobody can hear you", L"طول ما المايك مكتوم"), "mic.isl", true);
        online_rows(*this, *this), check_rows(*this, *this), lock_rows(*this, *this), arc_rows(*this, *this);
    }
    void p_devices() {
        title(T(L"Phone and devices", L"التلفون والأجهزة"), T(L"Your phone as a remote, files to another PC, headphones and batteries.", L"تلفونك كريموت، وملفات لجهاز ثاني، والسماعات والبطاريات."));
        remote_rows(*this, *this), send_rows(*this, *this);
        outs_rows(*this, *this);
        sw(T(L"Volume of each program", L"صوت لكل برنامج"), T(L"In the quick settings", L"بالإعدادات السريعة"), "quick.apps", true);
        head(T(L"Batteries", L"البطاريات"));
        sw(T(L"Headphones, mouse, keyboard", L"السماعة والماوس والكيبورد"), T(L"Bluetooth devices that tell Windows their charge", L"أجهزة البلوتوث اللي بتعطي نسبة شحنها لويندوز"), "bat.on", true);
        num(T(L"Tell me at", L"نبّهني عند"), T(L"0: never", L"0: بدون تنبيه"), "bat.low", 0, 50, 20, L"%.0f%%", 5);
        for (auto& b : bats) { Rc r = row(b.name, L"", 46, 90, b.icon); text(fmt(L"%d%%", b.pct), {r.r() - 90, r.y, 72, r.h - 1}, 15, th.accent, RIGHT, 700); }
        if (bats.empty()) text(T(L"No connected device reports its charge right now.", L"ما في جهاز موصول بيعطي نسبة شحنه هسا."), {x + 4, y, w, 24}, 12.5f, th.dim), y += 30;
    }
    void p_about() {
        title(L"Barq  برق", T(L"Fast as lightning, light as air. Version " BARQ_VERSION, L"سريع زي البرق وخفيف زي الهوا. الإصدار " BARQ_VERSION));
        PROCESS_MEMORY_COUNTERS_EX m{sizeof m};
        GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&m, sizeof m);
        Rc r = row(T(L"Memory Barq uses right now", L"الرام اللي بيستخدمها برق هسا"), T(L"With this window open", L"مع هاي النافذة مفتوحة"), 58, 150, 0xE950);
        text(demo ? L"-" : size_text((double)m.PrivateUsage), {r.r() - 150, r.y, 132, r.h}, 17, th.accent, RIGHT, 700);
        r = row(T(L"Start with Windows", L"شغّله مع الويندوز"), L"", 58, 80);
        toggle(id("self"), {r.r() - 62, r.cy() - 12, 44, 24}, !demo && self_start(), [](bool v) { set_self_start(v); });
        Rc q = row(T(L"In place of the Windows taskbar", L"بدل شريط مهام الويندوز"), T(L"Ctrl+Alt+B switches back and forth at any time", L"Ctrl+Alt+B بتبدّل بينهم بأي وقت"), 58, 80);
        toggle(id("repl"), {q.r() - 62, q.cy() - 12, 44, 24}, cfg.b("bar.replace", true) && !try_mode, [](bool v) { if (!try_mode) cfg.set("bar.replace", v); });
        if (!installed_copy() && !demo) {
            r = row(T(L"Install", L"تثبيت"), T(L"Puts Barq in your programs folder and in Start. No administrator needed.", L"بيحط برق بمجلد برامجك وقائمة ابدأ. بدون صلاحية مسؤول."), 58, 140);
            button(id("inst"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Install", L"ثبّت"), [] { run(exe_path(), L"--install"); }, true);
        }
        head(T(L"New releases", L"الإصدارات الجديدة"));
        sw(T(L"Tell me about new releases", L"خبّرني لما ينزل إصدار جديد"), T(L"Asks GitHub once a day, and sends nothing about you or this PC", L"بيسأل GitHub مرة باليوم، وما بيبعت إشي عنك ولا عن جهازك"), "update.on", true);
        bool fresh = update_.st == Update::NEW || update_.st == Update::LOADS || (update_.st == Update::BAD && !update_.version.empty());
        r = row(fresh ? fmt(T(L"Barq %s is here", L"نزل برق %s"), update_.version.c_str()) : wstring(T(L"You have " BARQ_VERSION, L"عندك " BARQ_VERSION)),
            update_.st == Update::LOOKS ? T(L"Looking...", L"بشوف...") : update_.st == Update::LOADS ? T(L"Getting it...", L"عم ينزل...") : update_.st == Update::BAD ? update_.why.c_str() : update_.st == Update::SAME ? T(L"That is the newest", L"هاد أحدث إشي") : fresh ? T(L"Checked against its SHA-256 before it takes the place of this one", L"بنفحص بصمته SHA-256 قبل ما ياخذ مكان هاد") : L"", 58, 170, 0xE896);
        button(id("upd"), {r.r() - 156, r.cy() - 18, 144, 36}, 0, fresh ? T(L"Get it", L"نزّله") : T(L"Look now", L"شوف هسا"), [fresh] { if (fresh) update_go(); else update_look(true); }, fresh);
        if (wstring b = update_before(); !b.empty()) {
            r = row(fmt(T(L"The one before: %s", L"اللي قبله: %s"), b.c_str()), T(L"Still here, if the new one does not suit you", L"لسا موجود، إذا الجديد ما عجبك"), 58, 170, 0xE7A7);
            button(id("undo"), {r.r() - 156, r.cy() - 18, 144, 36}, 0, T(L"Go back to it", L"ارجع عليه"), [] { update_undo(); });
        }
        y += 8;
        button(id("reset"), {x, y, 260, 40}, 0xE7A7, sure ? T(L"Really start over?", L"أكيد بدك ترجّع كل إشي؟") : T(L"All settings back to default", L"رجّع كل الإعدادات للأصل"), [this] { if (!sure) { sure = 1; return; } sure = 0, cfg.erase(""), pins_load(), shell_update(true); });
        button(id("fold"), {x + 270, y, 190, 40}, 0xE8B7, T(L"Settings folder", L"مجلد الإعدادات"), [] { run(L"explorer.exe", L"\"" + data_dir() + L"\""); });
        button(id("quit"), {x + 470, y, 130, 40}, 0xE7E8, T(L"Quit", L"إغلاق برق"), [] { PostMessageW(host, WM_CLOSE, 0, 0); });
        y += 56;
        text(T(L"Free and open source, MIT license. No account, no tracking, no browser inside. The network is used for the weather and to ask for new releases.", L"مجاني ومفتوح المصدر برخصة MIT. بدون حساب ولا تتبع ولا متصفح جواته. وبيستخدم النت للطقس، وليسأل عن إصدار جديد."), {x + 4, y, w - 8, 44}, 13, th.dim, LEFT, 400, TF_WRAP | TF_TOP), y += 44;
    }

    struct P { const wchar_t *k, *n; wchar_t i; };
    static vector<P> pages() {
        return {{L"look", T(L"Look", L"المظهر"), 0xE790}, {L"bar", T(L"Bar", L"البار"), 0xE700}, {L"dock", T(L"Dock", L"الدوك"), 0xE90E}, {L"island", T(L"Island", L"الجزيرة"), 0xE7F4}, {L"isle", T(L"Island buttons", L"كبسات الجزيرة"), 0xE7C9}, {L"panels", T(L"Start, keys and weather", L"ستارت والأزرار والطقس"), 0xE71D},
            {L"wall", T(L"Wallpapers", L"الخلفيات"), 0xEB9F}, {L"pets", T(L"Characters", L"الشخصيات"), 0xED54}, {L"cards", T(L"Desktop cards", L"كروت سطح المكتب"), 0xF0E2}, {L"wins", T(L"Windows", L"النوافذ"), 0xE737}, {L"screens", T(L"Screens", L"الشاشات"), 0xE977}, {L"", L"", 0},
            {L"pray", T(L"Prayer and Ramadan", L"الصلاة ورمضان"), 0xE708}, {L"days", T(L"Adhkar and occasions", L"الأذكار والمناسبات"), 0xE734}, {L"day", T(L"Your day", L"يومك"), 0xE787}, {L"modes", T(L"Modes and screen time", L"الأوضاع ووقت الشاشة"), 0xE821}, {L"over", T(L"Games", L"الألعاب"), 0xE7FC}, {L"", L"", 0},
            {L"shots", T(L"Screenshots", L"لقطات وتسجيل"), 0xE722}, {L"files", T(L"Files and disks", L"الملفات والأقراص"), 0xE8B7}, {L"devices", T(L"Phone and devices", L"التلفون والأجهزة"), 0xE8EA}, {L"safe", T(L"Privacy and safety", L"الخصوصية والأمان"), 0xE72E},
            {L"clean", T(L"Cleaning and programs", L"التنظيف والبرامج"), 0xEA99}, {L"startup", T(L"Startup", L"بدء التشغيل"), 0xE7B5}, {L"light", T(L"Quieter Windows", L"تخفيف الويندوز"), 0xEA18}, {L"about", T(L"About Barq", L"عن برق"), 0xE946}};
    }
    void page_now() {
        if (page == L"bar") p_bar();
        else if (page == L"dock") p_dock();
        else if (page == L"island") p_island();
        else if (page == L"isle") p_isle();
        else if (page == L"panels") p_panels();
        else if (page == L"wall") p_wall();
        else if (page == L"pets") p_pets();
        else if (page == L"cards") p_cards();
        else if (page == L"wins") p_wins();
        else if (page == L"screens") p_screens();
        else if (page == L"pray") p_pray();
        else if (page == L"modes") p_modes();
        else if (page == L"day") p_day();
        else if (page == L"days") p_days();
        else if (page == L"shots") p_shots();
        else if (page == L"files") p_files();
        else if (page == L"devices") p_devices();
        else if (page == L"safe") p_safe();
        else if (page == L"over") p_over();
        else if (page == L"clean") p_clean();
        else if (page == L"light") p_light();
        else if (page == L"startup") p_start();
        else if (page == L"about") p_about();
        else p_look();
    }
    // ------------------------------------------------------------ the search
    struct Raw { int kind; wstring title, sub, extra; };
    static vector<vector<Raw>> walk(const Surface& like, const wstring& mode, bool everything) { // each page as it is, or with all it could show
        auto s_ = std::make_unique<Settings>(); // another one, so that nothing here moves
        s_->s = like.s, s_->mon = like.mon, s_->pw = like.pw, s_->ph = like.ph, s_->px = like.px, s_->py = like.py, s_->mode_at = mode;
        vector<vector<Raw>> o;
        auto before = std::move(row_heard);
        gathering = true, config_all_on(everything);
        for (auto& p : pages()) {
            if (!p.i) continue;
            auto& v = o.emplace_back();
            Rc last{}; // a button on a row belongs to it
            row_heard = [&](int kind, const wstring& t, const wstring& sub, Rc r) {
                if (kind == LK_ROW) last = r;
                bool in = !v.empty() && last.h > 0 && r.cy() > last.y && r.cy() < last.b() && kind != LK_ROW;
                if (kind == LK_EXTRA || in) { if (!v.empty() && (in || kind == LK_EXTRA)) v.back().extra += L" " + t; }
                else if (!trim(t).empty()) v.push_back({kind, t, sub, L""});
            };
            s_->page = p.k, s_->x = 256, s_->w = 660, s_->y = 0, s_->hits.clear();
            { PROF("gp " + utf8(p.k)); s_->page_now(); }
        }
        gathering = false, config_all_on(false);
        row_heard = std::move(before);
        return o;
    }
    static vector<Lookup> gather(const Surface& like, const wstring& mode) {
        PROF("gather");
        auto now = walk(like, mode, false), whole = walk(like, mode, true);
        auto ps = pages();
        std::erase_if(ps, [](auto& p) { return !p.i; });
        ar = !ar; // only what the pages would say: nothing is painted meanwhile
        auto now2 = walk(like, mode, false), whole2 = walk(like, mode, true);
        auto ps2 = pages();
        ar = !ar;
        std::erase_if(ps2, [](auto& p) { return !p.i; });
        vector<Lookup> o;
        for (size_t n = 0; n < ps.size(); ++n) {
            std::map<wstring, int> have;
            for (auto& e : now[n]) ++have[e.title];
            auto add = [&](const vector<Raw>& l, const vector<Raw>& l2, bool hidden) {
                bool same = l.size() == l2.size();
                std::map<wstring, int> count;
                wstring near_;
                int near_nth = 0;
                for (size_t i = 0; i < l.size(); ++i) {
                    auto& e = l[i];
                    int c = count[e.title]++;
                    bool there = c < have[e.title];
                    if (there) near_ = e.title, near_nth = c;
                    if (hidden == there) continue;
                    Lookup k;
                    k.kind = e.kind, k.nth = c, k.page = ps[n].k, k.icon = ps[n].i, k.title = e.title, k.sub = e.sub, k.extra = e.extra, k.where = ps[n].n, k.where2 = ps2[n].n;
                    if (same && l2[i].kind == e.kind) k.other = l2[i].title, k.sub2 = l2[i].sub, k.extra += L" " + l2[i].extra;
                    if (e.kind == LK_PAGE) k.title = ps[n].n, k.extra += L" " + e.title + L" " + k.other, k.other = ps2[n].n;
                    k.off = hidden, k.near_ = near_, k.near_nth = near_nth;
                    lookup_ready(k);
                    o.push_back(std::move(k));
                }
            };
            add(now[n], now2[n], false), add(whole[n], whole2[n], true);
        }
        return o;
    }
    void look_up() {
        if (find.t.empty()) { found.clear(), all.clear(), scroll = 0, set_to(id("scroll"), 0); return; }
        sel = 0, scroll = 0, set_to(id("scroll"), 0), asked = true;
    }
    void open(Lookup e) { // a copy: the list is thrown away
        find.put(L""), found.clear(), all.clear();
        go(e.page);
        if (e.kind == LK_PAGE) return;
        goal = e.off ? e.near_ : e.title, goal_nth = e.off ? e.near_nth : e.nth, goal_new = true, glow = GetTickCount64() + 2600;
    }
    void results(Rc c) {
        text(T(L"Search", L"البحث"), {x, y, w, 38}, 27, th.text, LEFT, 700), y += 40;
        text(found.empty() ? T(L"Nothing has that name. Try another word, in Arabic or English.", L"ما في إشي بهالاسم. جرّب كلمة ثانية، بالعربي أو بالإنجليزي.") : T(L"Enter opens the first one, the arrow keys choose another", L"Enter بيفتح الأول، وبالأسهم بتختار غيره"), {x, y, w, 22}, 13.5f, th.dim), y += 36;
        for (int n = 0; n < (int)found.size(); ++n, y += 62) {
            if (y > c.b() || y < c.y - 62) continue;
            auto& e = all[found[n]];
            uint64_t k = id("fnd", n);
            Rc r{x, y, w, 56};
            fill(r, 14 * th.radius, mix(th.fill, th.fill2, std::max(hov(k), n == sel ? .8f : 0.f)));
            if (n == sel) stroke(r.in(.5f), 14 * th.radius, fade(th.accent, .6f), 1.2f);
            glyph(e.icon, {r.x + 14, r.y, 24, r.h}, 16, th.accent);
            float off = e.off ? 104.f : 0;
            text(e.title, {r.x + 52, r.cy() - 21, r.w - 70 - off, 21}, 14, th.text, LEFT, 600);
            text(e.kind == LK_PAGE ? wstring(T(L"A whole page", L"صفحة كاملة")) : e.where + (e.sub.empty() ? L"" : L"  ·  " + e.sub), {r.x + 52, r.cy() + 1, r.w - 70 - off, 18}, 12, th.dim);
            if (e.off) fill({r.r() - 108, r.cy() - 12, 94, 24}, 12, th.fill2), text(T(L"Off now", L"مطفي هسا"), {r.r() - 108, r.cy() - 12, 94, 23}, 11.5f, th.dim, CENTER, 600);
            hit(k, r, [this, e](const Ev&) { open(e); }, CLICK, e.off ? T(L"It shows up there when what it belongs to is switched on", L"بيبيّن هناك لما تشغّل الإشي اللي تابع إله") : L"");
        }
    }

    void paint() override {
        const float M = 18;
        Rc r = Rc{0, 0, W(), H()}.in(M);
        shadow(r, 26 * th.radius, M, .10f);
        glass(r, 26 * th.radius, .45f);
        hit(id("drag"), {r.x, r.y, r.w, 54}, [this](const Ev&) { drag(); }, DOWN);
        hit(id("blank"), {r.x, r.y + 54, r.w, r.h - 54}, [this](const Ev&) { focus = nullptr; });
        // sidebar
        fill({r.x + 8, r.y + 8, SW, r.h - 16}, 20 * th.radius, th.fill);
        Rc lg{r.x + 24, r.y + 24, 34, 34};
        fill(lg, 11 * th.radius, th.accent), glyph(0xE945, lg, 19, th.on_accent);
        text(ar ? L"برق" : L"Barq", {r.x + 70, r.y + 20, 130, 26}, 19, th.text, LEFT, 750);
        text(T(L"Settings", L"الإعدادات"), {r.x + 70, r.y + 43, 130, 18}, 12, th.dim);
        const auto ps = pages();
        field(id("find"), {r.x + 20, r.y + 68, SW - 24, 32}, find, T(L"Search", L"ابحث"), 0xE721);
        const bool looks = !find.t.empty();
        float sy = r.y + 108, lines = 0, names = 0;
        for (auto& p : ps) (p.i ? names : lines) += 1;
        float step = std::min(36.f, (r.b() - 16 - sy - lines * 13) / names); // all of them fit, however many there are
        for (auto& p : ps) {
            if (!p.i) { line(r.x + 26, sy + 6, r.x + SW - 12, sy + 6, th.line), sy += 13; continue; }
            Rc c{r.x + 16, sy, SW - 16, step - 2};
            uint64_t k = idw("page", p.k);
            bool on = !looks && page == p.k;
            float o = to(k ^ 9, on ? 1.f : 0.f, 24);
            fill(c, 11 * th.radius, fade(th.fill2, std::max(o, hov(k) * .6f)));
            if (o > .03f) fill({c.x + 3, c.cy() - 8 * o, 3, 16 * o}, 2, th.accent);
            glyph(p.i, {c.x + 10, c.y, 24, c.h}, 15, mix(th.dim, th.accent, o));
            text(p.n, {c.x + 44, c.y, c.w - 50, c.h - 1}, 13.5f, mix(th.dim, th.text, std::max(o, hov(k))), LEFT, on ? 650 : 500);
            hit(k, c, [this, n = wstring(p.k)](const Ev&) { go(n); });
            sy += step;
        }
        // the page
        Rc c{r.x + SW + 32, r.y + 22, r.w - SW - 32 - 30, r.h - 40};
        size_t from = hits.size();
        clip({c.x - 4, r.y + 1, c.w + 12, r.h - 2});
        float at = to(id("scroll"), scroll, 24);
        x = c.x, w = c.w, y = c.y - at;
        if (looks && asked) {
            asked = false;
            if (all.empty()) clip({0, 0, 0, 0}), all = gather(*this, mode_at), unclip(); // as things are at the moment one begins to look
#ifdef BARQ_PROF
            string dump; for (auto& e : all) dump += utf8(e.page + fmt(L"|%d|%d|", e.kind, e.off) + e.title + L"|" + e.other + L"|" + e.near_ + L"|" + e.extra) + "\n";
            write_file(data_dir() + L"\\gather.txt", dump);
#endif
            found = lookup(all, find.t);
        }
        float y0 = y;
        Rc aim{};
        float round_ = 14;
        const bool glows = !goal.empty() && GetTickCount64() < glow;
        if (looks) results(c);
        else {
            if (glows) row_heard = [&, n = 0](int kind, const wstring& t, const wstring&, Rc q) mutable { if (kind != LK_EXTRA && t == goal && n++ == goal_nth) aim = q, round_ = kind == LK_HEAD ? 7.f : kind == LK_BUTTON ? 11.f : 14.f; };
            page_now();
            row_heard = nullptr;
        }
        most = std::max(0.f, y - y0 - c.h + 16);
        if (scroll > most) scroll = most;
        if (glows) {
            touch();
            if (goal_new) goal_new = false, scroll = aim.h > 0 ? std::clamp(aim.cy() - y0 - c.h * .4f, 0.f, most) : 0;
            float left = std::clamp((glow - GetTickCount64()) / 700.f, 0.f, 1.f);
            if (aim.h > 0) stroke(aim.in(-1), round_ * th.radius, fade(th.accent, left), 2.5f), fill(aim.in(-1), round_ * th.radius, fade(th.accent, .10f * left));
        } else goal.clear();
        unclip();
        trim_hits(from, {c.x - 4, r.y + 1, c.w + 12, r.h - 2});
        if (at > 4) fill({r.r() - 48, r.y + 14, 34, 34}, 17, fade(th.tint, .92f)); // the page moves under it
        iconbtn(id("x"), {r.r() - 48, r.y + 14, 34, 34}, 0xE711, [this] { hide(true); }, L"", 12);
        if (most > 0) { // where we are
            float hh = c.h * c.h / (c.h + most);
            fill({r.r() - 12, c.y + (c.h - hh) * (at / std::max(1.f, most)), 4, hh}, 2, th.fill2);
        }
    }
    void go(const wstring& p) { page = p.substr(0, p.find(L':')), page = page == L"tools" ? L"shots" : page == L"glass" ? L"look" : page == L"calm" ? L"screens" : page /* names of before 0.14 */, scroll = 0, bad_date = bad_pic = false, sure = 0, set_to(id("scroll"), 0), starts.clear(), focus = nullptr, find.put(L""), found.clear(), all.clear(), goal.clear(), touch(); if (p == L"day:match") goal = T(L"Football", L"المباريات"), goal_nth = 0, goal_new = true, glow = GetTickCount64() + 2600; if (p.rfind(L"modes:", 0) == 0) { if (p == L"modes:limits") goal = T(L"Time for a program or a game", L"حد وقت لبرنامج أو لعبة"), goal_nth = 0, goal_new = true, glow = GetTickCount64() + 2600; else if (p == L"modes:usage") goal = T(L"Screen time", L"وقت الشاشة"), goal_nth = 0, goal_new = true, glow = GetTickCount64() + 2600; else mode_go(p.substr(6)); } }
};
static Settings* win = nullptr;
void Settings::closed() { dead = true, win = nullptr, thumbs.clear(), wall_files.clear(), junk.clear(), junk_freed = 0, themes_drop(); }
void settings_cities(vector<City> v) { if (win) win->cities = v, win->city.put(L""), win->touch(); }
void settings_touch() { if (win) win->touch(); }
void settings_walls() { wall_files.clear(); if (win) thumbs_make(), win->touch(); }
void settings_open(const wchar_t* page) {
    if (!win) {
        win = new Settings;
        win->start(1000, 760, T(L"Barq settings", L"إعدادات برق"));
    }
    if (*page) win->go(page);
    win->show(true);
    activate(win->h);
}
void settings_language() { if (win) win->rtl = ar, win->touch(); }
Surface* demo_settings(const wchar_t* page, int x, int y) {
    auto* s = new Settings;
    if (!wcscmp(page, L"wall")) thumbs_make();
    s->page = page, s->create(false), s->place(x, y, 1000, 720);
    return s;
}
