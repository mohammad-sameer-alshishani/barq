// All settings in one file (.barqbackup), and back out of it. Only what is on the lists below ever goes in or comes out, so neither
// a secret nor something of this one PC can slip through, and a file from somebody else can not switch on anything it should not:
// the phone page, sending of files, the voice, reading of notifications, records and the lock stay as they are. What starts programs
// is listed line by line and stays out until it is allowed. A restore takes its place at the next start, before the settings are
// read; what was there before is kept first, and one click brings it back.
#include "core.h"
#include "lan.h"
#include <commdlg.h>

enum { G_LOOK, G_DESK, G_TOOLS, G_DAY, G_NOTES, G_CARDS, G_BADGES, G_RUNS, G_PRIVATE, GROUPS };
namespace { struct Group { const wchar_t *en, *arb, *sub, *subar; wchar_t icon; const char* keys; }; }
// key and what may stand there. b: 0 or 1; n: a number between two others; w: one plain word or a few with commas; t: a line of text
static const Group groups[GROUPS] = {
    {L"Look, bar, dock and island", L"الشكل والبار والدوك والجزيرة", L"", L"", 0xE790,
     "look.accent w;look.auto b;look.autowin b;look.blur n .1 1;look.glass n 0 1;look.motion b;look.radius n 0 1;look.shadow b;look.song b;look.style w;look.time b;theme.is w;"
     "bar.disk w;bar.h n 26 48;bar.join b;bar.left w;bar.right w;bar.on b;bar.screens w;bar.shape w;bar.titles b;"
     "dock.bin b;dock.folders b;dock.here b;dock.mag n 0 1;dock.mode w;dock.on b;dock.peek b;dock.screens w;dock.size n 28 72;dock.start b;dock.dirlist b;dock.dirnew b;dock.drop b;toss.on b;dock.each b;"
     "island.apps b;island.bounce b;island.copy b;island.date b;island.hijri b;island.hover b;island.lang b;island.look w;island.on b;island.scroll b;island.timer b;island.track b;island.volume b;"
     "isle.row b;isle.names b;isle.smart b;isle.timer b;isle.mins w;isle.level b;isle.level.game b;isle.copy b;isle.copy.what w;isle.copy.secs n 2 12;isle.shot b;isle.shot.what w;isle.two w;isle.two.what w;isle.two.side w;start.early b;"
     "clock.bare b;clock.font w;clock.home b;clock.sec b;general.clock w;general.lang w;general.sunday b;quick.apps b"},
    {L"Desktop: cards, wallpapers, characters", L"سطح المكتب: الكروت والخلفيات والشخصيات", L"", L"", 0xE8B9,
     "cards w;cards.on b;cards.glass n 0 1;note.paper n 0 20;note.size n 12 30;photo.every n 1 1440;photo.mix b;photo.shape w;live.on b;live.bat b;live.depth b;live.fps n 5 60;live.mouse b;wall.fit w;"
     "snow.on b;snow.bat b;snow.much n 1 3;snow.pile b;snow.screen w;snow.what w;snow.wind n -1 1;side.on b;side.order w;side.split n .3 .7;side.waves b;side.clock b;side.pray b;side.song b;side.sky b;side.todo b;side.photo b;side.month b;side.pc b;side.paper b;side.match b;side.back w;season.on b;season.colour b;season.dock b;season.hang b;season.screen w;"
     "pet.on b;pet.climb b;pet.follow b;pet.list w;pet.often w;pet.play b;pet.screen w;pet.size n .5 2;pet.speed n .4 2;pet.talk b;pet.top b;"
     "calm.on b;calm.main b;calm.min n 1 60"},
    {L"Windows and tools", L"النوافذ والأدوات", L"With the places of windows, without their titles", L"مع أماكن النوافذ، بدون عناوينها", 0xE737,
     "zones.on b;zones.gap n 0 30;zones.key w;zones.tall w;zones.tall.own w;zones.wide w;zones.wide.own w;glass.on b;glass.much n .1 1;glass.apps t;keys.modes b;keys.tabs b;keys.tasks b;keys.tools b;"
     "dim.much n .1 .95;gif.fps n 5 30;gif.secs n 3 15;gif.size n 0 4000;gif.mouse b;ink.fade b;ink.look w;ink.secs n 1 20;pick.form w;shot.look w;shot.tool n 0 9;pics.q n 10 100;pics.side n 0 20000;pics.to w;"
     "peekfile.on b;plain.key b;clip.max n 5 100;clip.paste b;shelf.on b;shelf.clear b;board.look w;overlay.on b;overlay.at n 0 9;overlay.back n 0 1;overlay.size n .8 1.8;overlay.items w;"
     "game.on b;game.say b;game.apps t;game.rest b;game.rest.min n 15 300;games.sort n 0 5;games.find b;float.keep b;bat.on b;bat.low n 0 50;disk.watch b;heavy.on b;heavy.cpu n 10 90;heavy.min n 1 30;heavy.mem n 10 90;heavy.every n 0 10;"
     "help.show b;help.always t;again.on b;again.place b;again.not t;tasks.own b;start.files b;start.orders b;start.twist b;start.windows b;tall.on b;tape.on b;boots.on b;boots.say b;pip.on b;pip.game b;pip.awake b;mini.big b;mode.place b;mode.pray b;mode.quick b;rules.say b;wheel.on b;hotkey.on b;hotkey.front b"},
    {L"Your day: prayer, weather, focus", L"يومك: الصلاة والطقس والتركيز", L"With the city you chose", L"مع المدينة اللي اخترتها", 0xE787,
     "pray.on b;pray.adhan n 1 10;pray.before n 0 60;pray.game b;pray.hanafi b;pray.home b;pray.isl b;pray.method w;pray.not w;pray.pause b;pray.show w;iqama.on b;iqama.near n 0 15;adhkar.on b;adhkar.am b;adhkar.pm b;adhkar.am.after n 0 120;adhkar.pm.after n 0 120;"
     "hijri.on b;hijri.shift n -2 2;zikr.min n 1 60;zikr.mode w;zikr.mine t;quran.page n 1 604;quran.pages n 1 40;ramadan.imsak n 0 30;ramadan.isl w;ramadan.mode w;ramadan.say b;ramadan.tarawih n 0 120;"
     "weather.city t;weather.lat n -90 90;weather.lon n -180 180;weather.unit w;city.list t;soon.list t;soon.islam b;occ.say b;occ.show w;morning.on b;morning.hour n 0 14;morning.secs n 15 120;morning.zikr b;"
     "match.teams w;match.leagues w;match.goal b;match.soon b;match.isl b;limit.on b;story.keep b;story.say b;focus.work n 5 90;focus.rest n 1 30;focus.long n 5 60;focus.cycle b;focus.again b;focus.quiet b;eyes.on b;eyes.every n 10 90;eyes.secs n 5 120;remind.on b;remind.sound b;remind.snooze n 1 120;night.on b;night.k n .1 1;night.slow n 5 120;night.game b;night.end w;tone.vol n .05 1"},
    {L"Notes, to-dos, habits, reminders, whiteboard", L"الملاحظات والمهام والعادات والتذكيرات واللوح", L"What you wrote yourself. The file is not encrypted.", L"اللي كتبته إنت. والملف مش مشفّر.", 0xE70B, ""},
    {L"Your own cards and looks", L"كروتك وأشكالك", L"", L"", 0xF246, ""},
    {L"Badges and the growing character", L"الأوسمة والشخصية اللي بتكبر", L"", L"", 0xE734,
     "badge.on b;badge.from n 0 99999999;badge.got t;badge.say b;pet.grow b;pet.grow.from n 0 99999999;pet.grow.level n 0 100;pet.grow.name t;pet.grow.say b;pet.grow.wear b;pet.grow.who w"},
    {L"What starts programs", L"اللي بيشغّل برامج", L"Shortcuts, wheel, rules, dock, island, modes", L"الاختصارات والعجلة والقواعد والدوك والجزيرة والأوضاع", 0xE756, "mode.list w"},
    {L"Private: how you use this PC", L"خاص: كيف بتستخدم الجهاز", L"Screen time, games played, what you open often. Only tick it for yourself.", L"وقت الشاشة، والألعاب اللي لعبتها، وشو بتفتح كثير. علّمها بس إلك.", 0xE72E, ""},
};
vector<Layout> layouts_parse(const wstring& all); // handy.cpp
wstring layouts_write(const vector<Layout>& v);
static const wchar_t* const run_keys[] = {L"hotkey.list", L"wheel.items", L"rules.list", L"dock.pins", L"isle.items", L"isle.call", L"isle.game"};
enum { W_WEB = (int)std::size(run_keys), W_MODE };
constexpr size_t MOST_FILE = 6 << 20, MOST_ALL = 24 << 20, MOST_FILES = 400, MOST_RUNS = 300;

// ================================================================ what may be in it
static bool good_text(const string& b) { return b.empty() || (b.find('\0') == string::npos && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b.data(), (int)b.size(), nullptr, 0) > 0); }
static bool unseen_(wchar_t c) { return c < 32 || c == 127 || (c >= 0x80 && c < 0xa0) || (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069) || c == 0x2028 || c == 0x2029 || c == 0xfeff; }
static bool value_ok(const char* kind, const wstring& v) { // kind: "b", "n 0 1" ...
    if (*kind == 'b') return v == L"0" || v == L"1";
    if (*kind == 'n') {
        float lo = 0, hi = 0, x = 0;
        wchar_t* end = nullptr;
        if (sscanf_s(kind + 1, "%f %f", &lo, &hi) != 2 || v.empty() || v.size() > 20 || v.find_first_not_of(L"0123456789.-+e") != wstring::npos) return false;
        return x = wcstof(v.c_str(), &end), end && !*end && std::isfinite(x) && x >= lo - 1e-4f && x <= hi + 1e-4f;
    }
    if (v.size() > (*kind == 'w' ? 6000u : 4000u)) return false;
    for (wchar_t c : v) if (unseen_(c) || (*kind == 'w' && !(c < 127 && iswalnum(c)) && !wcschr(L"#.,:;_- +|/", c))) return false;
    return *kind == 'w' ? v.find(L"//") == wstring::npos && v.find(L"..") == wstring::npos : true;
}
static const std::map<string, std::pair<int, string>>& table() {
    static std::map<string, std::pair<int, string>> m;
    if (m.empty()) for (int g = 0; g < GROUPS; ++g) for (string s = groups[g].keys; !s.empty();) {
        size_t e = s.find(';'), sp = s.find(' ');
        string one = s.substr(0, e);
        m[one.substr(0, sp)] = {g, one.substr(sp + 1)};
        s = e == string::npos ? "" : s.substr(e + 1);
    }
    return m;
}
static int key_group(const string& k, const wstring& v) { // of a setting that is allowed with this value; -1: it is not
    if (auto i = table().find(k); i != table().end()) return value_ok(i->second.second.c_str(), v) ? i->second.first : -1;
    if (k.size() > 120) return -1;
    if (k.rfind("live.at.", 0) == 0) { for (char c : k) if (!isalnum((uint8_t)c) && !strchr(".&_#{}-", c)) return -1; return v.size() < 40 && value_ok("w", v) && v.find(L':') == wstring::npos ? G_DESK : -1; }
    if (k.rfind("mode.", 0) == 0) { // mode.own1.vol
        size_t d = k.find('.', 5);
        if (d == string::npos || d == 5) return -1;
        for (size_t i = 5; i < d; ++i) if (!isalnum((uint8_t)k[i])) return -1;
        string w = k.substr(d + 1);
        return (w == "name" && value_ok("t", v) && v.size() < 80) || (w == "icon" && value_ok("n 0 11", v)) || (w == "vol" && (v.empty() || v == L"-" || value_ok("n 0 100", v))) || (w == "hush" && value_ok("b", v)) || (w == "wall" && v.size() < 40 && v.find(L':') == wstring::npos && value_ok("w", v)) ? G_RUNS : -1;
    }
    return -1;
}
static int file_group(const wstring& n) { // -1: no such file
    static const std::pair<const wchar_t*, int> known[] = {{L"todo.txt", G_NOTES}, {L"habits.txt", G_NOTES}, {L"reminders.txt", G_NOTES}, {L"board.txt", G_NOTES}, {L"windows.txt", G_TOOLS}, {L"deeds.txt", G_BADGES}, {L"modes.txt", G_RUNS},
        {L"usage.txt", G_PRIVATE}, {L"played.txt", G_PRIVATE}, {L"days.txt", G_PRIVATE}, {L"often.txt", G_PRIVATE}, {L"used.txt", G_PRIVATE}, {L"games.txt", G_PRIVATE}};
    for (auto& [k, g] : known) if (n == k) return g;
    auto number = [&](const wchar_t* a, const wchar_t* b) {
        size_t x = wcslen(a), y = wcslen(b);
        if (n.size() <= x + y || n.size() > x + y + 5 || n.compare(0, x, a) || n.compare(n.size() - y, y, b)) return false;
        for (size_t i = x; i < n.size() - y; ++i) if (n[i] < L'0' || n[i] > L'9') return false;
        return true;
    };
    return number(L"note-", L".txt") ? G_NOTES : number(L"cards\\", L".barqcard") || number(L"themes\\", L".barqtheme") ? G_CARDS : -1;
}

// ================================================================ the file itself
// "barq-backup 1", "made ...", "version ...", a line for each file: "file <name> <size> <sha256>", "gone <name>" (only in our own copy
// of what was before), "end <sha256 of all lines before>", and then the files, one after the other.
static string hex(const string& s) { string o; for (uint8_t c : s) { char b[3]; sprintf_s(b, "%02x", c); o += b; } return o; }
namespace {
struct Pack { wstring made, version; vector<std::pair<wstring, string>> files; vector<wstring> gone; };
struct Item { int where = 0; wstring mode, line, words; bool had = false, on = false; Seen seen; }; // something that starts programs; where: one of run_keys, W_WEB: start.web, W_MODE: of a mode
struct Found { Pack p; std::map<string, wstring> ini; vector<Item> runs; int left = 0, count[GROUPS]{}, change[GROUPS]{}; bool on[GROUPS]{}; }; // left: what was not taken
}
static string pack(const Pack& p) {
    string h = "barq-backup 1\nmade " + utf8(p.made) + "\nversion " + utf8(p.version) + "\n", body;
    for (auto& [n, b] : p.files) h += "file " + utf8(n) + " " + std::to_string(b.size()) + " " + hex(sha256(b)) + "\n", body += b;
    for (auto& n : p.gone) h += "gone " + utf8(n) + "\n";
    return h + "end " + hex(sha256(h)) + "\n" + body;
}
static bool unpack(const string& s, Pack& p, bool ours) { // ours: written by this Barq for itself, may say that a file was not there
    p = {};
    if (s.size() > MOST_ALL || s.rfind("barq-backup 1\n", 0)) return false;
    size_t a = 14;
    vector<std::pair<size_t, string>> want;
    size_t all = 0;
    for (int lines = 0;; ++lines) {
        size_t b = s.find('\n', a);
        if (b == string::npos || b - a > 400 || lines > (int)MOST_FILES + 10) return false;
        string l = s.substr(a, b - a);
        if (l.rfind("end ", 0) == 0) { if (l.substr(4) != hex(sha256(s.substr(0, a)))) return false; a = b + 1; break; }
        a = b + 1;
        if (!good_text(l)) return false;
        if (l.rfind("made ", 0) == 0) { p.made = wide(l.substr(5)).substr(0, 40); if (p.made.find_first_not_of(L"0123456789-: ") != wstring::npos) return false; }
        else if (l.rfind("version ", 0) == 0) { p.version = wide(l.substr(8)).substr(0, 20); if (p.version.find_first_not_of(L"0123456789.") != wstring::npos) return false; }
        else if (l.rfind("file ", 0) == 0 || (ours && l.rfind("gone ", 0) == 0)) {
            auto f = split(wide(l), L' ');
            bool gone = f[0] == L"gone";
            if (f.size() != (gone ? 2u : 4u) || (f[1] != L"barq.ini" && file_group(f[1]) < 0)) return false; // no other names, and so no paths
            if (std::any_of(p.files.begin(), p.files.end(), [&](auto& x) { return x.first == f[1]; }) || std::find(p.gone.begin(), p.gone.end(), f[1]) != p.gone.end()) return false;
            if (gone) { p.gone.push_back(f[1]); continue; }
            if (f[2].size() > 9 || f[2].find_first_not_of(L"0123456789") != wstring::npos || f[3].size() != 64) return false;
            size_t n = (size_t)_wtoi(f[2].c_str());
            if (n > MOST_FILE || (all += n) > MOST_ALL || p.files.size() >= MOST_FILES) return false;
            p.files.push_back({f[1], ""}), want.push_back({n, utf8(f[3])});
        } else return false;
    }
    if (s.size() - a != all) return false;
    for (size_t i = 0; i < want.size(); ++i) {
        p.files[i].second = s.substr(a, want[i].first), a += want[i].first;
        if (hex(sha256(p.files[i].second)) != want[i].second) return false;
    }
    return true;
}
static std::map<string, wstring> ini_read(const string& s) {
    std::map<string, wstring> m;
    for (size_t a = 0; a < s.size();) {
        size_t b = std::min(s.find('\n', a), s.size());
        string l = s.substr(a, b - a);
        while (!l.empty() && l.back() == '\r') l.pop_back();
        if (size_t e = l.find('='); e != string::npos && e && l[0] != '#') m[l.substr(0, e)] = wide(l.substr(e + 1));
        a = b + 1;
    }
    return m;
}
static string ini_text(const std::map<string, wstring>& m) { string o; for (auto& [k, v] : m) o += k + "=" + utf8(v) + "\r\n"; return o; }

// ================================================================ what starts programs, one by one
static const wchar_t* where_name(int w) {
    switch (w) { case 0: return T(L"Shortcut", L"اختصار"); case 1: return T(L"Wheel", L"العجلة"); case 2: return T(L"Rule", L"قاعدة"); case 3: return T(L"Dock", L"الدوك"); case 4: case 5: case 6: return T(L"Island", L"الجزيرة"); case W_WEB: return T(L"Web search", L"البحث بالنت"); default: return T(L"Mode", L"وضع"); }
}
static wstring clear_(const wstring& s) { wstring o; for (wchar_t c : s) if (c == 1) o += L'|'; else if (unseen_(c) || (c >= 0x200b && c <= 0x200f)) o += fmt(L"[U+%04X]", c); else o += c; return o; }
static wstring run_words(int where, const wstring& l) { // "Notes >C:\\x.exe >key >arguments": what is started stands first and whole
    wstring o;
    auto f = split(l, L'>');
    if (where == 0 && !f.empty()) f[0] = combo_text(combo_read(trim(f[0]))), std::erase(f[0], L'\u200E');
    if (where == 2 && f.size() > 1) f.erase(f.begin()); // on or off
    for (auto& x : f) if (auto t = trim(x); !t.empty()) o += (o.empty() ? L"" : L"  \u203a  ") + t;
    return clear_(o);
}
static std::map<wstring, vector<Seen>> modes_of(const string& s) {
    std::map<wstring, vector<Seen>> o;
    wstring id;
    string part;
    auto close = [&] { if (!id.empty()) o[id] = seen_read(part); part.clear(); };
    for (size_t a = 0; a < s.size();) {
        size_t b = std::min(s.find('\n', a), s.size());
        string l = s.substr(a, b - a);
        if (l.rfind("M\t", 0) == 0) close(), id = trim(wide(l.substr(2))); else part += l + "\n";
        a = b + 1;
    }
    close();
    return o;
}
static vector<Item> runs_of(const std::map<string, wstring>& ini, const string& modes) {
    vector<Item> v;
    for (int k = 0; k < W_WEB; ++k) if (auto i = ini.find(utf8(run_keys[k])); i != ini.end()) for (auto& l : split(i->second, L'|')) if (l.find(L'>') != wstring::npos && l.size() < 4000) v.push_back({k, L"", l, run_words(k, l)});
    if (auto i = ini.find("start.web"); i != ini.end() && !i->second.empty() && i->second.size() < 1000) v.push_back({W_WEB, L"", i->second, clear_(i->second)});
    for (auto& [id, list] : modes_of(modes)) {
        if (id.empty() || id.size() > 20 || !std::all_of(id.begin(), id.end(), [](wchar_t c) { return c < 127 && iswalnum(c); })) continue;
        for (auto& s : list) v.push_back({W_MODE, id, s.app.target + L"\t" + s.app.args, clear_(id + L":  " + s.app.name + L"  \u203a  " + s.app.target + (s.app.args.empty() ? L"" : L"  \u203a  " + s.app.args)), false, false, s});
    }
    return v;
}
static bool same_run(const Item& a, const Item& b) { return a.where == b.where && a.mode == b.mode && a.line == b.line; }

// ================================================================ making one
static wstring now_text() { SYSTEMTIME t; GetLocalTime(&t); return fmt(L"%04d-%02d-%02d %02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute); }
static vector<wstring> names_in(const wstring& dir) { // those of the data folder that are on the list
    vector<wstring> v;
    for (auto* pat : {L"*.txt", L"cards\\*.barqcard", L"themes\\*.barqtheme"}) {
        WIN32_FIND_DATAW d;
        wstring sub = wcschr(pat, L'\\') ? wstring(pat, wcschr(pat, L'\\') + 1) : L"";
        HANDLE h = FindFirstFileW((dir + L"\\" + pat).c_str(), &d);
        if (h == INVALID_HANDLE_VALUE) continue;
        do if (wstring n = sub + d.cFileName; file_group(n) >= 0 && !d.nFileSizeHigh && d.nFileSizeLow <= MOST_FILE && d.nFileSizeLow) v.push_back(n); while (v.size() < MOST_FILES - 2 && FindNextFileW(h, &d));
        FindClose(h);
    }
    return v;
}
static Pack collect(const wstring& dir, const std::map<string, wstring>& now, const bool (&on)[GROUPS]) {
    Pack p;
    p.made = now_text(), p.version = BARQ_VERSION;
    std::map<string, wstring> ini;
    for (auto& [k, v] : now) if (int g = key_group(k, v); g >= 0 && on[g]) ini[k] = v;
    if (on[G_RUNS]) { for (auto* k : run_keys) if (auto i = now.find(utf8(k)); i != now.end()) ini[i->first] = i->second; if (auto i = now.find("start.web"); i != now.end()) ini[i->first] = i->second; }
    p.files.push_back({L"barq.ini", ini_text(ini)});
    for (auto& n : names_in(dir)) if (on[file_group(n)]) {
        string b = read_file(dir + L"\\" + n);
        if (n == L"windows.txt") { auto l = layouts_parse(wide(b)); for (auto& x : l) for (auto& q : x.v) q.title = L"-"; b = utf8(layouts_write(l)); }
        if (!b.empty() && good_text(b)) p.files.push_back({n, b});
    }
    return p;
}

// ================================================================ reading one, and what of it is taken
static const string* file_of(const Pack& p, const wchar_t* n) { for (auto& f : p.files) if (f.first == n) return &f.second; return nullptr; }
static bool open_(const string& s, const wstring& dir, const std::map<string, wstring>& now, Found& f) {
    f = {};
    if (!unpack(s, f.p, false)) return false;
    std::map<string, wstring> raw;
    if (auto* b = file_of(f.p, L"barq.ini")) { if (!good_text(*b)) return false; raw = ini_read(*b); }
    auto* modes = file_of(f.p, L"modes.txt");
    f.runs = runs_of(raw, modes ? *modes : "");
    if (f.runs.size() > MOST_RUNS) f.left += (int)(f.runs.size() - MOST_RUNS), f.runs.resize(MOST_RUNS);
    auto have = runs_of(now, read_file(dir + L"\\modes.txt"));
    for (auto& r : f.runs) r.had = r.on = std::any_of(have.begin(), have.end(), [&](auto& h) { return same_run(h, r); }), ++f.count[G_RUNS], f.change[G_RUNS] += !r.had;
    for (auto& [k, v] : raw) {
        if (k == "start.web" || std::any_of(std::begin(run_keys), std::end(run_keys), [&](auto* x) { return utf8(x) == k; })) continue;
        int g = key_group(k, v);
        if (g < 0) { ++f.left; continue; }
        auto i = now.find(k);
        f.ini[k] = v, ++f.count[g], f.change[g] += i == now.end() || i->second != v;
    }
    std::erase_if(f.p.files, [&](auto& x) {
        if (x.first == L"barq.ini" || x.first == L"modes.txt") return true;
        if (!good_text(x.second)) return ++f.left, true;
        if (x.first == L"windows.txt") x.second = utf8(layouts_write(layouts_parse(wide(x.second))));
        int g = file_group(x.first);
        return ++f.count[g], f.change[g] += read_file(dir + L"\\" + x.first) != x.second, false;
    });
    for (int g = 0; g < GROUPS; ++g) f.on[g] = f.count[g] && g != G_PRIVATE;
    return true;
}
static wstring joined(const wstring& now, const vector<Item>& runs, int where) { // what is there stays, what was allowed is added
    auto v = split(now, L'|');
    bool any = false;
    for (auto& r : runs) if (r.where == where && r.on && std::find(v.begin(), v.end(), r.line) == v.end()) v.push_back(r.line), any = true;
    if (!any) return now;
    wstring o;
    for (auto& l : v) o += (o.empty() ? L"" : L"|") + l;
    return o;
}
static Pack chosen(const Found& f, const wstring& dir, const std::map<string, wstring>& now) { // only what really changes
    Pack p;
    p.made = f.p.made, p.version = f.p.version;
    std::map<string, wstring> ini;
    for (auto& [k, v] : f.ini) if (int g = key_group(k, v); g >= 0 && f.on[g]) if (auto i = now.find(k); i == now.end() || i->second != v) ini[k] = v;
    if (f.on[G_RUNS]) {
        for (int w = 0; w < W_WEB; ++w) {
            auto i = now.find(utf8(run_keys[w]));
            wstring was = i == now.end() ? L"" : i->second, n = joined(was, f.runs, w);
            if (n != was) ini[utf8(run_keys[w])] = n;
        }
        for (auto& r : f.runs) if (r.where == W_WEB && r.on && !r.had) ini["start.web"] = r.line;
        string old = read_file(dir + L"\\modes.txt"), o;
        auto m = modes_of(old);
        bool any = false;
        for (auto& r : f.runs) if (r.where == W_MODE && r.on && !r.had) m[r.mode].push_back(r.seen), any = true;
        if (any) { for (auto& [id, v] : m) if (!v.empty()) o += "M\t" + utf8(id) + "\n" + seen_text(v); p.files.push_back({L"modes.txt", o}); }
    }
    for (auto& [n, b] : f.p.files) if (f.on[file_group(n)] && read_file(dir + L"\\" + n) != b) p.files.push_back({n, b});
    if (!ini.empty()) p.files.insert(p.files.begin(), {L"barq.ini", ini_text(ini)});
    return p;
}

// ================================================================ taking its place, before the settings are read
// restore\next.arc waits for the next start; going.arc: it was being done when something came in between; before.arc: how it was.
static wstring rdir(const wstring& dir, const wchar_t* n = L"") { return dir + L"\\restore" + (*n ? wstring(L"\\") + n : L""); }
static Pack state_for(const Pack& p, const wstring& dir) { // the same things as they are now
    Pack o;
    o.made = now_text(), o.version = BARQ_VERSION;
    auto now = ini_read(read_file(dir + L"\\barq.ini"));
    for (auto& f : p.files) {
        if (f.first == L"barq.ini") { string t; for (auto& [k, v] : ini_read(f.second)) { string key = k[0] == '!' ? k.substr(1) : k; auto i = now.find(key); t += i == now.end() ? "!" + key + "=\r\n" : key + "=" + utf8(i->second) + "\r\n"; } o.files.push_back({f.first, t}); continue; }
        if (PathFileExistsW((dir + L"\\" + f.first).c_str())) o.files.push_back({f.first, read_file(dir + L"\\" + f.first)}); else o.gone.push_back(f.first);
    }
    for (auto& n : p.gone) if (PathFileExistsW((dir + L"\\" + n).c_str())) o.files.push_back({n, read_file(dir + L"\\" + n)}); else o.gone.push_back(n);
    return o;
}
static bool put_(const Pack& p, const wstring& dir) {
    bool ok = true;
    for (auto& [n, b] : p.files) {
        if (n == L"barq.ini") {
            auto now = ini_read(read_file(dir + L"\\barq.ini"));
            for (auto& [k, v] : ini_read(b)) if (k[0] == '!') now.erase(k.substr(1)); else now[k] = v;
            ok &= write_file(dir + L"\\barq.ini", "# Barq settings. Delete a line to get its default back.\r\n" + ini_text(now));
            continue;
        }
        if (size_t s = n.find(L'\\'); s != wstring::npos) CreateDirectoryW((dir + L"\\" + n.substr(0, s)).c_str(), nullptr);
        ok &= write_file(dir + L"\\" + n, b);
    }
    for (auto& n : p.gone) DeleteFileW((dir + L"\\" + n).c_str());
    return ok;
}
static int start_in(const wstring& dir) { // 1: something was restored, -1: it could not be
    wstring next = rdir(dir, L"next.arc"), going = rdir(dir, L"going.arc"), before = rdir(dir, L"before.arc");
    Pack p;
    if (!PathFileExistsW(going.c_str())) {
        if (!PathFileExistsW(next.c_str())) return 0;
        if (!unpack(read_file(next), p, true)) { DeleteFileW(next.c_str()); return -1; }
        if (!write_file(before, pack(state_for(p, dir)))) { DeleteFileW(next.c_str()); return -1; } // without a way back nothing is touched
        if (!MoveFileExW(next.c_str(), going.c_str(), MOVEFILE_REPLACE_EXISTING)) return -1;
    } else if (!unpack(read_file(going), p, true)) { DeleteFileW(going.c_str()); return -1; }
    bool ok = put_(p, dir);
    DeleteFileW(going.c_str());
    return ok ? 1 : -1;
}
static int done_ = 0;
bool arc_start(const wstring& after) {
    if (DWORD id = (DWORD)_wtoi(after.c_str())) if (HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, id)) WaitForSingleObject(h, 15000), CloseHandle(h);
    if (FindWindowW(L"BarqHost", nullptr)) return false; // the one that runs would write its own settings over it
    return done_ = start_in(data_dir()), done_ != 0;
}
static void again() { // quits, and starts anew
    int n = 0;
    PWSTR* v = CommandLineToArgvW(GetCommandLineW(), &n);
    wstring c = L"\"" + exe_path() + L"\"";
    for (int i = 1; i < n; ++i) {
        wstring a = v[i];
        if (a == L"--after" || a == L"--settings" || a == L"--open") { ++i; continue; }
        c += a.find(L' ') != wstring::npos ? L" \"" + a + L"\"" : L" " + a;
    }
    LocalFree(v);
    c += fmt(L" --after %u", GetCurrentProcessId());
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(exe_path().c_str(), c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return;
    CloseHandle(pi.hThread), CloseHandle(pi.hProcess);
    PostMessageW(host, WM_CLOSE, 0, 0);
}
static bool stage(const Pack& p) { CreateDirectoryW(rdir(data_dir()).c_str(), nullptr); return write_file(rdir(data_dir(), L"next.arc"), pack(p)); }
static bool back_there() { return PathFileExistsW(rdir(data_dir(), L"before.arc").c_str()) != 0; }
static bool go_back() { Pack p; return unpack(read_file(rdir(data_dir(), L"before.arc")), p, true) && stage(p); }

// ================================================================ every week
static wstring bdir() { return data_dir() + L"\\backups"; }
static vector<wstring> weekly() { // the newest first
    vector<wstring> v;
    WIN32_FIND_DATAW d;
    HANDLE h = FindFirstFileW((bdir() + L"\\barq-????-??-??.barqbackup").c_str(), &d);
    if (h == INVALID_HANDLE_VALUE) return v;
    do v.push_back(d.cFileName); while (FindNextFileW(h, &d));
    FindClose(h);
    std::sort(v.rbegin(), v.rend());
    return v;
}
static int days_since(const wstring& n, const SYSTEMTIME& now) {
    SYSTEMTIME t{(WORD)_wtoi(n.substr(5, 4).c_str()), (WORD)_wtoi(n.substr(10, 2).c_str()), 0, (WORD)_wtoi(n.substr(13, 2).c_str())}, b = now;
    b.wHour = b.wMinute = b.wSecond = b.wMilliseconds = 0;
    FILETIME x, y;
    if (!SystemTimeToFileTime(&t, &x) || !SystemTimeToFileTime(&b, &y)) return 999;
    return (int)(((long long)((ULONGLONG)y.dwHighDateTime << 32 | y.dwLowDateTime) - (long long)((ULONGLONG)x.dwHighDateTime << 32 | x.dwLowDateTime)) / 864000000000ll);
}
static void week_copy() {
    if (cfg.dirty) cfg.save();
    SYSTEMTIME t = today();
    bg([now = cfg.v, dir = data_dir(), to = bdir(), n = fmt(L"\\barq-%04d-%02d-%02d.barqbackup", t.wYear, t.wMonth, t.wDay)] {
        bool on[GROUPS];
        for (int g = 0; g < GROUPS; ++g) on[g] = g != G_PRIVATE;
        CreateDirectoryW(to.c_str(), nullptr);
        if (write_file(to + n, pack(collect(dir, now, on)))) { auto v = weekly(); for (size_t i = 4; i < v.size(); ++i) DeleteFileW((to + L"\\" + v[i]).c_str()); }
        ui([] { settings_touch(), touch_all(); });
    });
}
void arc_tick() {
    static ULONGLONG next = GetTickCount64() + 90000;
    if (done_) {
        bool ok = done_ > 0;
        done_ = 0;
        note_say({L"", 0xE777, ok ? T(L"The settings are restored", L"رجعت الإعدادات") : T(L"The restore did not work", L"ما زبط الاسترجاع"), ok ? T(L"The way back is in the settings, About Barq", L"وطريق الرجعة بالإعدادات، صفحة عن برق") : T(L"Nothing is lost: how it was is kept in the settings folder", L"ما راح إشي: اللي كان محفوظ بمجلد الإعدادات"), {0, 0, 0, 0}, true}, 9000);
    }
    if (demo || GetTickCount64() < next) return;
    next = GetTickCount64() + 3600000;
    if (!cfg.b("backup.auto", false) || play.on) return;
    auto v = weekly();
    if (v.empty() || days_since(v[0], today()) >= 7 || days_since(v[0], today()) < 0) week_copy();
}

// ================================================================ the window
namespace {
struct ArcWin : WinFrame {
    bool on[GROUPS]{}, reading = false, bad = false, sure = false;
    Found f;
    wstring name, word;
    ArcWin() : WinFrame(0xE777, T(L"Backup of all settings", L"نسخة احتياط للإعدادات")) { for (int g = 0; g < GROUPS; ++g) on[g] = g != G_PRIVATE; }
    void closed() override;
    bool key(WPARAM k) override { if (k == VK_ESCAPE && reading) return reading = false, scroll = 0, touch(), true; return WinFrame::key(k); }
    void open(const wstring& file) {
        WIN32_FILE_ATTRIBUTE_DATA a{};
        bool small_ = GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &a) && !a.nFileSizeHigh && a.nFileSizeLow <= MOST_ALL;
        bad = !small_ || !open_(read_file(file), data_dir(), cfg.v, f), reading = !bad, name = shelf_name(file), scroll = 0, sure = false;
        word = bad ? T(L"This is no backup of Barq, or it is damaged. Nothing was changed.", L"هاد مش ملف نسخة من برق، أو إنه خربان. وما تغيّر إشي.") : L"";
        touch();
    }
    void ask() {
        wchar_t p[MAX_PATH * 2]{};
        OPENFILENAMEW o{sizeof o, h};
        o.lpstrFilter = L"Barq (*.barqbackup)\0*.barqbackup\0", o.lpstrFile = p, o.nMaxFile = _countof(p), o.Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&o)) open(p);
    }
    void save(const wstring& to) { bool ok = write_file(to, pack(collect(data_dir(), cfg.v, on))); word = ok ? T(L"Saved: ", L"انحفظت: ") + shelf_name(to) : wstring(T(L"That folder can not be written to", L"ما قدرت أحفظ بهالمجلد")), touch(); }
    void keep() {
        wchar_t p[MAX_PATH * 2]{};
        SYSTEMTIME t = today();
        wcscpy_s(p, fmt(L"Barq %04d-%02d-%02d", t.wYear, t.wMonth, t.wDay).c_str());
        OPENFILENAMEW o{sizeof o, h};
        o.lpstrFilter = L"Barq (*.barqbackup)\0*.barqbackup\0", o.lpstrFile = p, o.nMaxFile = _countof(p), o.lpstrDefExt = L"barqbackup", o.Flags = OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR | OFN_PATHMUSTEXIST;
        notes_save();
        if (GetSaveFileNameW(&o)) save(p);
    }
    void go() {
        notes_save();
        if (cfg.dirty) cfg.save();
        Pack p = chosen(f, data_dir(), cfg.v);
        if (p.files.empty()) { word = T(L"All of this is already so. Nothing to do.", L"كله أصلاً هيك. ما في إشي ينعمل."); return; }
        if (stage(p)) again(); else word = T(L"The settings folder can not be written to", L"ما قدرت أكتب بمجلد الإعدادات");
    }
    void group(float& y, Rc r, int g, bool& v, const wstring& sub) {
        Rc q{r.x, y, r.w, 50};
        bool warn = g == G_PRIVATE;
        fill(q, 13 * th.radius, th.fill), glyph(groups[g].icon, {q.x + 12, q.y, 24, q.h}, 15, warn ? rgb(0xff9f43) : th.accent);
        text(T(groups[g].en, groups[g].arb), {q.x + 48, sub.empty() ? q.y : q.y + 6, q.w - 120, sub.empty() ? q.h - 1 : 20}, 13.5f, th.text, LEFT, 600);
        if (!sub.empty()) text(sub, {q.x + 48, q.y + 26, q.w - 120, 18}, 12, th.dim);
        toggle(id("arcg", g), {q.r() - 58, q.cy() - 12, 44, 24}, v, [&v, this](bool x) { v = x, sure = false; }), y += 55;
    }
    void paint() override {
        Rc r = frame_();
        size_t from = hits.size();
        float foot = reading ? 54.f : 150.f;
        Rc list{r.x, r.y + 44, r.w, r.h - 44 - foot};
        text(word.empty() ? reading ? fmt(T(L"%s  ·  made %s with Barq %s", L"%s  ·  انعملت %s ببرق %s"), name.c_str(), (L"\u200E" + f.p.made + L"\u200E").c_str(), f.p.version.c_str()) : wstring(T(L"One file with everything you arranged. Passwords, paired phones and PCs, the PIN and the clipboard are never in it.", L"ملف واحد فيه كل إشي رتّبته. كلمات السر والموبايلات والأجهزة المربوطة والـ PIN والحافظة ما بيدخلوا فيه أبداً.")) : word,
             {r.x + 2, r.y - 4, r.w - 4, 42}, 12.5f, word.empty() ? th.dim : bad ? rgb(0xff9f43) : th.accent, LEFT, word.empty() ? 400 : 600, TF_WRAP);
        clip(list);
        float y = list.y - to(id("scroll"), scroll, 24), y0 = y;
        if (!reading) for (int g = 0; g < GROUPS; ++g) group(y, r, g, on[g], T(groups[g].sub, groups[g].subar));
        else {
            for (int g = 0; g < GROUPS; ++g) if (f.count[g] && g != G_RUNS) group(y, r, g, f.on[g], f.change[g] ? fmt(T(L"Different from now: %d of %d. These are replaced.", L"مختلف عن هسا: %d من %d. هدول بيتبدّلوا."), f.change[g], f.count[g]) : wstring(T(L"The same as now", L"زي اللي عندك هسا")));
            if (f.count[G_RUNS]) {
                group(y, r, G_RUNS, f.on[G_RUNS], T(L"Nothing of it is taken unless you allow it here, one by one", L"ما بيدخل منها إشي إلا اللي بتسمح فيه هون، وحدة وحدة"));
                if (f.on[G_RUNS]) for (size_t i = 0; i < f.runs.size(); ++i) {
                    auto& x = f.runs[i];
                    float th_ = tw(x.words, 12, 400), wi = r.w - 200, h_ = 26 + 17.f * std::ceil(std::max(1.f, th_ * 1.12f / wi));
                    Rc q{r.x + 16, y, r.w - 16, h_};
                    y += h_ + 5;
                    if (q.b() < list.y || q.y > list.b()) continue;
                    fill(q, 11 * th.radius, fade(th.fill, .7f));
                    text(where_name(x.where), {q.x + 14, q.y, 90, q.h}, 12, x.had ? th.dim : rgb(0xff9f43), LEFT, 600);
                    text(L"\u200E" + x.words + L"\u200E", {q.x + 104, q.y + 6, wi, q.h - 12}, 12, th.text, LEFT, 400, TF_WRAP);
                    if (x.had) glyph(0xE73E, {q.r() - 44, q.y, 24, q.h}, 13, th.dim);
                    else toggle(id("arcr", (int)i), {q.r() - 58, q.cy() - 12, 44, 24}, x.on, [this, i](bool v) { f.runs[i].on = v, sure = false; });
                }
            }
            y += 4;
            auto line = [&](const wstring& s) { text(s, {r.x + 4, y, r.w - 8, 36}, 12.5f, th.dim, LEFT, 400, TF_WRAP), y += 40; };
            line(T(L"Your own cards ask again before their buttons do anything. The phone page, sending files, voice, notifications, records and the lock stay as they are now.", L"كروتك بترجع تسأل قبل ما أزرارها تعمل إشي. صفحة الموبايل وإرسال الملفات والصوت والإشعارات والسجلات والقفل بيضلوا زي ما هم هسا."));
            if (f.left) line(fmt(T(L"Left out, because it is not known here or not allowed: %d", L"ما رح ينأخذ لأنه مش معروف هون أو ممنوع: %d"), f.left));
        }
        unclip(), trim_hits(from, list);
        most = std::max(0.f, y - y0 - 5 - list.h), scroll = std::min(scroll, most), bar_(list, scroll);
        float b = r.b() - 42;
        if (reading) {
            button(id("arcno"), {r.x, b, 130, 40}, 0, T(L"Back", L"رجوع"), [this] { reading = false, word.clear(), scroll = 0; });
            button(id("arcgo"), {r.x + 138, b, r.w - 138, 40}, 0xE777, sure ? T(L"Yes: restore, and start Barq again", L"آه: رجّعها، وشغّل برق من جديد") : T(L"Restore what is ticked", L"رجّع المعلّم"), [this] { if (!sure) sure = true; else go(); }, true);
            return;
        }
        float w2 = (r.w - 8) / 2, a = r.b() - 138;
        button(id("arcsave"), {r.x, a, w2, 40}, 0xE74E, T(L"Save a backup...", L"احفظ نسخة..."), [this] { keep(); }, true);
        button(id("arcopen"), {r.x + w2 + 8, a, w2, 40}, 0xE838, T(L"Restore from a file...", L"رجّع من ملف..."), [this] { ask(); });
        a += 48;
        text(T(L"A copy every week, the last four are kept", L"نسخة كل أسبوع، وبيضل آخر أربع"), {r.x + 4, a, r.w - 160, 36}, 13, th.text);
        toggle(id("arcweek"), {r.r() - 58, a + 6, 44, 24}, cfg.b("backup.auto", false), [](bool v) { cfg.set("backup.auto", v); if (v) week_copy(); });
        auto v = weekly();
        if (!v.empty()) button(id("arcw"), {r.r() - 190, a, 124, 36}, 0, fmt(T(L"Kept: %d", L"محفوظ: %d"), (int)v.size()), [this, v] {
            POINT p;
            GetCursorPos(&p);
            vector<std::pair<int, wstring>> m;
            for (size_t i = 0; i < v.size(); ++i) m.push_back({(int)i + 1, L"\u200E" + v[i].substr(5, 10)});
            if (int c = popup(h, p, m)) open(bdir() + L"\\" + v[c - 1]);
        });
        if (back_there()) button(id("arcback"), {r.x, b, r.w, 40}, 0xE7A7, sure ? T(L"Yes: as it was before, and start Barq again", L"آه: رجّع اللي كان، وشغّل برق من جديد") : T(L"Back to how it was before the last restore", L"رجّع كل إشي زي ما كان قبل آخر استرجاع"), [this] { if (!sure) { sure = true; return; } notes_save(); if (cfg.dirty) cfg.save(); if (go_back()) again(); });
        else text(T(L"Not in it: pictures, sounds, and folders of this PC.", L"مش جواها: الصور والأصوات ومجلدات هالجهاز."), {r.x + 4, b, r.w, 40}, 12.5f, th.dim);
    }
};
}
static ArcWin* win = nullptr;
void ArcWin::closed() { dead = true; if (win == this) win = nullptr; }
void arc_open(const wstring& file) {
    bool fresh = !win;
    if (fresh) win = new ArcWin, win->start(600, 720, T(L"Backup of all settings", L"نسخة احتياط للإعدادات"));
    if (!file.empty()) win->open(file);
    if (fresh) win->show(true);
    win->touch(), activate(win->h);
}
void arc_rows(Surface& u, Rows& s) {
    s.head(T(L"Backup", L"نسخة احتياط"));
    Rc r = s.row(T(L"All settings in one file", L"كل الإعدادات بملف واحد"), back_there() ? T(L"How it was before the last restore is still kept", L"واللي كان قبل آخر استرجاع لسا محفوظ") : T(L"To keep, or for a new PC. You choose what goes in.", L"للاحتياط أو لجهاز جديد. وإنت بتختار شو بيدخل."), 58, 150, 0xE777);
    u.button(id("arcrow"), {r.r() - 126, r.cy() - 18, 114, 36}, 0, T(L"Open", L"افتح"), [] { arc_open(); }, true);
}

// ================================================================ checks
bool selftest_arc() {
    bool ok = true;
    auto want = [&](bool b, [[maybe_unused]] const char* what) {
        ok &= b;
#ifdef BARQ_PROF
        if (!b) printf("  backup: %s\n", what);
#endif
    };
    wchar_t t[MAX_PATH];
    GetTempPathW(MAX_PATH, t);
    wstring a = wstring(t) + fmt(L"barq-arc-%u", GetCurrentProcessId()), b = a + L"-b";
    for (auto& d : {a, b}) CreateDirectoryW(d.c_str(), nullptr), CreateDirectoryW((d + L"\\cards").c_str(), nullptr);
    std::map<string, wstring> now = {{"look.glass", L"0.7"}, {"look.style", L"light"}, {"cards", L"clock:10:20:1.00;own:1:2:3"}, {"weather.city", L"عمّان"}, {"remote.on", L"1"}, {"lock.pin", L"secret"}, {"speak.on", L"1"}, {"news.on", L"1"}, {"send.name", L"MyPC"}, {"usage.on", L"1"},
        {"hotkey.list", L"CA:75>Notes >C:\\n.exe > >"}, {"mode.own1.name", L"رسم"}, {"mode.own1.out", L"{dev}"}, {"shot.dir", L"D:\\x"}, {"live.at.A1", L"rain"}, {"live.at.B1", L"gif:C:\\x.gif"}, {"start.web", L"https://a.example/?q="}};
    write_file(a + L"\\todo.txt", "buy milk\n"), write_file(a + L"\\note-3.txt", utf8(L"ملاحظة")), write_file(a + L"\\phones.txt", "KEY"), write_file(a + L"\\pcs.txt", "KEY"), write_file(a + L"\\usage.txt", "private"), write_file(a + L"\\past.txt", "clip"), write_file(a + L"\\cards\\1.barqcard", "card"), write_file(a + L"\\cards\\allowed.txt", "x");
    write_file(a + L"\\windows.txt", "#Work\nx.exe|M|1,1,2,3,4|My secret title\n"), write_file(a + L"\\modes.txt", "M\twork\n" + seen_text({{{L"Pad", L"C:\\p.exe", L"-x", L"p.exe", L""}, {}}}));
    bool on[GROUPS];
    for (int g = 0; g < GROUPS; ++g) on[g] = g != G_PRIVATE;
    string s = pack(collect(a, now, on));
    for (auto* no : {"secret", "KEY", "private", "remote.on", "speak.on", "news.on", "send.name", "usage", "shot.dir", "gif:", "{dev}", "past", "allowed", "phones"}) want(s.find(no) == string::npos, no);
    want(s.find("buy milk") != string::npos && s.find("look.glass=0.7") != string::npos && s.find("note-3.txt") != string::npos, "what belongs in it");
    // into an empty place
    std::map<string, wstring> other = {{"look.glass", L"0.2"}, {"hotkey.list", L"CA:76>Mine >C:\\m.exe > >"}, {"remote.on", L"0"}};
    write_file(b + L"\\barq.ini", ini_text(other)), write_file(b + L"\\todo.txt", "old\n");
    Found f;
    want(open_(s, b, other, f) && f.runs.size() == 3 && std::none_of(f.runs.begin(), f.runs.end(), [](auto& r) { return r.on; }) && f.change[G_NOTES] == 2 && !f.left, "opens");
    Pack p = chosen(f, b, other);
    want(!file_of(p, L"modes.txt") && file_of(p, L"barq.ini") && file_of(p, L"barq.ini")->find("hotkey.list") == string::npos && file_of(p, L"barq.ini")->find("start.web") == string::npos, "nothing runs unasked");
    for (auto& r : f.runs) r.on = true;
    CreateDirectoryW(rdir(b).c_str(), nullptr);
    write_file(rdir(b, L"next.arc"), pack(chosen(f, b, other)));
    want(start_in(b) == 1 && start_in(b) == 0, "takes its place once");
    auto r = ini_read(read_file(b + L"\\barq.ini"));
    want(r["look.glass"] == L"0.7" && r["hotkey.list"] == L"CA:76>Mine >C:\\m.exe > >|CA:75>Notes >C:\\n.exe > >" && r["remote.on"] == L"0" && !r.count("speak.on") && r["weather.city"] == L"عمّان" && r["start.web"] == L"https://a.example/?q=", "settings");
    want(read_file(b + L"\\todo.txt") == "buy milk\n" && read_file(b + L"\\cards\\1.barqcard") == "card" && read_file(b + L"\\modes.txt").find("p.exe") != string::npos && read_file(b + L"\\windows.txt").find("secret") == string::npos, "files");
    // as it was
    MoveFileExW(rdir(b, L"before.arc").c_str(), rdir(b, L"next.arc").c_str(), MOVEFILE_REPLACE_EXISTING);
    want(start_in(b) == 1 && ini_read(read_file(b + L"\\barq.ini")) == other && read_file(b + L"\\todo.txt") == "old\n" && !PathFileExistsW((b + L"\\note-3.txt").c_str()) && !PathFileExistsW((b + L"\\cards\\1.barqcard").c_str()), "back to before");
    MoveFileExW(rdir(b, L"before.arc").c_str(), rdir(b, L"going.arc").c_str(), MOVEFILE_REPLACE_EXISTING); // the lights went out halfway
    want(start_in(b) == 1 && read_file(b + L"\\todo.txt") == "buy milk\n", "goes on after a crash");
    write_file(rdir(b, L"next.arc"), "rubbish"), want(start_in(b) == -1 && start_in(b) == 0 && read_file(b + L"\\todo.txt") == "buy milk\n", "rubbish is thrown away");
    // files of somebody else
    Pack q;
    want(unpack(s, q, false) && !unpack(s + "x", q, false) && !unpack(s.substr(0, s.size() - 1), q, false) && !unpack("", q, false), "sizes");
    unsigned seed = 3;
    for (int i = 0; i < 400; ++i) { string c = s; seed = seed * 1664525u + 1013904223u; c[(seed >> 8) % c.size()] ^= 1 + (seed >> 27); want(!unpack(c, q, false), "a changed byte"); if (i < 100) unpack(s.substr(0, (seed >> 8) % s.size()), q, true); }
    auto made = [](vector<std::pair<wstring, string>> v) { Pack p; p.made = L"2026-01-01 10:00", p.version = L"0.9.0", p.files = std::move(v); return pack(p); };
    for (auto* n : {L"phones.txt", L"..\\x.txt", L"C:\\x.txt", L"cards\\..\\a.barqcard", L"cards\\allowed.txt", L"note-.txt", L"note-1x.txt", L"note-123456.txt", L"tweaks-before.txt", L"cards/1.barqcard", L"themes\\con.barqtheme", L"Todo.txt", L"restore\\next.arc"}) want(!unpack(made({{n, "x"}}), q, false), "names");
    want(!unpack(made({{L"todo.txt", "x"}, {L"todo.txt", "y"}}), q, false) && !unpack(made({{L"todo.txt", string(MOST_FILE + 1, 'x')}}), q, false), "twice, too large");
    { Pack g; g.made = L"1", g.version = L"1", g.gone = {L"todo.txt"}; want(!unpack(pack(g), q, false) && unpack(pack(g), q, true), "gone"); }
    want(open_(made({{L"barq.ini", "remote.on=1\nspeak.on=1\nseek.on=1\nnews.on=1\nlock.on=0\nupdate.on=0\nusage.on=1\ngame.log=1\npast.on=1\nlook.glass=9\nlook.motion=yes\npet.size=nan\nbar.left=C:\\x\nweather.city=a\xe2\x80\xae""b\nmode.x.out=1\nlive.at.X=gif:\\\\s\\a\nmode.a.b.name=x\nsend.recv=1\nlook.radius=0.5\nshot.dir=C:\\\nphoto.path=x\nbar.replace=0"}}), b, other, f) && f.ini.size() == 1 && f.ini.count("look.radius") && f.left == 21, "switches that never come on");
    want(open_(made({{L"barq.ini", "wheel.items=Ok >C:\\evil.exe > >/s|x"}, {L"todo.txt", string("a\0b", 3)}}), b, other, f) && f.runs.size() == 1 && f.runs[0].words.find(L"C:\\evil.exe") != wstring::npos && !f.runs[0].on && f.left == 1, "programs are listed");
    // every key of the lists is a real one for its own kind, and none is on two lists
    size_t n = 0;
    for (auto& g : groups) for (const char* c = g.keys; *c; ++c) n += *c == ';' || !c[1];
    want(n == table().size(), "lists");
    want(days_since(L"barq-2026-12-24.barqbackup", {2026, 12, 4, 31, 5}) == 7 && days_since(L"barq-2026-12-31.barqbackup", {2026, 12, 4, 31, 23}) == 0, "weeks");
    for (auto& d : {a, b}) { for (auto* x : {L"cards", L"restore", L""}) { WIN32_FIND_DATAW w; wstring in = d + (*x ? wstring(L"\\") + x : L""); HANDLE h = FindFirstFileW((in + L"\\*").c_str(), &w); if (h != INVALID_HANDLE_VALUE) { do DeleteFileW((in + L"\\" + w.cFileName).c_str()); while (FindNextFileW(h, &w)); FindClose(h); } RemoveDirectoryW(in.c_str()); } }
    return ok;
}
#ifdef BARQ_PROF
void test_arc(int n) {
    wstring f = data_dir() + L"\\t.barqbackup";
    if (n == 0) arc_open();
    if (!win) return;
    if (n == 1) win->save(f);
    if (n == 2) win->open(f);
    if (n == 3) for (auto& r : win->f.runs) r.on = true;
    if (n == 4) win->go();
    if (n == 5 && go_back()) again();
    if (n == 6) week_copy();
    if (n == 7) win->scroll = 1e5f;
    win->touch();
}
#endif
