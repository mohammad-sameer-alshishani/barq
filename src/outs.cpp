// Headphones that take the sound by themselves when they are connected. The device says so (the notifications
// of the sound code), nothing is asked. One output for one program is left out: that needs one more interface
// Windows does not document and that changes from version to version; its own page for it is one click away.
#include "core.h"

static constexpr UINT_PTR T_OUTS = 222; // Windows chooses by itself first, then it is our turn

namespace { struct Rule { wstring id, name; }; }
static vector<Rule> rules() { // the first one wins
    vector<Rule> v;
    for (auto& e : cfg.list("outs.when", L"", L'|')) if (size_t q = e.find(L'>'); q != wstring::npos && q) v.push_back({e.substr(0, q), e.substr(q + 1)});
    return v;
}
static void keep(const vector<Rule>& v) {
    vector<wstring> o;
    for (auto& r : v) { wstring n = r.name; for (auto& c : n) if (c == L'|') c = L'/'; o.push_back(r.id + L">" + n); }
    cfg.setlist("outs.when", o, L'|');
}
// Who gets the sound when this one came; nothing: it stays where it is.
static wstring choose(const vector<Rule>& r, const wstring& came, const wstring& now, const vector<std::pair<wstring, wstring>>& here) {
    auto rank = [&](const wstring& id) { return std::find_if(r.begin(), r.end(), [&](auto& x) { return x.id == id; }) - r.begin(); };
    if (came == now || rank(came) == (ptrdiff_t)r.size() || rank(now) < rank(came)) return L"";
    return std::any_of(here.begin(), here.end(), [&](auto& o) { return o.first == came; }) ? came : L"";
}
static wstring name_of(const wstring& id) { for (auto& o : sound.outs) if (o.first == id) return o.second; return L""; }
static wstring came;
static void turn_to(const wstring& id) {
#ifdef BARQ_PROF
    write_file(data_dir() + L"\\outs.txt", read_file(data_dir() + L"\\outs.txt") + utf8(id) + "\n"); // for tests: only written down
#else
    set_output(id);
#endif
    note_say({L"", 0xE7F6, T(L"The sound goes here now", L"الصوت صار هون"), name_of(id), {0, 0, 0, 0}, false, [] { settings_open(L"devices"); }}, 3000);
}
void outs_event(const wstring& dev, bool here) {
    if (here) rules_device(name_of(dev));
    if (demo || !cfg.b("outs.on", false)) return;
    if (!here) { if (came == dev) came.clear(); return; } // Windows goes back to the one before by itself
    came = dev;
    SetTimer(host, T_OUTS, 700, [](HWND h, UINT, UINT_PTR i, DWORD) {
        KillTimer(h, i);
        wstring c = std::exchange(came, L"");
        if (!cfg.b("outs.on", false) || c.empty()) return;
        if (wstring to = choose(rules(), c, sound.dev, sound.outs); !to.empty()) turn_to(to);
    });
}
void outs_rows(Surface& u, Rows& s) {
    s.head(T(L"The right headphones by themselves", L"السماعة الصح لحالها"));
    s.sw(T(L"Turn the sound to a device when it is connected", L"حوّل الصوت للجهاز لما ينشبك"), T(L"Only for those in the list; what you choose by hand afterwards stays", L"بس للي بالقائمة، واللي بتختاره بإيدك بعدها بضل"), "outs.on", false);
    if (cfg.b("outs.on", false)) {
        auto v = rules();
        for (size_t i = 0; i < v.size(); ++i) {
            Rc r = s.row(v[i].name, i || v.size() < 2 ? L"" : T(L"Goes before the others", L"إله الأولوية"), 50, 100, 0xE7F6);
            if (i) u.iconbtn(id("outup", i), {r.r() - 82, r.cy() - 16, 32, 32}, 0xE70E, [v, i]() mutable { std::swap(v[i], v[i - 1]), keep(v); }, T(L"More important", L"أهم"), 11);
            u.iconbtn(id("outx", i), {r.r() - 44, r.cy() - 16, 32, 32}, 0xE711, [v, i]() mutable { v.erase(v.begin() + i), keep(v); }, T(L"Remove", L"إزالة"), 11);
        }
        vector<std::pair<wstring, std::function<void()>>> c;
        for (auto& o : sound.outs) if (std::none_of(v.begin(), v.end(), [&](auto& r) { return r.id == o.first; })) c.push_back({o.second, [v, o]() mutable { v.push_back({o.first, o.second}), keep(v); }});
        if (v.empty() && !c.empty()) u.text(T(L"Connect the device, then add it here.", L"اشبك الجهاز، وبعدين ضيفه من هون."), {s.x + 4, s.y, s.w, 22}, 12.5f, th.dim), s.y += 26;
        s.chips(c, 2400);
    }
    u.button(id("outapps"), {s.x, s.y, 290, 38}, 0xE74C, T(L"One output for one program (Windows)", L"مخرج لكل برنامج (من الويندوز)"), [] { run(L"ms-settings:apps-volume"); }), s.y += 46;
}
#ifdef BARQ_PROF
void test_outs(int n) {
    sound.outs = {{L"{desk}", L"Speakers"}, {L"{head}", L"Headphones"}, {L"{tv}", L"TV"}}, sound.dev = L"{desk}";
    outs_event(n == 1 ? L"{head}" : n == 2 ? L"{tv}" : L"{other}", n != 3);
}
#endif

bool selftest_outs() {
    vector<Rule> r = {{L"head", L"H"}, {L"tv", L"TV"}};
    vector<std::pair<wstring, wstring>> all = {{L"desk", L""}, {L"head", L""}, {L"tv", L""}};
    bool ok = choose(r, L"head", L"desk", all) == L"head" && choose(r, L"tv", L"desk", all) == L"tv" && choose(r, L"head", L"tv", all) == L"head";
    ok &= choose(r, L"tv", L"head", all).empty();      // the headphones matter more
    ok &= choose(r, L"usb", L"desk", all).empty() && choose(r, L"head", L"head", all).empty() && choose({}, L"head", L"desk", all).empty();
    return ok && choose(r, L"head", L"desk", {{L"desk", L""}}).empty(); // gone again in the meantime
}
