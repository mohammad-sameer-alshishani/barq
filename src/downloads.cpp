// What is being downloaded, in the island: Windows tells when something changes in the folder, nothing is asked while nothing loads.
// How large a file will be is not known from the outside, so there is never a percentage.
#include "filewin.h"

wstring downloads_dir() {
    if (wstring d = cfg.s("downloads.dir"); !d.empty()) return d;
    static wstring own;
    PWSTR p = nullptr;
    if (own.empty() && SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_DONT_VERIFY, nullptr, &p))) own = p;
    CoTaskMemFree(p);
    return own;
}
void downloads_ask(HWND h) { if (auto v = files_ask(h, false); !v.empty()) cfg.set("downloads.dir", v[0]); }

// ---------------------------------------------------------------- what the names say
static bool partial(const wstring& n, wstring* clean = nullptr) {
    wstring l = lower(n);
    for (auto* e : {L".crdownload", L".part", L".partial", L".opdownload"}) {
        if (!l.ends_with(e)) continue;
        if (clean) {
            *clean = n.substr(0, n.size() - wcslen(e));
            if (l.rfind(L"unconfirmed ", 0) == 0) clean->clear(); // the browser has not decided on a name yet
        }
        return true;
    }
    return false;
}
struct Change { DWORD what; wstring name; };
struct Down { wstring file, name; double size = 0, speed = 0; ULONGLONG at = 0, grew = 0; };
struct Came { wstring name; };
// One batch of changes: who loads now, and who has just arrived.
static void apply(vector<Down>& on, const vector<Change>& v, vector<Came>& came, ULONGLONG now) {
    auto find = [&](const wstring& n) { return std::find_if(on.begin(), on.end(), [&](auto& d) { return d.file == n; }); };
    auto add = [&](const wstring& n) { if (find(n) == on.end() && on.size() < 40) { Down d; partial(n, &d.name), d.file = n, d.at = d.grew = now, on.push_back(d); } };
    wstring old;
    for (auto& c : v) {
        bool half = partial(c.name);
        if (c.what == FILE_ACTION_RENAMED_OLD_NAME) { old = c.name; continue; }
        if (c.what == FILE_ACTION_RENAMED_NEW_NAME) {
            auto i = find(old);
            if (half && i != on.end()) i->file = c.name, partial(c.name, &i->name);
            else if (half) add(c.name);
            else if (partial(old)) { came.push_back({c.name}); if (i != on.end()) on.erase(i); }
            old.clear();
        } else if (c.what == FILE_ACTION_REMOVED) { if (auto i = find(c.name); i != on.end()) on.erase(i); } // given up
        else if (half) add(c.name);
    }
}

// ---------------------------------------------------------------- watching
static vector<Down> downs;
static vector<Came> arrived;    // waits until the island is free
static wstring watched;         // the folder of the thread that runs
static HANDLE enough = nullptr; // ends it
static void changes(const wstring& dir, const vector<Change>& v) {
    if (dir != watched) return;
    bool had = !downs.empty();
    apply(downs, v, arrived, GetTickCount64());
    if (arrived.size() > 50) arrived.erase(arrived.begin(), arrived.end() - 50);
    if (had != !downs.empty()) shell_update();
}
static void watch(wstring dir, HANDLE stop) {
    HANDLE d = CreateFileW(dir.c_str(), FILE_LIST_DIRECTORY, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED, nullptr);
    OVERLAPPED o{};
    o.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    alignas(8) BYTE b[16384];
    while (d != INVALID_HANDLE_VALUE) {
        ResetEvent(o.hEvent);
        if (!ReadDirectoryChangesW(d, b, sizeof b, FALSE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_SIZE, nullptr, &o, nullptr)) break;
        HANDLE w[] = {stop, o.hEvent};
        DWORD n = 0;
        if (WaitForMultipleObjects(2, w, FALSE, INFINITE) == WAIT_OBJECT_0) { CancelIoEx(d, &o), GetOverlappedResult(d, &o, &n, TRUE); break; }
        if (!GetOverlappedResult(d, &o, &n, FALSE)) break; // the folder is gone
        vector<Change> v;
        bool ours = false;
        for (BYTE* p = b; n;) {
            auto* f = (FILE_NOTIFY_INFORMATION*)p;
            Change c{f->Action, wstring(f->FileName, f->FileNameLength / 2)};
            bool half = partial(c.name);
            if (half || (c.what == FILE_ACTION_RENAMED_NEW_NAME && !v.empty() && v.back().what == FILE_ACTION_RENAMED_OLD_NAME)) v.push_back(c), ours = true;
            if (!f->NextEntryOffset) break;
            p += f->NextEntryOffset;
        }
        if (ours) ui([dir, v] { changes(dir, v); });
        if (ours && std::all_of(v.begin(), v.end(), [](auto& c) { return c.what == FILE_ACTION_MODIFIED; })) WaitForSingleObject(stop, 700); // it writes all the time; the size is read once a second anyway
    }
    if (d != INVALID_HANDLE_VALUE) CloseHandle(d);
    CloseHandle(o.hEvent), CloseHandle(stop);
}
static void down_sync(bool off = false) {
    wstring want = !off && !demo && cfg.b("down.on", true) ? downloads_dir() : L"";
    if (want == watched) return;
    if (enough) SetEvent(enough), enough = nullptr; // the thread closes it
    watched = want, downs.clear(), arrived.clear();
    if (want.empty()) return shell_update();
    HANDLE e = CreateEventW(nullptr, TRUE, FALSE, nullptr), mine = nullptr;
    DuplicateHandle(GetCurrentProcess(), e, GetCurrentProcess(), &mine, 0, FALSE, DUPLICATE_SAME_ACCESS);
    enough = e;
    bg([want, mine] { watch(want, mine); });
}
static double size_now(const wstring& p) { // what the folder says is late while a file is open: the file itself knows
    HANDLE h = CreateFileW(p.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    LARGE_INTEGER n{};
    if (h == INVALID_HANDLE_VALUE) return -1;
    GetFileSizeEx(h, &n), CloseHandle(h);
    return (double)n.QuadPart;
}
static void tell(const vector<Came>& v) {
    wstring dir = watched, f = dir + L"\\" + v.back().name;
    double n = size_now(f);
    if (n < 0) return; // moved on already
    bool one = v.size() == 1;
    Note t{L"", 0xE896, one ? ltr(v[0].name) : fmt(T(L"%d downloads are here", L"\u200F%d تنزيلات وصلت"), (int)v.size()), one ? size_text(n) + T(L" · downloaded", L" · نزل") : ltr(name_of(dir))};
    auto show = [f] { note_drop(), run(L"explorer.exe", L"/select,\"" + f + L"\""); };
    vector<NoteAct> a{{T(L"Show in folder", L"ورجيني وين"), show}};
    if (one) a.insert(a.begin(), {T(L"Open", L"افتح"), [f] { note_drop(), run(f); }, true});
    note_ask(t, 9000, a, show);
}
static void down_tick() {
    ULONGLONG now = GetTickCount64();
    for (size_t i = 0; i < downs.size();) {
        auto& d = downs[i];
        double n = size_now(watched + L"\\" + d.file);
        if (n < 0) { downs.erase(downs.begin() + i); continue; }
        double dt = (now - d.at) / 1000.;
        if (dt > .3) {
            double v = std::max(0., n - d.size) / dt;
            d.speed = d.size > 0 ? d.speed > 0 ? d.speed * .7 + v * .3 : v : 0;
            if (n > d.size) d.grew = now;
            d.size = n, d.at = now;
        }
        if (now - d.grew > 60000) { downs.erase(downs.begin() + i); continue; } // paused: it comes back with its next change
        ++i;
    }
    if (arrived.empty() || note_busy()) return;
    auto v = std::move(arrived);
    arrived.clear();
    if (!hushed() && cfg.b("down.done", true)) tell(v);
}
static wstring mid(const wstring& s) { return L"\u200E" + s + L"\u200E"; } // the island itself reads from left to right, in Arabic too
static wstring short_name(const wstring& s, size_t most) {
    if (s.size() <= most) return s;
    size_t dot = s.find_last_of(L'.');
    wstring ext = dot != wstring::npos && s.size() - dot <= 6 ? s.substr(dot + 1) : L"";
    return trim(s.substr(0, most - ext.size() - 1)) + L"…" + ext;
}
wstring down_short() {
    double size = 0, speed = 0;
    for (auto& d : downs) size += d.size, speed += d.speed;
    return downs.empty() ? L"" : speed > 1000 ? mid(size_text(speed) + L"/s") : mid(size_text(size));
}
wstring down_line() {
    if (downs.empty()) return L"";
    double size = 0, speed = 0;
    for (auto& d : downs) size += d.size, speed += d.speed;
    auto& f = downs.back();
    wstring n = downs.size() > 1 ? fmt(T(L"%d downloads", L"\u200F%d تنزيلات"), (int)downs.size()) : f.name.empty() ? wstring(T(L"Download", L"تنزيل")) : mid(short_name(f.name, 20));
    return n + L"  " + mid(size_text(size)) + (speed > 1000 ? L" · " + mid(size_text(speed) + L"/s") : L"");
}

// ---------------------------------------------------------------- all of the files' things together
void files_sync() { down_sync(); }
void files_tick() { down_tick(), disks_tick(); }
void files_end() { down_sync(true); }
bool files_go(const wstring& w) {
    if (w == L"pictures") return pictures_open(), true;
    if (w == L"rename") return rename_open(), true;
    if (w == L"tidy") return tidy_open(), true;
    if (w == L"disk") return disks_open(0), true;
    if (w == L"health") return disks_open(1), true;
    return false;
}
bool selftest_downloads() {
    wstring c;
    bool ok = partial(L"a b.zip.crdownload", &c) && c == L"a b.zip" && partial(L"Unconfirmed 123.crdownload", &c) && c.empty() && partial(L"x.PART") && !partial(L"part.zip") && !partial(L"a.crdownload.txt");
    ok &= short_name(L"short.zip", 18) == L"short.zip" && short_name(L"a very long name of a film.mkv", 18).size() <= 18 && short_name(L"a very long name of a film.mkv", 18).ends_with(L"…mkv");
    vector<Down> on;
    vector<Came> came;
    const DWORD A = FILE_ACTION_ADDED, M = FILE_ACTION_MODIFIED, R = FILE_ACTION_REMOVED, O = FILE_ACTION_RENAMED_OLD_NAME, N = FILE_ACTION_RENAMED_NEW_NAME;
    apply(on, {{A, L"Unconfirmed 1.crdownload"}, {M, L"Unconfirmed 1.crdownload"}}, came, 1), ok &= on.size() == 1 && on[0].name.empty();
    apply(on, {{O, L"Unconfirmed 1.crdownload"}, {N, L"f.zip.crdownload"}}, came, 1), ok &= on.size() == 1 && on[0].name == L"f.zip" && came.empty();
    apply(on, {{A, L"g.part"}, {A, L"notes.txt"}}, came, 1), ok &= on.size() == 2;
    apply(on, {{O, L"f.zip.crdownload"}, {N, L"f.zip"}}, came, 1), ok &= on.size() == 1 && came.size() == 1 && came[0].name == L"f.zip";
    apply(on, {{R, L"g.part"}}, came, 1), ok &= on.empty() && came.size() == 1;               // given up: nothing is told
    apply(on, {{A, L"s.part"}, {O, L"s.part"}, {N, L"s.pdf"}}, came, 1), ok &= on.empty() && came.size() == 2; // so small that it came at once
    apply(on, {{O, L"a.txt"}, {N, L"b.txt"}}, came, 1), ok &= came.size() == 2;                // somebody renames something
    return ok;
}
