// New releases. Once a day Barq asks GitHub which one is the latest and says so in the island. Nothing about
// the user or the PC is sent. Only a click fetches it, over https, and it takes the place of the installed copy
// only if its SHA-256 is the one written in the release. The one before stays beside it.
#include "core.h"
#include <thread>
#include <wincrypt.h>
#include <winrt/Windows.Data.Json.h>
#include <winrt/Windows.Foundation.Collections.h>
namespace js = winrt::Windows::Data::Json;

#define REPO L"mohammad-sameer-alshishani/barq"
static const wchar_t* api = L"https://api.github.com/repos/" REPO L"/releases/latest";
static const wchar_t* files = L"https://github.com/" REPO L"/releases/download/";
Update update_;

// ---------------------------------------------------------------- what the answer says
static vector<int> numbers(const wstring& s) { // "v0.12.3", anything else is not a version
    vector<int> v;
    size_t i = !s.empty() && (s[0] == L'v' || s[0] == L'V');
    for (int n = 0, had = 0;; ++i) {
        if (i < s.size() && s[i] >= L'0' && s[i] <= L'9') { n = n * 10 + (s[i] - L'0'); if (++had > 6) return {}; continue; }
        if (!had || v.size() > 3) return {};
        v.push_back(n), n = had = 0;
        if (i >= s.size()) return v;
        if (s[i] != L'.') return {};
    }
}
static bool newer(const wstring& a, const wstring& b) { // is a newer than b
    auto x = numbers(a), y = numbers(b);
    if (x.empty() || y.empty()) return false;
    x.resize(4), y.resize(4);
    return x > y;
}
namespace { struct Release { wstring tag, sums; bool exe = false; }; } // sums: the name of the file with the checksums
static Release release_of(const string& json) {
    Release r;
    js::JsonObject o{nullptr};
    try {
        if (!js::JsonObject::TryParse(wide(json), o)) return {};
        if (o.GetNamedBoolean(L"draft", false) || o.GetNamedBoolean(L"prerelease", false)) return {};
        r.tag = o.GetNamedString(L"tag_name", L"");
        if (numbers(r.tag).empty()) return {}; // it becomes a part of an address, so nothing but numbers and dots
        for (auto&& x : o.GetNamedArray(L"assets")) {
            wstring n{x.GetObject().GetNamedString(L"name", L"")};
            if (n == L"Barq.exe") r.exe = true;
            if (n == L"SHA256SUMS" || n == L"SHA256SUMS.txt") r.sums = n;
        }
    } catch (...) { return {}; }
    return r;
}
static string sum_in(const string& sums, const string& name) { // the line "<64 digits>  Barq.exe"; two that differ are as good as none
    string found;
    for (size_t a = 0; a < sums.size();) {
        size_t b = std::min(sums.find('\n', a), sums.size());
        string l = sums.substr(a, b - a);
        a = b + 1;
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (l.size() < 67 || l[64] != ' ' || (l[65] != ' ' && l[65] != '*') || l.substr(66) != name) continue;
        string h = l.substr(0, 64);
        for (auto& c : h) { if (!isxdigit((unsigned char)c)) return {}; c = (char)tolower(c); }
        if (!found.empty() && found != h) return {};
        found = h;
    }
    return found;
}
static string sha256(const string& data) {
    HCRYPTPROV p = 0;
    HCRYPTHASH h = 0;
    BYTE b[32]{};
    DWORD n = sizeof b;
    string o;
    if (!CryptAcquireContextW(&p, nullptr, nullptr, PROV_RSA_AES, CRYPT_VERIFYCONTEXT)) return o;
    if (CryptCreateHash(p, CALG_SHA_256, 0, 0, &h) && CryptHashData(h, (const BYTE*)data.data(), (DWORD)data.size(), 0) && CryptGetHashParam(h, HP_HASHVAL, b, &n, 0) && n == 32)
        for (BYTE x : b) { static const char* d = "0123456789abcdef"; o += d[x >> 4], o += d[x & 15]; }
    if (h) CryptDestroyHash(h);
    CryptReleaseContext(p, 0);
    return o;
}

// ---------------------------------------------------------------- fetching and checking
using Fetch = std::function<string(const wstring&)>;
enum { FINE, NO_NET, NO_SUM, WRONG_SUM, NO_ROOM };
static int fetch_checked(const Release& r, const Fetch& get, const wstring& to) { // leaves a file at "to" only if it is the right one
    DeleteFileW(to.c_str());
    if (numbers(r.tag).empty() || !r.exe) return NO_NET;
    if (r.sums.empty()) return NO_SUM;
    string sums = get(files + r.tag + L"/" + r.sums);
    if (sums.empty()) return NO_NET;
    string want = sum_in(sums, "Barq.exe");
    if (want.size() != 64) return NO_SUM;
    string exe = get(files + r.tag + L"/Barq.exe");
    if (exe.empty()) return NO_NET;
    if (sha256(exe) != want) return WRONG_SUM;
    if (!write_file(to, exe)) return NO_ROOM;
    if (sha256(read_file(to)) == want) return FINE;
    DeleteFileW(to.c_str());
    return NO_ROOM;
}
bool swap_in(const wstring& from, const wstring& to, const wstring& before) {
    if (lower(from) != lower(before) && PathFileExistsW(to.c_str())) CopyFileW(to.c_str(), before.c_str(), FALSE);
    wstring tmp = to + L".new"; // first the whole file, then one move: there is never half a program
    if (!CopyFileW(from.c_str(), tmp.c_str(), FALSE)) return DeleteFileW(tmp.c_str()), false;
    for (int i = 0; i < 60; ++i) { // the guard of the old one stays until the taskbar of Windows is back: up to six seconds
        if (MoveFileExW(tmp.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING)) return true;
        Sleep(250);
    }
    return DeleteFileW(tmp.c_str()), false;
}
static wstring file_version(const wstring& f) {
    DWORD z, n = GetFileVersionInfoSizeW(f.c_str(), &z);
    vector<BYTE> b(n);
    VS_FIXEDFILEINFO* v;
    UINT k;
    if (!n || !GetFileVersionInfoW(f.c_str(), 0, n, b.data()) || !VerQueryValueW(b.data(), L"\\", (void**)&v, &k) || k < sizeof *v) return {};
    return fmt(L"%d.%d.%d", HIWORD(v->dwFileVersionMS), LOWORD(v->dwFileVersionMS), HIWORD(v->dwFileVersionLS));
}

// ---------------------------------------------------------------- once a day, and the click
static Release found;
static wstring new_file() { return data_dir() + L"\\update\\Barq.exe"; }
static wstring old_file() { wstring e = exe_path(); return e.substr(0, e.find_last_of(L'\\')) + L"\\Barq-before.exe"; }
static double hours() { FILETIME f; GetSystemTimeAsFileTime(&f); return ((ULONGLONG)f.dwHighDateTime << 32 | f.dwLowDateTime) / 36e9; }
#ifdef BARQ_PROF // tests read made-up answers from their own folder and start nothing
static string ask(const wstring& url) { return read_file(data_dir() + L"\\web\\" + url.substr(url.find_last_of(L'/') + 1)); }
static bool can_swap() { return true; }
static void start_new(const wstring& f) { write_file(data_dir() + L"\\started.txt", utf8(f)); }
#else
static string ask(const wstring& url) { return http_get(url); }
static bool can_swap() { return installed_copy() && !try_mode; }
static void start_new(const wstring& f) { // it ends this one, takes its place and starts (install)
    wstring c = L"\"" + f + L"\" --install --quiet";
    STARTUPINFOW si{sizeof si};
    PROCESS_INFORMATION pi{};
    if (CreateProcessW(nullptr, c.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) CloseHandle(pi.hProcess), CloseHandle(pi.hThread);
}
#endif
static void state(decltype(Update::st) s, const wstring& why = L"") { update_.st = s, update_.why = why, settings_touch(); }
static void tell() {
    note_say({L"", 0xE896, fmt(T(L"Barq %s is here", L"نزل برق %s"), update_.version.c_str()), can_swap() ? T(L"Click to get it, it is checked first", L"اكبس لينزل، وبنفحصه أول") : T(L"Click to see it", L"اكبس لتشوفه"), {0, 0, 0, 0}, false, [] { update_go(); }}, 15000, true);
}
static bool told = true;
void update_look(bool asked) {
    if (demo || update_.st == Update::LOOKS || update_.st == Update::LOADS) return;
    state(Update::LOOKS), cfg.keep("update.last", fmt(L"%.0f", hours()));
    bg([asked] {
        string s = ask(api);
        Release r = release_of(s);
        ui([=] {
            if (r.tag.empty() && !asked) cfg.keep("update.last", fmt(L"%.0f", hours() - 20)); // no internet: again in a few hours
            if (r.tag.empty() || !newer(r.tag, BARQ_VERSION)) return state(r.tag.empty() ? asked ? Update::BAD : Update::NONE : Update::SAME, r.tag.empty() ? T(L"No answer from GitHub", L"GitHub ما رد") : L"");
            found = r, update_.version = r.tag.substr(r.tag[0] == L'v' || r.tag[0] == L'V');
            state(Update::NEW);
            if (!asked && cfg.s("update.skip") != update_.version) told = false;
        });
    });
}
void update_go() {
    if (update_.st != Update::NEW && !(update_.st == Update::BAD && !found.tag.empty())) return;
    if (!can_swap()) return run(L"https://github.com/" REPO L"/releases/latest"); // a copy that is not installed is changed by hand
    state(Update::LOADS);
    note_say({L"", 0xE896, T(L"Getting it...", L"عم ينزل..."), T(L"Barq starts anew by itself", L"برق بيشتغل من جديد لحاله"), {0, 0, 0, 0}, true}, 20000, true);
    SHCreateDirectoryExW(nullptr, (data_dir() + L"\\update").c_str(), nullptr);
    bg([r = found, to = new_file()] {
        int e = fetch_checked(r, ask, to);
        ui([=] {
            if (e == FINE) { cfg.v.erase("update.skip"), cfg.dirty = true, cfg.save(), state(Update::NONE), start_new(to); return; }
            wstring why = e == NO_NET ? T(L"It did not come through. Try again later.", L"ما نزل، جرّب بعدين") : e == NO_SUM ? T(L"The release has no checksum, so it was left alone.", L"الإصدار ما معه بصمة، فتركناه") : e == WRONG_SUM ? T(L"The file is not the one of the release. It was thrown away.", L"الملف مش نفس تبع الإصدار، فرميناه") : T(L"It could not be saved.", L"ما قدرت أحفظه");
            state(Update::BAD, why), note_say({L"", 0xE7BA, T(L"Barq stays as it is", L"برق ضل زي ما هو"), why, {0, 0, 0, 0}, true}, 7000, true); // on all screens: the mouse may be elsewhere by now
        });
    });
}
wstring update_before() {
    static ULONGLONG when = 0;
    static wstring v;
    if (demo || !can_swap()) return {};
    if (!when || GetTickCount64() - when > 5000) when = GetTickCount64(), v = file_version(old_file());
    return v == BARQ_VERSION ? L"" : v;
}
void update_undo() {
    if (update_before().empty()) return;
    cfg.v["update.skip"] = BARQ_VERSION, cfg.dirty = true, cfg.save(); // do not offer this one again by itself
#ifndef BARQ_PROF
    early_drop(); // it may be one that knows nothing of the task
#endif
    start_new(old_file());
}
void update_tick() {
    static int n = 0;
    if (demo) return;
#ifdef BARQ_PROF
    const int first = 5;
#else
    const int first = 120; // the internet and everything else come first
#endif
    if (++n < first) return;
    if (n == first) DeleteFileW(new_file().c_str()); // left over from the last time
    if (n % 60 == first % 60 && cfg.b("update.on", true)) {
        double last = cfg.f("update.last", 0), now = hours(); // hours since 1601 fit into a float well enough
        if (now - last >= 24 || last > now + 24) update_look(false);
    }
    static wstring said;
    if (!told && update_.st == Update::NEW && cfg.b("update.on", true) && !play.on && !calm_on && !hushed() && said != update_.version) told = true, said = update_.version, tell();
}

bool selftest_update() {
    bool ok = newer(L"v0.3.1", L"0.3.0") && newer(L"0.10.0", L"0.9.9") && newer(L"v1", L"0.99.99") && newer(L"0.3.0.1", L"0.3") && !newer(L"v0.3.0", L"0.3.0") && !newer(L"0.3", L"0.3.0") && !newer(L"0.2.9", L"0.3.0");
    for (const wchar_t* b : {L"", L"v", L"0.3.1-beta", L"9.9/../../x", L"1..2", L"1.2.", L"9999999", L"1.2.3.4.5", L"v1 "}) ok &= numbers(b).empty() && !newer(b, L"0.0.1");
    ok &= sha256("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" && sha256("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    string exe = "MZ this is not a program", sum = sha256(exe), other(64, 'a');
    auto json = [](const char* tag, const char* names, const char* more = "") { return string("{\"tag_name\":\"") + tag + "\"" + more + ",\"name\":\"x\",\"assets\":[" + names + "]}"; };
    const char* full = "{\"name\":\"Barq-Setup.exe\"},{\"name\":\"Barq.exe\",\"browser_download_url\":\"https://elsewhere.example/x.exe\"},{\"name\":\"SHA256SUMS.txt\"}";
    Release r = release_of(json("v9.1.0", full));
    ok &= r.tag == L"v9.1.0" && r.exe && r.sums == L"SHA256SUMS.txt";
    ok &= release_of("").tag.empty() && release_of("[1]").tag.empty() && release_of("{\"tag_name\":7}").tag.empty() && release_of("{\"tag_name\":\"v9.0\"}").tag.empty() && release_of(json("v9/../../evil", full)).tag.empty() && release_of(json("v9.1.0", full, ",\"prerelease\":true")).tag.empty();
    ok &= sum_in(sum + "  Barq.exe\r\n" + other + "  Barq-Setup.exe\n", "Barq.exe") == sum && sum_in(other + " *Barq.exe", "Barq.exe") == other;
    ok &= sum_in(sum + "  Barq.exe\n" + other + "  Barq.exe\n", "Barq.exe").empty() && sum_in(sum + "  notBarq.exe", "Barq.exe").empty() && sum_in("zz" + sum.substr(2) + "  Barq.exe", "Barq.exe").empty() && sum_in("", "Barq.exe").empty();
    // the whole way, with files of its own
    wstring d = data_dir() + L"\\up";
    SHCreateDirectoryExW(nullptr, d.c_str(), nullptr);
    wstring to = d + L"\\got.exe", in = d + L"\\Barq.exe", old = d + L"\\Barq-before.exe";
    std::map<wstring, string> web;
    vector<wstring> asked;
    Fetch get = [&](const wstring& u) { asked.push_back(u); return web.count(u) ? web[u] : string(); };
    wstring base = L"https://github.com/mohammad-sameer-alshishani/barq/releases/download/v9.1.0/";
    auto left = [&] { return PathFileExistsW(to.c_str()) != 0; };
    ok &= fetch_checked(r, get, to) == NO_NET && !left();
    web[base + L"SHA256SUMS.txt"] = other + "  Barq.exe\n", web[base + L"Barq.exe"] = exe;
    write_file(to, "from before"), ok &= fetch_checked(r, get, to) == WRONG_SUM && !left();
    web[base + L"SHA256SUMS.txt"] = sum + "  Barq-Setup.exe\n", ok &= fetch_checked(r, get, to) == NO_SUM && !left();
    ok &= fetch_checked({r.tag, L"", true}, get, to) == NO_SUM && !left();
    web[base + L"SHA256SUMS.txt"] = sum + "  Barq.exe\n", ok &= fetch_checked(r, get, to) == FINE && read_file(to) == exe;
    for (auto& u : asked) ok &= u.rfind(base, 0) == 0; // only from there, whatever the answer says
    write_file(in, "old one"), ok &= swap_in(to, in, old) && read_file(in) == exe && read_file(old) == "old one";
    ok &= swap_in(old, in, old) && read_file(in) == "old one" && read_file(old) == "old one"; // and back
    ok &= !swap_in(d + L"\\missing.exe", in, old) && read_file(in) == "old one";
    write_file(to, "new one"); // the old program holds its file for a moment longer
    HANDLE held = CreateFileW(in.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    std::thread later([held] { Sleep(900), CloseHandle(held); });
    ok &= held != INVALID_HANDLE_VALUE && swap_in(to, in, old) && read_file(in) == "new one";
    later.join();
    for (auto& f : {to, in, old}) DeleteFileW(f.c_str());
    RemoveDirectoryW(d.c_str());
    return ok;
}
