// The phone as a remote on the same Wi-Fi: a very small web server of our own with one page (remotepage.cpp).
//
// Who could do harm, and what stands against it:
// - Somebody else on this network: the port is open only while this is switched on, the PC is not locked and Windows calls the network
//   private; it is bound to one address of the home network and answers only its neighbours. A phone gets in with the secret from the QR code on the screen
//   (128 bits, once, two minutes), a yes on the PC and six digits that only the PC shows. Three wrong ones end it, and the next try waits.
// - Somebody who listens on the Wi-Fi: HTTP is not encrypted. So the secret stays behind the # of the address, which no browser sends; the key of the
//   phone crosses the air once, covered with that secret; after that every command is covered, signed (HMAC) and counted, and works once.
//   He sees that a phone talks to this PC, not what it says.
// - Somebody who can change what goes over the Wi-Fi (a rogue router): he can give the phone another page. Only https could prevent that. The settings say so.
// - A website open on the phone or on the PC: Host has to be this very address (no DNS rebinding), Origin as well, a header no form can send, no answer to
//   CORS questions. GET only ever gives the page and does nothing.
// - Rubbish: a strict parser with small limits. No path leads to a file; there is no code here that opens one for a phone.
// Whoever has a paired phone in his hand can do what is switched on. Touchpad with typing and power are off at first.
#include "lan.h"
#include <ws2tcpip.h>
#include <mutex>
#include <thread>

extern const char *const remote_css, *const remote_js, *const remote_html;
static constexpr UINT_PTR T_PAIR = 301;

// ================================================================ what comes in
namespace {
struct Req { string method, path, host, origin; bool ours = false, keep = true; string body; };
enum { MORE, GOOD, BAD };
constexpr size_t HEAD = 4096, BODY = 2048;
}
static int req_read(string& in, Req& r) { // takes one request off the front
    size_t end = in.find("\r\n\r\n");
    if (end == string::npos) return in.size() > HEAD ? BAD : MORE;
    if (end > HEAD) return BAD;
    r = {};
    size_t at = in.find("\r\n");
    string first = in.substr(0, at);
    size_t a = first.find(' '), b = a == string::npos ? a : first.find(' ', a + 1);
    if (b == string::npos || first.substr(b) != " HTTP/1.1") return BAD;
    r.method = first.substr(0, a), r.path = first.substr(a + 1, b - a - 1);
    if ((r.method != "GET" && r.method != "POST") || r.path.empty() || r.path.size() > 16 || r.path[0] != '/') return BAD;
    for (size_t i = 1; i < r.path.size(); ++i) if (r.path[i] < 'a' || r.path[i] > 'z') return BAD; // no dots, no %, no question marks
    long long len = -1;
    int host_ = 0, origin_ = 0;
    for (int n = 0; at < end; ++n) {
        size_t from = at + 2, to = in.find("\r\n", from), c = in.find(':', from);
        if (n >= 48 || c == string::npos || c >= to || c == from) return BAD;
        string k = in.substr(from, c - from), v = in.substr(c + 1, to - c - 1);
        for (auto& x : k) { if (x >= 'A' && x <= 'Z') x += 32; if (!((x >= 'a' && x <= 'z') || (x >= '0' && x <= '9') || x == '-' || x == '_')) return BAD; }
        for (char x : v) if ((uint8_t)x < 32 && x != '\t') return BAD;
        while (!v.empty() && (v.front() == ' ' || v.front() == '\t')) v.erase(0, 1);
        while (!v.empty() && (v.back() == ' ' || v.back() == '\t')) v.pop_back();
        if (k == "host") { if (host_++) return BAD; r.host = v; }
        else if (k == "origin") { if (origin_++) return BAD; r.origin = v; }
        else if (k == "content-length") { if (len >= 0 || v.empty() || v.size() > 5 || v.find_first_not_of("0123456789") != string::npos) return BAD; len = atoi(v.c_str()); }
        else if (k == "transfer-encoding" || k == "expect" || k == "upgrade") return BAD;
        else if (k == "x-barq") r.ours = v == "1";
        else if (k == "connection") { for (auto& x : v) x = (char)tolower((uint8_t)x); if (v.find("close") != string::npos) r.keep = false; }
        at = to;
    }
    if (len > (long long)BODY || (r.method == "GET" && len > 0) || (r.method == "POST" && len < 0) || !host_) return BAD;
    size_t all = end + 4 + (size_t)std::max(0ll, len);
    if (in.size() < all) return MORE;
    r.body = in.substr(end + 4, all - end - 4), in.erase(0, all);
    return GOOD;
}
static vector<string> words(const string& s) { vector<string> v(1); for (char c : s) if (c == ' ') v.emplace_back(); else v.back() += c; return v; }
static bool is_hex(const string& s, size_t n) { return (!n || s.size() == n) && !(s.size() % 2) && s.find_first_not_of("0123456789abcdef") == string::npos; }
static string veil(const string& key, const string& what, const string& s) { // the same again takes it away
    string o = s, k;
    for (size_t i = 0; i < s.size(); ++i) { if (i % 32 == 0) k = hmac(key, what + "|" + std::to_string(i / 32)); o[i] = (char)(s[i] ^ k[i % 32]); }
    return o;
}

// ================================================================ who may, and what is answered. Without sockets and windows, so that it can be checked
namespace {
struct Phone { string id, key; wstring name; int day = 0; unsigned long long n = 0; ULONGLONG seen = 0; };
enum { PA_NONE, PA_WAIT, PA_ASK, PA_PIN, PA_NO, PA_DONE };
enum { S_ASK, S_WRONG, S_PAIRED, S_DO };
struct Reply { int code = 404; string body; bool page = false; };
struct Desk {
    std::mutex m;
    string ses = hexs(rnd(16)), host, state;
    vector<Phone> phones;
    int st = PA_NONE, wrong = 0, lost = 0;
    string secret, nonce, pin;
    wstring who;
    ULONGLONG until = 0, barred = 0;
    struct From { int wrong = 0; ULONGLONG shut = 0, at = 0; float left = 160; };
    std::map<uint32_t, From> from;
    std::function<void(int, const string&, const string&)> tell;

    void pair_new(ULONGLONG now) { secret = hexs(rnd(16)), st = PA_WAIT, until = now + 120000, nonce.clear(), pin.clear(), who.clear(), wrong = 0; } // the lock is held
    void pair_end() { st = PA_NONE, secret.clear(), pin.clear(), nonce.clear(); }
    void pair_yes() { // the person at the PC agrees
        if (st != PA_ASK) return;
        unsigned v;
        do { string r = rnd(4); memcpy(&v, r.data(), 4); } while (v >= 4294000000u); // every number is equally likely
        pin = fmt_(v % 1000000), st = PA_PIN;
    }
    static string fmt_(unsigned v) { char b[16]; sprintf_s(b, "%06u", v); return b; }
    static string mac_of(const string& key, const string& s) { return hexs(hmac(hmac(key, "mac"), s)); }

    Reply answer(const Req& r, uint32_t ip, ULONGLONG now) {
        std::lock_guard g(m);
        if (r.host != host) return {421, "host"}; // another name for this address: a website tries it
        if (from.size() > 64) std::erase_if(from, [&](auto& f) { return now > f.second.shut && now - f.second.at > 60000; });
        if (from.size() > 200) return {429, "busy"};
        auto& f = from[ip];
        f.left = std::min(160.f, f.left + (f.at ? (now - f.at) * .08f : 0)), f.at = now;
        if (f.left < 1 || now < f.shut) return {429, "slow"};
        f.left -= 1;
        auto bad = [&](const char* w) -> Reply { if (++f.wrong >= 8) f.shut = now + std::min(1800000ull, 60000ull << std::min(5, f.wrong - 8)); return {403, w}; };
        if (r.method == "GET") return r.path == "/" ? Reply{200, "", true} : Reply{404, ""};
        if (r.origin != "http://" + host || !r.ours) return {403, "origin"};
        if (r.path == "/hi") return r.body.empty() ? Reply{200, ses} : Reply{400, ""};
        auto w = words(r.body);
        if (r.path == "/pair") {
            if (w.size() != 3 || !is_hex(w[0], 32) || w[1].empty() || w[1].size() > 96 || !is_hex(w[1], 0) || !is_hex(w[2], 64)) return {400, ""};
            if (st == PA_NO && same(nonce, w[0])) return {403, "no"};
            if (now < barred) return {429, "slow"};
            if (st == PA_NONE || secret.empty() || (st == PA_WAIT && now > until)) return {403, "old"};
            if (!same(w[2], hexs(hmac(secret, "pair|" + w[0] + "|" + w[1])))) return bad("old");
            if (st == PA_WAIT) {
                string n;
                unhexs(w[1], n), nonce = w[0], who = tidy_name(wide(n)), st = PA_ASK, until = now + 90000;
                if (tell) tell(S_ASK, "", "");
            }
            if (!same(nonce, w[0])) return {403, "old"}; // the code is taken
            return now > until ? Reply{403, "old"} : Reply{200, st == PA_ASK ? "ask" : st == PA_PIN ? "pin" : "old"};
        }
        if (r.path == "/pin") {
            if (w.size() != 2 || !is_hex(w[0], 32) || !is_hex(w[1], 64)) return {400, ""};
            if (st != PA_PIN || now > until || !same(nonce, w[0])) return {403, st == PA_NO ? "no" : "old"};
            if (!same(w[1], hexs(hmac(secret, "pin|" + nonce + "|" + pin)))) {
                if (++wrong >= 3) st = PA_NO, ++lost, barred = now + std::min(1800000ull, 60000ull << std::min(5, lost - 1)), secret.clear(), pin.clear();
                if (tell) tell(S_WRONG, "", "");
                return bad(wrong >= 3 ? "no" : "wrong");
            }
            string token = rnd(32), id_ = hexs(rnd(8)), t = hexs(veil(hmac(secret, "tok|" + nonce + "|" + pin), "tok", token)), all = t + " " + id_;
            all += " " + hexs(hmac(secret, "tokmac|" + nonce + "|" + pin + "|" + t + "|" + id_));
            phones.push_back({id_, sha256("barq remote|" + token), who}), SecureZeroMemory(token.data(), token.size());
            pair_end(), st = PA_DONE, lost = 0, f.wrong = 0;
            if (tell) tell(S_PAIRED, id_, "");
            return {200, all};
        }
        if (r.path != "/do") return {404, ""};
        // id session count salt command signature
        if (w.size() != 6 || !is_hex(w[0], 16) || !is_hex(w[1], 32) || w[2].empty() || w[2].size() > 15 || w[2].find_first_not_of("0123456789") != string::npos || !is_hex(w[3], 16) || w[4].empty() || !is_hex(w[4], 0) || !is_hex(w[5], 64)) return {400, ""};
        auto p = std::find_if(phones.begin(), phones.end(), [&](auto& x) { return same(x.id, w[0]); });
        if (p == phones.end()) return bad("who");
        if (w[1] != ses) return {409, "s"}; // signed for an earlier time that Barq ran
        if (!same(w[5], mac_of(p->key, "do|" + ses + "|" + w[0] + "|" + w[2] + "|" + w[3] + "|" + w[4]))) return bad("sign");
        unsigned long long n = _strtoui64(w[2].c_str(), nullptr, 10);
        if (n <= p->n) return {409, "n " + std::to_string(p->n)}; // heard before
        p->n = n, p->seen = now, f.wrong = 0;
        string c, k = hmac(p->key, "key"), q = ses + "|" + w[2] + "|" + w[3];
        unhexs(w[4], c), c = veil(k, "do|" + q, c);
        if (tell) tell(S_DO, p->id, c);
        string d = hexs(veil(k, "re|" + q, state));
        return {200, d + " " + mac_of(p->key, "re|" + ses + "|" + w[0] + "|" + w[2] + "|" + w[3] + "|" + d)};
    }
};
}

// ================================================================ the answer as it goes out
static string css_, js_, csp_;
static string page_of(bool arab) {
    if (csp_.empty()) css_ = remote_css, js_ = remote_js, csp_ = "default-src 'none'; script-src 'sha256-" + b64(sha256(js_)) + "'; style-src 'sha256-" + b64(sha256(css_)) + "'; connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'";
    return string("<!doctype html><html lang=\"") + (arab ? "ar\" dir=\"rtl" : "en\" dir=\"ltr") + "\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width,initial-scale=1,viewport-fit=cover\"><title>Barq</title><style>" + css_ + "</style></head><body>" + remote_html + "<script>" + js_ + "</script></body></html>";
}
static string reply_text(const Reply& a, bool keep, bool arab) {
    string b = a.page ? page_of(arab) : a.body;
    const char* w = a.code == 200 ? "OK" : a.code == 400 ? "Bad Request" : a.code == 403 ? "Forbidden" : a.code == 404 ? "Not Found" : a.code == 409 ? "Conflict" : a.code == 429 ? "Too Many Requests" : "Misdirected Request";
    return "HTTP/1.1 " + std::to_string(a.code) + " " + w + "\r\nContent-Type: " + (a.page ? "text/html" : "text/plain") + "; charset=utf-8\r\nContent-Length: " + std::to_string(b.size()) + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nCross-Origin-Resource-Policy: same-origin\r\n"
        + (a.page ? "Content-Security-Policy: " + csp_ + "\r\n" : "") + (keep ? "" : "Connection: close\r\n") + "\r\n" + b;
}

// ================================================================ the server: one thread that sleeps until something arrives
namespace {
struct Server {
    Lan lan;
    SOCKET s = INVALID_SOCKET;
    HANDLE stop = CreateEventW(nullptr, TRUE, FALSE, nullptr), done = CreateEventW(nullptr, TRUE, FALSE, nullptr), ev = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    std::shared_ptr<Desk> d;
    bool arab = false;
    ~Server() { shut(), CloseHandle(stop), CloseHandle(done), CloseHandle(ev); }
    void shut() { if (s != INVALID_SOCKET) closesocket(s); s = INVALID_SOCKET; }
    bool open(int port) {
        if (!lan_start() || !lan.ok()) return false;
        s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        BOOL one = TRUE;
        setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (char*)&one, sizeof one);
        sockaddr_in a{AF_INET, htons((u_short)port)};
        a.sin_addr.s_addr = htonl(lan.ip); // this one address, never all of them
        return !bind(s, (sockaddr*)&a, sizeof a) && !listen(s, 8) && !WSAEventSelect(s, ev, FD_ACCEPT);
    }
    int port() { sockaddr_in a{}; int n = sizeof a; getsockname(s, (sockaddr*)&a, &n); return ntohs(a.sin_port); }
    bool near_(uint32_t ip) const { return (ip & lan.mask) == (lan.ip & lan.mask) && (home_ip(ip) || ip == 0x7f000001); }
    void run(std::function<void()> moved) {
        struct Con { SOCKET s; uint32_t ip; string in; ULONGLONG at; bool dead = false; };
        vector<Con> c;
        ULONGLONG looked = GetTickCount64();
        for (HANDLE h[2] = {stop, ev}; WaitForMultipleObjects(2, h, FALSE, c.empty() ? INFINITE : 1000) != WAIT_OBJECT_0;) {
            ResetEvent(ev);
            ULONGLONG now = GetTickCount64();
            sockaddr_in a{};
            int n = sizeof a;
            for (SOCKET q; (q = accept(s, (sockaddr*)&a, &n)) != INVALID_SOCKET; n = sizeof a) {
                uint32_t ip = ntohl(a.sin_addr.s_addr);
                if (moved && now - looked > 15000) { // Windows may have been told that this network is a public one
                    looked = now;
                    if (Lan l = lan_now(); !l.ok() || l.ip != lan.ip) { closesocket(q), ui(moved); for (auto& x : c) closesocket(x.s); return; }
                }
                if (!near_(ip) || c.size() >= 16 || std::count_if(c.begin(), c.end(), [&](auto& x) { return x.ip == ip; }) >= 8) { closesocket(q); continue; }
                int room = 65536;
                BOOL one = TRUE;
                setsockopt(q, SOL_SOCKET, SO_SNDBUF, (char*)&room, sizeof room), setsockopt(q, IPPROTO_TCP, TCP_NODELAY, (char*)&one, sizeof one);
                WSAEventSelect(q, ev, FD_READ | FD_CLOSE), c.push_back({q, ip, "", now});
            }
            for (auto& x : c) {
                char b[4096];
                int got;
                while (!x.dead && (got = recv(x.s, b, sizeof b, 0)) != 0) {
                    if (got < 0) { if (WSAGetLastError() != WSAEWOULDBLOCK) x.dead = true; break; }
                    if (x.in.empty()) x.at = now;
                    x.in.append(b, got);
                    if (x.in.size() > HEAD + BODY + 4096) { x.dead = true; break; }
                }
                if (!x.dead && !got) x.dead = true; // the other side has closed; what it still wanted is of no use to it
                Req r;
                for (int k; !x.dead && !x.in.empty() && (k = req_read(x.in, r)) != MORE;) {
                    Reply p = k == BAD ? Reply{400, ""} : d->answer(r, x.ip, now);
                    bool keep = k == GOOD && r.keep && p.code < 429 && p.code != 421;
                    string o = reply_text(p, keep, arab);
                    if (send(x.s, o.data(), (int)o.size(), 0) != (int)o.size()) x.dead = true;
                    if (!keep) shutdown(x.s, SD_SEND), x.dead = true;
                    x.at = now;
                }
                if (now - x.at > (x.in.empty() ? 30000ull : 4000ull)) x.dead = true; // nobody may hold a line by saying nothing
            }
            std::erase_if(c, [](auto& x) { return x.dead && (closesocket(x.s), true); });
        }
        for (auto& x : c) closesocket(x.s);
    }
};
}

// ================================================================ on the PC
enum { OFF_, RUNS_, STARTS_, NO_NET, PUBLIC_, TAKEN, RESTS_ };
static std::shared_ptr<Desk> desk;
static std::shared_ptr<Server> srv;
static Lan lan;
static int state_ = OFF_, turn_ = 0;
static bool locked_ = false, loaded = false;
static vector<Phone> phones; // for the settings and the window; desk has its own
static ULONGLONG seen_ = 0;
static wstring seen_who;
namespace { struct RemoteWin; }
static RemoteWin* win = nullptr;
static void win_touch();
static int port_() { return std::clamp((int)cfg.f("remote.port", 48210), 1024, 65535); }
static wstring file_() { return data_dir() + L"\\phones.txt"; }

static void phones_load() {
    if (loaded) return;
    loaded = true, phones.clear();
    for (auto& l : split(wide(read_file(file_())), L'\n')) {
        auto f = split(trim(l), L'\t');
        string raw, key;
        if (f.size() != 4 || !is_hex(utf8(f[0]), 16) || !unhexs(utf8(f[2]), raw) || !unlocked(raw, key) || key.size() != 32) continue;
        phones.push_back({utf8(f[0]), key, f[3], _wtoi(f[1].c_str())});
    }
}
static void phones_save() {
    string o;
    for (auto& p : phones) o += p.id + "\t" + std::to_string(p.day) + "\t" + hexs(locked_up(p.key)) + "\t" + utf8(p.name) + "\n";
    if (o.empty()) DeleteFileW(file_().c_str()); else write_file(file_(), o);
}
static bool may(const char* k) { return cfg.b(k, strcmp(k, "remote.touch") && strcmp(k, "remote.power")); }
static void state_write() { // what a phone gets to know
    if (!desk) return;
    auto flat = [](wstring s, size_t n) { s = s.substr(0, n); for (auto& c : s) if (c == L'|' || c < 32) c = L' '; return utf8(s); };
    wchar_t pc[64]{};
    DWORD n = 64;
    GetComputerNameW(pc, &n);
    int g = (int)may("remote.sound") | may("remote.media") << 1 | may("remote.keys") << 2 | may("remote.touch") << 3 | may("remote.power") << 4;
    bool song = media.any && may("remote.media");
    string s = std::to_string((int)std::lround(sound.vol * 100)) + "|" + (sound.mute ? "1" : "0") + "|" + (media.playing ? "1" : "0") + "|" + (song ? "1" : "0") + "|" + std::to_string(off_left()) + "|" + std::to_string(g) + "|" + flat(pc, 32) + "\n" + (song ? flat(media.title, 120) + "\n" + flat(media.artist, 120) : "\n");
    std::lock_guard l(desk->m);
    desk->state = s;
}
static void mouse_(DWORD f, int x, int y, int d) {
    INPUT i{INPUT_MOUSE};
    i.mi.dwFlags = f, i.mi.dx = x, i.mi.dy = y, i.mi.mouseData = (DWORD)d;
    SendInput(1, &i, sizeof i);
}
struct Wish { enum { NONE, STATE, VOL, MUTE, PLAY, NEXT, PREV, KEY, MOVE, CLICK_, SCROLL, TEXT, LOCK, SLEEP, OFF, ON } what = NONE; int a = 0, b = 0; wstring t; const char* needs = nullptr; };
static Wish wish_read(const string& c) { // only what is in this list
    Wish w;
    size_t p = c.find(' ');
    string k = c.substr(0, p), r = p == string::npos ? "" : c.substr(p + 1);
    int a = 0, b = 0, used = 0;
    auto is = [&](const char* n, int what, const char* needs) { if (k == n && r.empty()) w.what = (decltype(w.what))what, w.needs = needs; };
    is("st", Wish::STATE, nullptr), is("mute", Wish::MUTE, "remote.sound"), is("play", Wish::PLAY, "remote.media"), is("next", Wish::NEXT, "remote.media"), is("prev", Wish::PREV, "remote.media");
    is("lock", Wish::LOCK, "remote.power"), is("sleep", Wish::SLEEP, "remote.power"), is("off", Wish::OFF, "remote.power"), is("on", Wish::ON, nullptr); // anybody may say that it stays on
    if (k == "vol" && r.size() < 4 && sscanf_s(r.c_str(), "%d%n", &a, &used) == 1 && used == (int)r.size() && a >= 0 && a <= 100) w = {Wish::VOL, a, 0, L"", "remote.sound"};
    if ((k == "mv" || k == "sc") && r.size() < 16 && sscanf_s(r.c_str(), k == "mv" ? "%d %d%n" : "%d%n", &a, k == "mv" ? &b : &used, &used) >= 1 && used == (int)r.size()) w = {k == "mv" ? Wish::MOVE : Wish::SCROLL, std::clamp(a, -600, 600), std::clamp(b, -600, 600), L"", "remote.touch"};
    if (k == "cl" && (r == "l" || r == "r")) w = {Wish::CLICK_, r == "r", 0, L"", "remote.touch"};
    static const std::pair<const char*, int> keys[] = {{"up", VK_UP}, {"down", VK_DOWN}, {"left", VK_LEFT}, {"right", VK_RIGHT}, {"enter", VK_RETURN}, {"esc", VK_ESCAPE}, {"space", VK_SPACE}, {"f11", VK_F11}, {"back", VK_BACK}};
    if (k == "key") for (auto& [n, v] : keys) if (r == n) w = {Wish::KEY, v, 0, L"", v == VK_BACK ? "remote.touch" : "remote.keys"};
    if (k == "tx" && !r.empty() && r.size() <= 800) {
        for (wchar_t x : wide(r)) if (x >= 32 && x != 127 && w.t.size() < 200) w.t += x; // letters only: neither Enter nor Tab can hide in it
        if (!w.t.empty()) w.what = Wish::TEXT, w.needs = "remote.touch";
    }
    return w;
}
static void wish_do(const Wish& w) {
    if (w.what == Wish::NONE || (w.needs && !may(w.needs))) return;
    if (w.what == Wish::OFF) return off_in(1, 3);
    if (w.what == Wish::ON) return off_cancel();
    if (w.what != Wish::STATE && only_said(fmt(L"remote %d %d %d ", (int)w.what, w.a, w.b) + w.t)) return;
    static const WORD ext = KEYEVENTF_EXTENDEDKEY;
    switch (w.what) {
    case Wish::VOL: if (sound.mute && w.a) set_mute(false); return set_volume(w.a / 100.f);
    case Wish::MUTE: return set_mute(!sound.mute);
    case Wish::PLAY: return media_cmd(0);
    case Wish::NEXT: return media_cmd(1);
    case Wish::PREV: return media_cmd(-1);
    case Wish::KEY: {
        INPUT i[2]{{INPUT_KEYBOARD}, {INPUT_KEYBOARD}};
        for (auto& x : i) x.ki.wVk = (WORD)w.a, x.ki.wScan = (WORD)MapVirtualKeyW(w.a, MAPVK_VK_TO_VSC), x.ki.dwFlags = w.a >= VK_LEFT && w.a <= VK_DOWN ? ext : 0;
        i[1].ki.dwFlags |= KEYEVENTF_KEYUP;
        SendInput(2, i, sizeof *i);
        return;
    }
    case Wish::MOVE: return mouse_(MOUSEEVENTF_MOVE, w.a, w.b, 0);
    case Wish::SCROLL: return mouse_(MOUSEEVENTF_WHEEL, 0, 0, w.a);
    case Wish::CLICK_: mouse_(w.a ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN, 0, 0, 0); return mouse_(w.a ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP, 0, 0, 0);
    case Wish::TEXT: {
        vector<INPUT> v;
        for (wchar_t c : w.t) for (DWORD up : {0ul, (DWORD)KEYEVENTF_KEYUP}) { INPUT i{INPUT_KEYBOARD}; i.ki.wScan = c, i.ki.dwFlags = KEYEVENTF_UNICODE | up; v.push_back(i); }
        SendInput((UINT)v.size(), v.data(), sizeof(INPUT));
        return;
    }
    case Wish::LOCK: return power(0);
    case Wish::SLEEP: return power(1);
    default: return;
    }
}
static void heard(int what, const string& who, const string& cmd) { // on the UI thread
    if (!srv) return;
    if (what == S_PAIRED) {
        { std::lock_guard g(desk->m); phones = desk->phones; }
        if (phones.empty()) return;
        SYSTEMTIME t = today();
        phones.back().day = t.wYear * 10000 + t.wMonth * 100 + t.wDay;
        { std::lock_guard g(desk->m); if (!desk->phones.empty()) desk->phones.back().day = phones.back().day; }
        phones_save(), settings_touch();
        note_say({L"", 0xE8EA, fmt(T(L"\"%s\" is a remote now", L"\u202B\"%s\" صار ريموت\u202C"), phones.back().name.c_str()), T(L"What it may do is in the settings", L"شو مسموحله: من الإعدادات"), {0, 0, 0, 0}, true, [] { settings_open(L"devices"); }}, 4000);
    }
    if (what == S_DO) {
        bool fresh = GetTickCount64() - seen_ > 9000 || !seen_;
        for (auto& p : phones) if (p.id == who) seen_who = p.name;
        seen_ = GetTickCount64(), wish_do(wish_read(cmd));
        ui(state_write); // after what it has changed
        if (fresh) state_write(), island_touch_all(), win_touch();
        return;
    }
    win_touch();
}
static void srv_stop() { if (srv) SetEvent(srv->stop), WaitForSingleObject(srv->done, 1000), srv = nullptr; ++turn_; if (seen_) seen_ = 0, island_touch_all(); } // waited for: the port is free again
static void remote_sync() {
    phones_load();
    bool want = cfg.b("remote.on", false) && !demo;
    if (!want || locked_ || (!win && phones.empty())) { // no phone, no window: nobody to listen to
        srv_stop(), desk = nullptr, state_ = !want ? OFF_ : RESTS_, win_touch(), settings_touch();
        return;
    }
    if (srv || state_ == STARTS_) return;
    state_ = STARTS_;
    bg([t = ++turn_, port = port_()] {
        Lan l = lan_now();
        auto s = std::make_shared<Server>();
        s->lan = l;
        bool open_ = false;
        for (int i = 0; i < 4 && l.ok() && !open_; ++i) { if (i) s->shut(), Sleep(600); open_ = s->open(port); } // connections from a moment ago may still hold it
        ui([l, t, s, open_, port] {
            if (t != turn_) return;
            lan = l, state_ = !l.ip ? NO_NET : l.open_ ? PUBLIC_ : TAKEN;
            s->arab = ar;
            if (open_) {
                desk = std::make_shared<Desk>(), desk->phones = phones, desk->host = utf8(ip_text(l.ip)) + ":" + std::to_string(port);
                desk->tell = [t](int what, const string& who, const string& cmd) { ui([=] { if (t == turn_) heard(what, who, cmd); }); };
                if (win) desk->pair_new(GetTickCount64());
                s->d = desk, srv = s, state_ = RUNS_, state_write();
                std::thread([s] {
                    HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
                    s->run([] { near_net(); });
                    s->shut(), SetEvent(s->done);
                    if (SUCCEEDED(hr)) CoUninitialize();
                }).detach();
            }
            win_touch(), settings_touch();
        });
    });
}
static void again() { srv_stop(), desk = nullptr, state_ = OFF_, remote_sync(); }
void remote_net() { if (state_ != OFF_ && state_ != RESTS_) again(); }
void remote_changed(const string& k) { if (k.empty() || k == "remote.on" || k == "remote.port") again(); else if (k.rfind("remote.", 0) == 0) state_write(); }
void remote_tick(bool locked) {
    if (locked != locked_) locked_ = locked, remote_sync();
    if (!seen_) return;
    state_write();
    if (GetTickCount64() - seen_ > 9000) seen_ = 0, island_touch_all(), win_touch();
}
void remote_end() { srv_stop(); }
bool remote_wants() { return cfg.b("remote.on", false); }
static void phone_drop(const string& i) {
    std::erase_if(phones, [&](auto& p) { return p.id == i; }), phones_save();
    if (desk) { std::lock_guard g(desk->m); std::erase_if(desk->phones, [&](auto& p) { return p.id == i; }); }
    settings_touch(), win_touch();
    if (phones.empty() && !win) remote_sync();
}
static const wchar_t* why() {
    switch (state_) {
    case RUNS_: return T(L"Ready on this network", L"جاهز على هالشبكة");
    case STARTS_: return T(L"One moment...", L"لحظة...");
    case NO_NET: return T(L"This PC is not on a home network now", L"الجهاز مش على شبكة بيت هسا");
    case PUBLIC_: return T(L"Windows calls this network public, so Barq stays closed here", L"الويندوز معتبر هالشبكة عامة، فبرق بضل مسكّر هون");
    case TAKEN: return T(L"Another program uses its port", L"برنامج ثاني ماخذ المنفذ تبعه");
    case RESTS_: return T(L"No port is open: there is no phone yet", L"ما في منفذ مفتوح: لسا ما في موبايل");
    }
    return T(L"Off. No port is open", L"مطفي. وما في منفذ مفتوح");
}
float remote_mark(Surface* s, float right, float cy, float a) { // in the island while a phone is connected
    if (!seen_) return 0;
    if (!s) return 32;
    Rc r{right - 30, cy - 11, 28, 22};
    uint64_t k = id("remmark");
    s->fill(r, 11, fade(th.accent, (.25f + .2f * s->hov(k)) * a)), s->glyph(0xE8EA, r, 12.5f, fade(th.accent, a));
    s->hit(k, r, [](const Ev&) { remote_open(); }, CLICK, seen_who + T(L" is connected as a remote", L" موصول كريموت"));
    return 32;
}

// ================================================================ the window
static const wchar_t* honest() { return T(L"The page travels as plain HTTP inside your Wi-Fi. Commands are covered and signed, so listening does not help anybody. Somebody who controls the Wi-Fi itself could change the page: use it only at home.",
    L"الصفحة بتوصل HTTP عادي جوّا الواي فاي تبعك. الأوامر مغطّاة وموقّعة، فاللي بيتنصّت ما بيستفيد. بس اللي مسيطر على الواي فاي نفسه بيقدر يغيّر الصفحة: استعمله بالبيت بس."); }
namespace {
struct RemoteWin : WinFrame {
    RemoteWin() : WinFrame(0xE8EA, T(L"Phone as a remote", L"الموبايل ريموت")) {}
    void closed() override { // no pairing without the window
        dead = true;
        if (win != this) return;
        win = nullptr;
        if (desk) { std::lock_guard g(desk->m); desk->pair_end(); }
        remote_sync();
    }
    void paint() override {
        Rc r = frame_();
        int st = PA_NONE, wrong = 0;
        wstring who, pin;
        string url;
        ULONGLONG now = GetTickCount64(), barred = 0;
        if (demo) st = PA_WAIT, url = "http://192.168.1.20:48210/#0123456789abcdef0123456789abcdef";
        if (desk) {
            std::lock_guard g(desk->m);
            if ((desk->st == PA_WAIT || desk->st == PA_ASK || desk->st == PA_PIN) && now > desk->until) desk->pair_new(now);
            st = desk->st, who = desk->who, pin = wide(desk->pin), wrong = desk->wrong, barred = desk->barred, url = "http://" + desk->host + "/#" + desk->secret;
        }
        bool run_ = demo || state_ == RUNS_;
        const float qs = 250;
        Rc q{r.x, r.y + 4, qs, qs}, t{r.x + qs + 24, r.y + 4, r.w - qs - 24, qs};
        auto line = [&](float& y, const wstring& s_, float size, Col c, int wgt = 400, float h_ = 44) { text(s_, {t.x, y, t.w, h_}, size, c, LEFT, wgt, TF_WRAP | TF_TOP), y += h_ + 4; };
        float y = t.y;
        if (!run_) {
            fill(q, 16 * th.radius, th.fill), glyph(0xE8EA, q, 64, fade(th.dim, .5f));
            line(y, why(), 17, th.text, 650, 52);
            if (state_ == PUBLIC_) {
                line(y, T(L"If this is your home, say so in Windows: network properties, private.", L"إذا هاي شبكة بيتك، احكي هيك للويندوز: خصائص الشبكة، خاصة."), 13.5f, th.dim, 400, 44);
                button(id("rnet"), {t.x, y, 220, 38}, 0xE774, T(L"Network settings", L"إعدادات الشبكة"), [] { run(L"ms-settings:network"); });
            } else if (state_ == OFF_) {
                line(y, T(L"A small page on your phone, only at home on the same Wi-Fi. No app, no account, nothing goes over the internet.", L"صفحة صغيرة على موبايلك، بس بالبيت على نفس الواي فاي. بدون تطبيق ولا حساب، وما بيطلع إشي على النت."), 13.5f, th.dim, 400, 62);
                button(id("ron"), {t.x, y, 220, 40}, 0xE7E8, T(L"Switch it on", L"شغّله"), [] { cfg.set("remote.on", true); }, true);
                y += 48, line(y, T(L"The firewall of Windows will ask once. Allow private networks only.", L"جدار حماية الويندوز رح يسأل مرة. اسمح للشبكات الخاصة بس."), 12.5f, th.dim);
            } else if (state_ == NO_NET || state_ == TAKEN) button(id("rtry"), {t.x, y, 160, 38}, 0xE72C, T(L"Try again", L"جرّب كمان مرة"), [] { again(); });
        } else if (st == PA_WAIT) {
            qr_paint(*this, q, url);
            line(y, T(L"Point the camera of the phone at the code", L"وجّه كاميرا الموبايل على الرمز"), 17, th.text, 650, 48);
            const wchar_t* steps[] = {T(L"The phone is on the same Wi-Fi as this PC.", L"الموبايل على نفس واي فاي الجهاز."), T(L"Open the link that the camera finds.", L"افتح الرابط اللي بتلاقيه الكاميرا."), T(L"Say yes here, and type the digits on the phone.", L"وافق من هون، واكتب الأرقام على الموبايل.")};
            for (int i = 0; i < 3; ++i) {
                fill({t.x, y + 1, 24, 24}, 12, th.fill2), text(fmt(L"%d", i + 1), {t.x, y + 1, 24, 23}, 12.5f, th.text, CENTER, 700);
                text(steps[i], {t.x + 34, y + 2, t.w - 34, 40}, 13.5f, th.text, LEFT, 400, TF_WRAP | TF_TOP), y += 42;
            }
            text(T(L"The code works once, for two minutes. Then there is a new one.", L"الرمز بيشتغل مرة وحدة، لدقيقتين. وبعدها بيطلع واحد جديد."), {t.x, t.b() - 40, t.w, 40}, 12.5f, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
        } else if (st == PA_ASK) {
            fill(q, 16 * th.radius, th.fill), glyph(0xE8EA, q, 72, th.accent);
            line(y, fmt(T(L"\"%s\" wants to control this PC", L"\u202B\"%s\" بده يتحكم بهالجهاز\u202C"), who.c_str()), 19, th.text, 700, 56);
            line(y, T(L"Is that your phone? Only say yes when you have just scanned the code yourself.", L"هاد موبايلك؟ وافق بس إذا أنت هسا صوّرت الرمز."), 13.5f, th.dim, 400, 48);
            button(id("ryes"), {t.x, y, 150, 42}, 0xE73E, T(L"Allow it", L"اسمحله"), [] { if (desk) { std::lock_guard g(desk->m); desk->pair_yes(); } win_touch(); }, true);
            button(id("rno"), {t.x + 160, y, 120, 42}, 0xE711, T(L"No", L"لا"), [] { if (desk) { std::lock_guard g(desk->m); desk->st = PA_NO, desk->secret.clear(); } win_touch(); });
        } else if (st == PA_PIN) {
            fill(q, 16 * th.radius, th.fill);
            text(pin.substr(0, 3), {q.x, q.y + 40, q.w, 84}, 66, th.accent, CENTER, 700), text(pin.substr(3), {q.x, q.y + 122, q.w, 84}, 66, th.accent, CENTER, 700);
            line(y, T(L"Type these digits on the phone", L"اكتب هالأرقام على الموبايل"), 19, th.text, 700, 56);
            line(y, wrong ? fmt(T(L"That was wrong. %d tries left.", L"مش صح. ضايل %d محاولات."), 3 - wrong) : wstring(T(L"The upper three first.", L"الثلاث اللي فوق أول.")), 13.5f, wrong ? rgb(0xf5a524) : th.dim, wrong ? 650 : 400);
        } else {
            bool no = st == PA_NO;
            fill(q, 16 * th.radius, th.fill), glyph(no ? 0xE711 : 0xE73E, q, 64, no ? rgb(0xf5a524) : rgb(0x34c77b));
            line(y, no ? T(L"Nothing was connected", L"ما انربط إشي") : T(L"The phone is connected", L"الموبايل انربط"), 19, th.text, 700, 34);
            if (no && now < barred) line(y, fmt(T(L"Three wrong tries. The next one is possible in %d s.", L"ثلاث محاولات غلط. الجاي بعد %d ثانية."), (int)((barred - now) / 1000) + 1), 13.5f, th.dim);
            else button(id("rnew"), {t.x, y + 6, 200, 40}, 0xED14, no ? T(L"Show a new code", L"اعرض رمز جديد") : T(L"Add another phone", L"أضف موبايل ثاني"), [] { if (desk) { std::lock_guard g(desk->m); desk->pair_new(GetTickCount64()); } win_touch(); }, no);
        }
        y = q.b() + 16;
        Rc list{r.x, y, r.w, r.b() - 58 - y};
        size_t from = hits.size();
        clip(list);
        float ry = list.y - scroll;
        for (auto& p : phones) {
            Rc a{list.x, ry, list.w, 46};
            bool on = seen_ && p.name == seen_who;
            fill(a, 13 * th.radius, th.fill), glyph(0xE8EA, {a.x + 12, a.y, 24, a.h}, 16, on ? rgb(0x34c77b) : th.accent), text(p.name, {a.x + 46, a.y, a.w - 260, a.h - 1}, 14, th.text, LEFT, 600);
            text(on ? wstring(T(L"connected", L"موصول")) : p.day ? fmt(T(L"since %d/%d/%d", L"من %d/%d/%d"), p.day % 100, p.day / 100 % 100, p.day / 10000) : L"", {a.r() - 220, a.y, 160, a.h - 1}, 12.5f, th.dim, RIGHT);
            iconbtn(id("rphone", std::hash<string>()(p.id)), {a.r() - 42, a.cy() - 16, 32, 32}, 0xE711, [i = p.id] { phone_drop(i); }, T(L"This phone may no longer do anything", L"هالموبايل ما عاد يقدر يعمل إشي"), 11);
            ry += 52;
        }
        most = std::max(0.f, phones.size() * 52.f - list.h), scroll = std::min(scroll, most);
        unclip(), trim_hits(from, list), bar_(list, scroll);
        text(honest(), {r.x, r.b() - 50, r.w, 52}, 12, th.dim, LEFT, 400, TF_WRAP | TF_TOP);
    }
};
}
static void win_touch() { if (win) win->touch(); }
void remote_open() {
    if (!win) {
        win = new RemoteWin, win->start(720, 520, T(L"Phone as a remote", L"الموبايل ريموت"));
        if (desk) { std::lock_guard g(desk->m); desk->pair_new(GetTickCount64()); }
        SetTimer(host, T_PAIR, 1000, [](HWND h, UINT, UINT_PTR i, DWORD) { if (win) win->touch(); else KillTimer(h, i); }); // the code gets old, the waiting ends
        if (state_ == NO_NET || state_ == PUBLIC_ || state_ == TAKEN) again(); else remote_sync();
    }
    win->show(true), activate(win->h);
}
void remote_rows(Surface& u, Rows& s) {
    phones_load();
    s.head(T(L"Phone as a remote", L"الموبايل ريموت"));
    s.sw(T(L"The phone controls this PC", L"الموبايل يتحكم بهالجهاز"), T(L"On the same Wi-Fi, without an app. Off means no port is open", L"على نفس الواي فاي وبدون تطبيق. مطفي يعني ما في منفذ مفتوح"), "remote.on", false);
    if (!cfg.b("remote.on", false)) return;
    Rc r = s.row(why(), phones.empty() ? wstring(T(L"No phone yet", L"لسا ما في موبايل")) : phones.size() == 1 ? phones[0].name : fmt(T(L"%d phones", L"%d موبايلات"), (int)phones.size()), 58, 180, 0xE8EA);
    u.button(id("ropen"), {r.r() - 156, r.cy() - 18, 144, 36}, 0, T(L"Phones", L"الموبايلات"), [] { remote_open(); }, true);
    s.sw(T(L"Volume", L"مستوى الصوت"), L"", "remote.sound", true);
    s.sw(T(L"Music, with the name of the song", L"الموسيقى، مع اسم الأغنية"), L"", "remote.media", true);
    s.sw(T(L"A few keys", L"كم زر"), T(L"Arrows, Enter, Esc, space, F11: for films and slides", L"الأسهم و Enter و Esc والمسافة و F11: للأفلام والعروض"), "remote.keys", true);
    s.sw(T(L"Touchpad and typing", L"لوحة لمس وكتابة"), T(L"Then a phone can do everything that you can do with the mouse", L"هيك الموبايل بيقدر يعمل كل إشي بتقدر تعمله بالماوس"), "remote.touch", false);
    s.sw(T(L"Lock, sleep and shut down", L"قفل وسكون وإطفاء"), T(L"Shutting down waits a minute, and can be called off on both", L"الإطفاء بيستنى دقيقة، وبينلغى من الجهتين"), "remote.power", false);
    u.text(honest(), {s.x + 4, s.y, s.w - 8, 54}, 12, th.dim, LEFT, 400, TF_WRAP | TF_TOP), s.y += 60;
}

// ================================================================ the check
static string cmd_pack(const string& key, const string& ses, const string& id_, const string& n, const string& salt, const string& cmd) { // as the page does it
    string d = hexs(veil(hmac(key, "key"), "do|" + ses + "|" + n + "|" + salt, cmd));
    return id_ + " " + ses + " " + n + " " + salt + " " + d + " " + hexs(hmac(hmac(key, "mac"), "do|" + ses + "|" + id_ + "|" + n + "|" + salt + "|" + d));
}
bool selftest_remote() {
    auto twice = [](const char* s, int n) { string o; while (n--) o += s; return o; };
    // the same bytes as the JavaScript of the page makes
    bool ok = cmd_pack(string(32, 7), twice("ab", 16), twice("cd", 8), "5", twice("01", 8), "tx مرحبا") == twice("cd", 8) + " " + twice("ab", 16) + " 5 " + twice("01", 8) + " 6fa757208175c44d3179238c5a a7e7e9d4672b033cd50d8a14cad1f33a09e2d09ad13105b806291428cc607193";
    // the parser
    const string H = "Host: 10.0.0.2:48210\r\n", O = H + "Origin: http://10.0.0.2:48210\r\nX-Barq: 1\r\n";
    auto one = [](string s) { Req r; return req_read(s, r); };
    ok &= one("GET / HTTP/1.1\r\n" + H + "\r\n") == GOOD && one("GET / HTTP/1.1\r\n" + H) == MORE && one("POST /do HTTP/1.1\r\n" + O + "Content-Length: 3\r\n\r\nab") == MORE && one("POST /do HTTP/1.1\r\n" + O + "Content-Length: 3\r\n\r\nabc") == GOOD;
    for (const char* b : {"GET /../x HTTP/1.1\r\n", "GET /a.txt HTTP/1.1\r\n", "GET /%2e HTTP/1.1\r\n", "GET /?a HTTP/1.1\r\n", "GET / HTTP/1.0\r\n", "GET / HTTP/1.1 \r\n", "GET  / HTTP/1.1\r\n", "get / HTTP/1.1\r\n", "OPTIONS /do HTTP/1.1\r\n", "PUT / HTTP/1.1\r\n", "GET http://x/ HTTP/1.1\r\n", "GET C:\\ HTTP/1.1\r\n", "GET /aaaaaaaaaaaaaaaaaaaa HTTP/1.1\r\n", "\r\n"}) ok &= one(b + H + "\r\n") == BAD;
    for (const char* b : {"Host: x\r\n", "Content-Length: 1\r\n", "Content-Length: -1\r\n", "Transfer-Encoding: chunked\r\n", " folded: x\r\n", "bad name: x\r\n", ": x\r\n", "nothing\r\n", "a: \x01\r\n", "a: b\nc\r\n", "Expect: 100-continue\r\n"}) ok &= one("GET / HTTP/1.1\r\n" + H + b + "\r\n") == BAD;
    ok &= one("POST /do HTTP/1.1\r\n" + O + "\r\n") == BAD && one("POST /do HTTP/1.1\r\n" + O + "Content-Length: 2049\r\n\r\n") == BAD && one("POST /do HTTP/1.1\r\n" + O + "Content-Length: 3\r\nContent-Length: 3\r\n\r\nabc") == BAD && one(string(5000, 'a')) == BAD && one("GET / HTTP/1.1\r\n\r\n") == BAD;
    string two = "GET / HTTP/1.1\r\n" + H + "\r\nGET /x HTTP/1.1\r\n" + H + "\r\n";
    Req r;
    ok &= req_read(two, r) == GOOD && r.path == "/" && req_read(two, r) == GOOD && r.path == "/x" && two.empty();

    // a phone comes in
    Desk d;
    string got;
    int asks = 0, told = 0;
    d.host = "10.0.0.2:48210", d.state = "42|0", d.tell = [&](int w, const string&, const string& c) { if (w == S_ASK) ++asks; if (w == S_DO) got = c, ++told; };
    ULONGLONG now = 1000000;
    uint32_t ip = 0x0a000005;
    auto post = [&](const string& p, const string& b, const string& host_ = "10.0.0.2:48210", const string& origin = "http://10.0.0.2:48210", bool ours = true) { now += 50; return d.answer({"POST", p, host_, origin, ours, true, b}, ip, now); };
    ok &= d.answer({"GET", "/", "10.0.0.2:48210"}, ip, now).page && d.answer({"GET", "/do", "10.0.0.2:48210"}, ip, now).code == 404 && d.answer({"GET", "/", "evil.example:48210"}, ip, now).code == 421;
    ok &= post("/hi", "").body == d.ses && post("/hi", "", "evil.example").code == 421 && post("/hi", "", d.host, "http://evil.example").code == 403 && post("/hi", "", d.host, "").code == 403 && post("/hi", "", d.host, "http://" + d.host, false).code == 403;
    string nonce = twice("5a", 16), name = hexs("Phone\xE2\x80\xAE\n"), secret;
    auto pair_ = [&](const string& s, const string& n) { return post("/pair", n + " " + name + " " + hexs(hmac(s, "pair|" + n + "|" + name))); };
    auto pin_ = [&](const string& p) { return post("/pin", nonce + " " + hexs(hmac(secret, "pin|" + nonce + "|" + p))); };
    ok &= pair_(twice("00", 16), nonce).body == "old"; // nobody is waiting for a phone
    d.pair_new(now), secret = d.secret;
    ok &= secret.size() == 32 && pair_(twice("00", 16), nonce).code == 403 && d.st == PA_WAIT && pin_("000000").code == 403;
    ok &= pair_(secret, nonce).body == "ask" && d.who == L"Phone" && asks == 1 && pair_(secret, twice("77", 16)).body == "old" && pin_("000000").code == 403 && d.phones.empty();
    d.pair_yes();
    string right = d.pin, not_ = right == "123456" ? "123457" : "123456";
    ok &= right.size() == 6 && pair_(secret, nonce).body == "pin" && pin_(not_).body == "wrong" && pin_(not_).body == "wrong" && pin_(not_).body == "no" && pin_(right).code != 200 && d.phones.empty(); // three times and out
    d.pair_new(now);
    ok &= pair_(d.secret, nonce).code == 429; // and then one waits
    now += 61000, d.pair_new(now), secret = d.secret, nonce = twice("5b", 16);
    ok &= pair_(secret, nonce).body == "ask", d.pair_yes(), right = d.pin;
    auto w = words(pin_(right).body);
    ok &= w.size() == 3 && d.phones.size() == 1 && d.st == PA_DONE && d.secret.empty() && pin_(right).code == 403;
    if (!ok) return false;
    string token;
    unhexs(w[0], token), token = veil(hmac(secret, "tok|" + nonce + "|" + right), "tok", token);
    string key = sha256("barq remote|" + token), salt = twice("01", 8);
    ok &= same(w[2], hexs(hmac(secret, "tokmac|" + nonce + "|" + right + "|" + w[0] + "|" + w[1]))) && d.phones[0].key == key && d.phones[0].id == w[1];
    auto go = [&](const string& n, const string& c, const string& k, const string& i) { return post("/do", cmd_pack(k, d.ses, i, n, salt, c)); };
    Reply a = go("1", "vol 30", key, w[1]);
    auto x = words(a.body);
    string back;
    ok &= a.code == 200 && got == "vol 30" && told == 1 && x.size() == 2 && x[1] == hexs(hmac(hmac(key, "mac"), "re|" + d.ses + "|" + w[1] + "|1|" + salt + "|" + x[0])) && unhexs(x[0], back) && veil(hmac(key, "key"), "re|" + d.ses + "|1|" + salt, back) == "42|0";
    ok &= go("1", "vol 30", key, w[1]).body == "n 1" && go("0", "off", key, w[1]).code == 409 && go("5", "mute", key, w[1]).code == 200 && go("3", "off", key, w[1]).body == "n 5" && told == 2; // nothing works twice, nothing old
    string c = cmd_pack(key, d.ses, w[1], "9", salt, "off"), e = c;
    e[e.find(" 9 ") + 1] = '8';
    ok &= post("/do", e).code == 403 && post("/do", cmd_pack(rnd(32), d.ses, w[1], "9", salt, "off")).code == 403 && go("9", "off", key, twice("ee", 8)).body == "who" && post("/do", cmd_pack(key, twice("ab", 16), w[1], "99", salt, "off")).body == "s" && told == 2;
    for (int i = 0; i < 12; ++i) post("/do", cmd_pack(rnd(32), d.ses, w[1], "9", salt, "off"));
    ok &= post("/do", c).code == 429 && d.answer({"GET", "/", d.host}, 0x0a000006, now).code == 200; // too many wrong ones: this address waits, others do not
    now += 1900000;
    ok &= post("/do", c).code == 200 && got == "off";
    int slow = 0;
    for (int i = 0; i < 400; ++i) slow += d.answer({"POST", "/hi", d.host, "http://" + d.host, true}, ip, now).code == 429;
    ok &= slow > 200;
    // what a command may be
    auto is = [](const char* s) { return wish_read(s).what; };
    ok &= is("vol 30") == Wish::VOL && is("vol 101") == Wish::NONE && is("vol -1") == Wish::NONE && is("vol 3x") == Wish::NONE && is("vol") == Wish::NONE && is("mv -3 4") == Wish::MOVE && wish_read("mv 99999 0").a == 600 && is("mv 1") == Wish::NONE && is("mv 1 2 3") == Wish::NONE && is("sc 40") == Wish::SCROLL && is("cl l") == Wish::CLICK_ && is("cl x") == Wish::NONE;
    ok &= is("key f11") == Wish::KEY && is("key lwin") == Wish::NONE && is("key 91") == Wish::NONE && is("run calc") == Wish::NONE && is("off now") == Wish::NONE && is("") == Wish::NONE && wish_read("tx a\r\nb\tc\x1b").t == L"abc" && is("tx ") == Wish::NONE && wish_read("tx " + string(700, 'x')).t.size() == 200;
    ok &= !strcmp(wish_read("lock").needs, "remote.power") && !strcmp(wish_read("tx a").needs, "remote.touch") && !strcmp(wish_read("key back").needs, "remote.touch");
    // rubbish: thousands of requests that are nearly right, and some that are nothing
    unsigned seed = 5;
    auto dice = [&](unsigned n) { return (seed = seed * 1664525u + 1013904223u) >> 8, (seed >> 8) % n; };
    d.pair_new(now);
    int before = told, fine = 0;
    const string good[] = {"GET / HTTP/1.1\r\n" + H + "\r\n", "POST /do HTTP/1.1\r\n" + O + "Content-Length: " + std::to_string(c.size()) + "\r\n\r\n" + c, "POST /pair HTTP/1.1\r\n" + O + "Content-Length: 9\r\n\r\nab ab abc", "POST /pin HTTP/1.1\r\n" + O + "Content-Length: 3\r\n\r\na b"};
    for (int i = 0; i < 6000; ++i) {
        string s = good[dice(4)];
        if (i % 7 == 0) s.assign(dice(300), 0), std::generate(s.begin(), s.end(), [&] { return (char)dice(256); });
        for (unsigned k = dice(6); k-- && !s.empty();) {
            size_t p = dice((unsigned)s.size());
            switch (dice(4)) { case 0: s[p] = (char)dice(256); break; case 1: s.erase(p, dice(20)); break; case 2: s.insert(p, string(dice(40), (char)dice(256))); break; default: s.insert(p, s.substr(dice((unsigned)s.size()), dice(60))); }
        }
        for (int k = 0; k < 8; ++k) { size_t was = s.size(); int q = req_read(s, r); if (q != GOOD) break; if (s.size() >= was || r.body.size() > BODY || r.path[0] != '/') return false; ++fine, d.answer(r, 0x0a000100 + i, now += 100); }
    }
    ok &= fine > 500 && told == before && d.phones.size() == 1 && d.st == PA_WAIT; // not one of them did anything
    // the real thing over 127.0.0.1
    Server v;
    v.lan = {0x7f000001, 0xffffffff}, v.d = std::make_shared<Desk>();
    if (!v.open(0)) return false;
    v.d->host = "127.0.0.1:" + std::to_string(v.port());
    std::thread th_([&] { v.run(nullptr); });
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in to{AF_INET, htons((u_short)v.port())};
    to.sin_addr.s_addr = htonl(0x7f000001);
    DWORD ms = 3000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (char*)&ms, sizeof ms);
    string page, ask = "GET / HTTP/1.1\r\nHost: " + v.d->host + "\r\nConnection: close\r\n\r\n";
    ok &= !connect(s, (sockaddr*)&to, sizeof to) && send(s, ask.data(), 10, 0) == 10 && (Sleep(20), send(s, ask.data() + 10, (int)ask.size() - 10, 0) > 0);
    char b[8192];
    for (int n; (n = recv(s, b, sizeof b, 0)) > 0;) page.append(b, n);
    closesocket(s), SetEvent(v.stop), th_.join();
    ok &= page.rfind("HTTP/1.1 200 OK\r\n", 0) == 0 && page.ends_with("</html>") && page.find("Content-Security-Policy: default-src 'none'") != string::npos && page.find("unsafe") == string::npos && page.find("http://") == string::npos;
    return ok && !v.near_(0x08080808) && !v.near_(0xc0a80102);
}
#ifdef BARQ_PROF
void test_remote(int n) { // 1 yes, 2 no, 0 the state as a file
    if (n == 1 && desk) { std::lock_guard g(desk->m); desk->pair_yes(); }
    if (n == 2 && desk) { std::lock_guard g(desk->m); desk->st = PA_NO; }
    if (n == 3) cfg.set("remote.touch", true);
    if (n == 4) cfg.set("remote.power", true);
    if (n == 0) {
        string o = "state " + std::to_string(state_) + "\n";
        if (desk) { std::lock_guard g(desk->m); o += "url http://" + desk->host + "/#" + desk->secret + "\npair " + std::to_string(desk->st) + "\npin " + desk->pin + "\n"; }
        o += "phones " + std::to_string(phones.size()) + " connected " + (seen_ ? "1" : "0") + "\n";
        write_file(data_dir() + L"\\remote.txt", o);
    }
    win_touch();
}
#endif
