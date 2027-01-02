// What the music does to Barq: bars in the island that move with how loud it is, and the accent in the colours of
// the cover. Nothing of the sound is listened to: Windows keeps one number, how loud the output is, and that is all.
#include "core.h"

static constexpr UINT_PTR T_WAVES = 241, T_SONG = 242;

// ================================================================ the bars
static constexpr int BARS = 5;
static constexpr float BAR = 3, GAP = 2.6f;
struct Waves {
    float h[BARS]{}, turn[BARS]{.3f, 2.1f, 4.0f, 5.2f, 1.2f}, top = .05f, slow = 0, quiet = 0;
    float at(int i, int n) const { // of more bars than five, each one between two of them and a little beside their time
        if (n <= BARS) return h[i % BARS];
        float a = h[(i * 3) % BARS], b = h[(i * 3 + 1) % BARS], p = (i + .5f) / n, hill = .55f + .45f * sinf(p * 3.14159f);
        return std::clamp((a * .62f + b * .38f) * (.72f + .28f * sinf(turn[i % BARS] + i * 1.9f)) * hill * 1.18f, 0.f, 1.f);
    }
};
static float wide_of(int n) { return n * BAR + (n - 1) * GAP; }
// One number for all bars: each one swings in its own time, louder ones higher, and a beat lifts them together.
static bool waves_step(Waves& w, float level, float dt) { // false: they lie still
    static const float pace[BARS] = {7.3f, 9.1f, 6.1f, 10.3f, 8.2f}, part_[BARS] = {.72f, .92f, 1, .86f, .66f};
    level = std::clamp(level, 0.f, 1.f);
    if (level < .003f) level = 0;
    w.quiet = level ? 0 : w.quiet + dt;
    w.top = std::max({w.top * std::exp(-dt * .25f), level, .03f}); // quiet music moves them as well
    float x = level / w.top, beat = std::clamp((x - w.slow) * 1.6f, 0.f, .5f);
    w.slow += (x - w.slow) * std::min(1.f, dt * 5);
    bool any = false;
    for (int i = 0; i < BARS; ++i) {
        w.turn[i] = std::fmod(w.turn[i] + dt * pace[i] * (.55f + .6f * x), 6.2831853f);
        float to = level ? std::clamp(part_[i] * (x * (.26f + .60f * (.5f + .5f * sinf(w.turn[i]))) + beat * .8f), .06f, 1.f) : 0;
        w.h[i] += (to - w.h[i]) * std::min(1.f, dt * (to > w.h[i] ? 26 : level ? 11 : 18));
        if (w.h[i] < .02f && !level) w.h[i] = 0;
        any |= w.h[i] > 0;
    }
    return any || level;
}
static Waves waves;
static bool wave_on = false, lying = true;
bool waves_hold = false;
static ULONGLONG wave_at = 0;
static float heard() {
#ifdef BARQ_PROF
    if (extern float test_loud; test_loud >= 0) return test_loud * (.7f + .3f * sinf(GetTickCount64() * .013f)); // a test hears nothing of the user's
    return 0;
#else
    return loud_now();
#endif
}
#ifdef BARQ_PROF
float test_loud = 0;
static unsigned painted = 0, looked = 0;
#endif
bool waves_board() { return cfg.b("side.on", false) && cfg.b("side.waves", true) && cfg.b("look.motion", true) && song_like(media, GetTickCount64()); }
float waves_room() { return cfg.b("island.waves", false) && cfg.b("look.motion", true) && song_like(media, GetTickCount64()) ? BARS * BAR + (BARS - 1) * GAP + 9 : 0; }
// Painting the whole island for a few bars would be a waste many times a second. So its picture is kept without
// them where they stand, and they alone are drawn over that.
namespace { struct Spot { float x, cy, h; Col c; int n = BARS; bool now = false, there = false; RECT r{}; vector<unsigned> below; }; }
static std::map<std::pair<Surface*, int>, Spot> spots; // 0 the music, 1 the voice during a call
static Waves speech;
bool waves_voice(float level, float dt) {
    static bool live = false;
    if (dt <= 0) { speech = {}, live = false; return false; }
    bool was = live;
    live = waves_step(speech, level, dt);
    return live || was;
}
void waves_paint(Surface& u, float x, float cy, float h, Col c, int n, int kind) {
    if (demo) for (int i = 0; i < BARS; ++i) waves.h[i] = speech.h[i] = std::initializer_list<float>{.45f, .8f, 1, .6f, .35f}.begin()[i];
    auto& p = spots[{&u, kind}];
    p.x = u.rtl ? u.W() - x - wide_of(n) : x, p.cy = cy, p.h = h, p.c = c, p.n = n, p.now = true;
}
static void over_one(Surface& u, bool again, int kind) {
    auto e = spots.find({&u, kind});
    if (e == spots.end()) return;
    auto& p = e->second;
    const Waves& waves = kind ? speech : ::waves;
    if (!again) p.there = p.now, p.now = false;
    if (!p.there || (again && (u.dirty || u.moving))) return; // it is painted anyway in a moment
    unsigned* px = u.raw();
    if (!px) return;
    const float s = u.s;
    if (!again) {
        p.r = {std::clamp((LONG)std::floor(p.x * s) - 1, 0l, (LONG)u.pw), std::clamp((LONG)std::floor((p.cy - p.h / 2) * s) - 1, 0l, (LONG)u.ph), std::clamp((LONG)std::ceil((p.x + wide_of(p.n)) * s) + 1, 0l, (LONG)u.pw), std::clamp((LONG)std::ceil((p.cy + p.h / 2) * s) + 1, 0l, (LONG)u.ph)};
        p.below.clear();
        for (LONG y = p.r.top; y < p.r.bottom; ++y) p.below.insert(p.below.end(), px + y * u.pw + p.r.left, px + y * u.pw + p.r.right);
    }
    const unsigned* b = p.below.data();
    vector<float> hs(p.n);
    for (int i = 0; i < p.n; ++i) hs[i] = waves.at(i, p.n);
    for (LONG y = p.r.top; y < p.r.bottom; ++y) for (LONG x = p.r.left; x < p.r.right; ++x) {
        unsigned q = *b++;
        float fx = (x + .5f) / s - p.x;
        int i = std::clamp((int)std::floor((fx + GAP / 2) / (BAR + GAP)), 0, p.n - 1);
        float z = BAR + (p.h - BAR) * hs[i], dx = fx - i * (BAR + GAP) - BAR / 2, dy = std::max(0.f, std::abs((y + .5f) / s - p.cy) - (z - BAR) / 2);
        float k = std::clamp((BAR / 2 - std::sqrt(dx * dx + dy * dy)) * s + .5f, 0.f, 1.f) * p.c.a * (.55f + .45f * std::min(1.f, hs[i] * 3)); // how much of this pixel is bar
        if (k > 0) {
            float a = (q >> 24) / 255.f; // beside the island there is nothing to stand on
            auto ch = [&](int sh, float v) { return (unsigned)std::lround((q >> sh & 255) * (1 - k) + v * 255 * a * k) << sh; };
            q = (q & 0xff000000) | ch(16, p.c.r) | ch(8, p.c.g) | ch(0, p.c.b);
        }
        px[y * u.pw + x] = q;
    }
    if (again) u.push(&p.r);
}
void waves_over(Surface& u, bool again, int kind) { for (int k : {0, 1}) if (kind < 0 || kind == k) over_one(u, again, k); }
static bool all_wave(bool draw) { // whoever shows them: the islands, the board
    bool any = waves_room() && islands_wave(draw);
    return (waves_board() && sides_wave(draw)) || any;
}
static void CALLBACK wave_beat(HWND, UINT, UINT_PTR, DWORD) {
    if (waves_hold || play.on || calm_on || !all_wave(false)) { // nobody sees them
        KillTimer(host, T_WAVES), wave_on = false;
        if (!lying) lying = true, waves = {}, islands_wave(true), sides_wave(true);
        return;
    }
    ULONGLONG n = GetTickCount64();
    float dt = std::clamp((n - wave_at) / 1000.f, .001f, .1f);
    wave_at = n;
#ifdef BARQ_PROF
    ++looked;
#endif
    bool live = waves_step(waves, heard(), dt);
    if (live || !lying) {
        all_wave(true);
#ifdef BARQ_PROF
        ++painted;
#endif
    }
    if (live == lying) lying = !live, SetTimer(host, T_WAVES, live ? 45 : 250, wave_beat); // silent: only a look now and then whether it goes on
}
static void waves_sync() {
    if (demo || wave_on || waves_hold || play.on || calm_on || !all_wave(false)) return;
    wave_on = true, lying = true, wave_at = GetTickCount64(), SetTimer(host, T_WAVES, 45, wave_beat);
}
void waves_rows(Surface&, Rows& s) {
    s.sw(T(L"Sound waves", L"موجات الصوت"), T(L"Bars beside the cover move with the music. They rest when it is quiet.", L"أعمدة جنب صورة الأغنية بتتحرك مع الصوت، وبترتاح لما يسكت."), "island.waves", false);
}

// ================================================================ the colours of the song
static float line_(float v) { return v <= .04045f ? v / 12.92f : std::pow((v + .055f) / 1.055f, 2.4f); }
static float bright(Col c) { return .2126f * line_(c.r) + .7152f * line_(c.g) + .0722f * line_(c.b); }
static float contrast(Col a, Col b) { float x = bright(a) + .05f, y = bright(b) + .05f; return x > y ? x / y : y / x; }
static Col ink_on(Col c) { return contrast(c, rgb(0x0c0c12)) > contrast(c, rgb(0xffffff)) ? rgb(0x0c0c12) : rgb(0xffffff); }
// The colour of a cover, strong enough to be an accent and easy to read. false: the cover is grey.
static bool song_colour(Col t, bool light, Col& o) {
    float hi = std::max({t.r, t.g, t.b}), lo = std::min({t.r, t.g, t.b});
    if (hi < .06f || (hi - lo) / hi < .12f) return false;
    float s = (hi - lo) / hi, want = std::clamp(s * 1.5f, .45f, .80f), v = light ? .72f : .95f;
    auto ch = [&](float c) { return v * (1 - want * (hi - c) / (hi - lo)); }; // the same hue, more of it
    Col c = rgb(0);
    c.r = ch(t.r), c.g = ch(t.g), c.b = ch(t.b), c.a = 1;
    const Col ground = light ? rgb(0xffffff) : rgb(0x24242c); // glass lets some light through
    for (int i = 0; i < 24 && contrast(c, ground) < 4.6f; ++i) c = mix(c, light ? rgb(0) : rgb(0xffffff), .06f);
    return o = c, true;
}
static Col song_c = rgb(0x888888), song_from = song_c, song_to = song_c; // what it is now, where it comes from and goes to
static float amt = 0, amt_from = 0, amt_to = 0;
static int step_ = 0;
static ULONGLONG gone = 0;
static constexpr int STEPS = 12;
static bool song_light = false;
void song_theme() {
    song_light = th.light;
    if (amt <= 0) return;
    th.accent = mix(th.accent, song_c, amt), th.on_accent = ink_on(th.accent);
}
static void CALLBACK song_step(HWND, UINT, UINT_PTR, DWORD) {
    if (play.on) return; // not while a game runs; it goes on afterwards
    float t = std::min(1.f, ++step_ / (float)STEPS), e = t * t * (3 - 2 * t);
    song_c = mix(song_from, song_to, e), amt = amt_from + (amt_to - amt_from) * e;
    if (t >= 1) KillTimer(host, T_SONG), step_ = 0;
    theme_update(), touch_all();
}
static bool same(Col a, Col b) { return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b) < .01f; }
void song_tick() {
    if (demo) return;
    waves_sync();
    ULONGLONG n = GetTickCount64();
    bool on = cfg.b("look.song", false);
    Col c = song_to;
    float a = 0;
    if (on && song_like(media, n) && media.art && song_colour(media.tint, th.light, c)) a = 1, gone = n;
    else if (on && amt_to > 0 && (!media.any || !media.playing || !media.art) && n - gone < 2500) return; // the short silence between two songs
    if (a == amt_to && (!a || same(c, song_to))) return;
    if (play.on) return;
    song_from = amt > .01f ? song_c : c, song_to = a ? c : song_c, amt_from = amt, amt_to = a, step_ = 0;
    if (!cfg.b("look.motion", true)) step_ = STEPS;
    SetTimer(host, T_SONG, 65, song_step);
}
void song_rows(Surface&, Rows& s) {
    s.sw(T(L"Colours from the song", L"ألوان من الأغنية"), T(L"While music plays, Barq takes the colour of its cover. Yours comes back afterwards.", L"وقت الأغنية برق بياخذ لون صورتها، وبعدها بيرجع لونك."), "look.song", false);
}
void waves_gone(Surface* u) { spots.erase({u, 0}), spots.erase({u, 1}); }
void waves_end() { KillTimer(host, T_WAVES), KillTimer(host, T_SONG); }

bool selftest_waves() {
    Waves w;
    bool ok = !waves_step(w, 0, .045f); // silence from the beginning: nothing to paint
    float seen_lo = 1, seen_hi = 0, moved = 0;
    for (int i = 0; i < 400; ++i) {
        float was = w.h[2];
        ok &= waves_step(w, .4f * (.6f + .4f * sinf(i * .7f)), .045f);
        for (float h : w.h) ok &= h >= 0 && h <= 1;
        if (i > 40) seen_lo = std::min(seen_lo, w.h[2]), seen_hi = std::max(seen_hi, w.h[2]), moved += std::abs(w.h[2] - was);
    }
    ok &= seen_hi - seen_lo > .25f && moved > 8; // alive
    int n = 0;
    while (waves_step(w, 0, .045f) && n < 99) ++n;
    ok &= n < 14; // quiet: flat within half a second
    for (float h : w.h) ok &= h == 0;
    Waves q; // quiet music as well
    float top = 0;
    for (int i = 0; i < 200; ++i) waves_step(q, .035f, .045f), top = std::max(top, q.h[2]);
    ok &= top > .4f;
    float odd[] = {5, -1, 1};
    for (float v : odd) { waves_step(q, v, .1f); for (float h : q.h) ok &= h >= 0 && h <= 1; }
    return ok;
}
bool selftest_song() {
    bool ok = true;
    Col c;
    for (bool light : {false, true}) for (int h = 0; h < 360; h += 5) for (float s : {.15f, .4f, .7f, 1.f}) for (float v : {.1f, .3f, .6f, 1.f}) {
        auto f = [&](float n) { float k = std::fmod(n + h / 60.f, 6.f); return v * (1 - s * std::max(0.f, std::min({k, 4 - k, 1.f}))); };
        Col t = rgb(0);
        t.r = f(5), t.g = f(3), t.b = f(1);
        ok &= song_colour(t, light, c) && contrast(c, light ? rgb(0xffffff) : rgb(0x24242c)) >= 4.3f && contrast(c, ink_on(c)) >= 4.3f && (light || contrast(c, rgb(0x08080b)) > 5);
        float hi = std::max({c.r, c.g, c.b}), lo = std::min({c.r, c.g, c.b});
        ok &= hi - lo > .12f; // still a colour
        for (float g : {.25f, .5f, .75f}) { Col m = mix(light ? rgb(0x5a62c8) : rgb(0x7c8cff), c, g); ok &= contrast(m, ink_on(m)) >= 3; } // and on the way there
    }
    for (Col g : {rgb(0x808080), rgb(0), rgb(0xffffff), rgb(0x8a8684)}) ok &= !song_colour(g, false, c);
    return ok;
}
#ifdef BARQ_PROF
void test_waves(int n) { // how loud, in per cent; -1: what was done as a file; 1000: a song in that colour (24 bits) begins, -2: it stops
    if (n >= 0 && n <= 100) test_loud = n / 100.f;
    if (n >= 1000) {
        media = {}, media.any = media.playing = true, media.title = L"Golden Hour", media.artist = L"The Quiet Hills", media.app = L"music", media.key = L"music", media.dur = 214, media.pos = 20, media.at = GetTickCount64(), media.since = media.at - 9000, media.told = true, media.tint = rgb(n);
        vector<uint32_t> px(64 * 64, 0xff000000u | n);
        media.art = make_bitmap(px.data(), 64, 64);
        shell_update();
    }
    if (n == -2) media.playing = false, shell_update();
    if (n == -1) {
        FILETIME a, b, k, u;
        GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
        double ms = (((ULONGLONG)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((ULONGLONG)u.dwHighDateTime << 32 | u.dwLowDateTime)) / 1e4;
        write_file(data_dir() + L"\\waves.txt", utf8(fmt(L"looked %u painted %u timer %d lying %d cpu %.1f ms accent %02x%02x%02x amt %.2f", looked, painted, wave_on, lying, ms, (int)(th.accent.r * 255), (int)(th.accent.g * 255), (int)(th.accent.b * 255), amt)));
    }
}
#endif
