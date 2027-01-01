// The moving wallpapers. Each one is a still picture with a few things on it that move, so that
// only small parts of the screen are painted again. All of it is drawn here, no picture is loaded.
#include "cut.h"

const vector<SceneKind> scene_kinds = {
    {L"zombies", L"Zombies behind the glass", L"زومبيز ورا الشاشة"}, {L"eyes", L"Eyes in the dark", L"عيون بالعتمة"}, {L"sea", L"Under the sea", L"تحت البحر"},
    {L"space", L"Space", L"الفضاء"}, {L"rain", L"Rain at night", L"مطر بالليل"}, {L"day", L"A valley in the light of the hour", L"وادي بضو الساعة"}, {L"weather", L"The weather outside", L"زي الطقس برّا"}, {L"music", L"Moves with the sound", L"بتتحرك مع الصوت"},
};

static unsigned seed = 7;
static float rnd(float a = 0, float b = 1) { seed = seed * 1664525u + 1013904223u; return a + (b - a) * ((seed >> 8) & 0xffff) / 65535.f; }
static float ease(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
static const float PI = 3.14159265f;


// ================================================================ zombies
struct Zombies : Scene {
    enum { SWAY, POUND, PRESS, DUCK };
    struct Z {
        float x, y, size;
        int look;
        int st = SWAY, hits = 0, hand = 0;
        float t = 0, dur = 3, up = 1, close = 0, jaw = .2f, phase = 0, back = 0;
        float to_x = 0;
        P2 rest[2], eye;
        bool blink = false;
        Cut body, head, eyes, arm[2], palm[2];
    };
    struct Crack { float x = 0, y = 0, r = 0, a = 0; vector<vector<P2>> l; Cut c; int n = 0; };
    vector<Z> z;
    vector<Crack> cr;
    int next_crack = 0;
    unsigned n = 0;
    float shake = 0;

    Zombies(float w, float h) : Scene(w, h) {
        int count = std::clamp((int)std::lround(w / h * 3.3f), 3, 9);
        for (int i = 0; i < count; ++i) {
            Z a;
            a.look = i * 5 % 7, a.size = k * (i % 2 ? rnd(1.12f, 1.34f) : rnd(.86f, 1.f)); // the big ones in front
            a.x = w * (i + .5f) / count + rnd(-30, 30) * k, a.y = h - (i % 2 ? 300 : 345) * a.size + rnd(-20, 20) * k;
            a.phase = rnd(0, 6), a.dur = rnd(1, 7), a.back = i % 2 ? 0 : .22f;
            hands(a), z.push_back(a);
        }
        std::stable_sort(z.begin(), z.end(), [](auto& a, auto& b) { return a.size < b.size; });
        cr.resize(7);
        for (int i = 0; i < count; ++i) bits.push_back({{}, {}, true, i});
        for (int i = 0; i < (int)cr.size(); ++i) bits.push_back({{}, {}, false, 100 + i});
        crack(w * .24f, h * .47f, 120 * k), crack(w * .71f, h * .4f, 150 * k); // somebody has been at it already
        for (auto& b : bits) box(b), b.was = b.box;
    }
    P2 near_(const Bit& b) const override { return b.n >= 100 ? P2{-1, -1} : P2{z[b.n].back > 0 ? .3f : .8f, 0}; } // the cracks are in the pane, that does not move
    static void hands(Z& a) { a.rest[0] = {rnd(-165, -120), rnd(-20, 90)}, a.rest[1] = {rnd(120, 165), rnd(-20, 90)}; }
    void crack(float x, float y, float r) {
        Crack& c = cr[next_crack];
        bits[z.size() + next_crack].dirty = true, next_crack = (next_crack + 1) % (int)cr.size();
        c.x = x, c.y = y, c.r = r, c.a = 1, c.l.clear(), ++c.n;
        int rays = 9;
        vector<float> ang;
        for (int i = 0; i < rays; ++i) {
            float a = (i + rnd(-.3f, .3f)) * 2 * PI / rays, len = r * rnd(.55f, 1.f);
            ang.push_back(a);
            vector<P2> l{{0, 0}};
            for (int s = 1; s <= 4; ++s) a += rnd(-.13f, .13f), l.push_back({cosf(a) * len * s / 4, sinf(a) * len * s / 4});
            if (rnd() > .4f) { P2 m = l[2]; float q = a + (rnd() > .5f ? .6f : -.6f); c.l.push_back({m, {m.x + cosf(q) * len * .3f, m.y + sinf(q) * len * .3f}}); }
            c.l.push_back(l);
        }
        for (float d : {.26f, .52f})
            for (int i = 0; i < rays; ++i) if (rnd() > .62f) {
                float a = ang[i], b = ang[(i + 1) % rays] + (i + 1 == rays ? 2 * PI : 0);
                c.l.push_back({{cosf(a) * r * d, sinf(a) * r * d}, {cosf((a + b) / 2) * r * d * .9f, sinf((a + b) / 2) * r * d * .9f}, {cosf(b) * r * d, sinf(b) * r * d}});
            }
    }
    void box(Bit& b) {
        if (b.n >= 100) { Crack& c = cr[b.n - 100]; b.box = {c.x - c.r - 6, c.y - c.r - 6, 2 * c.r + 12, 2 * c.r + 12}; return; }
        Z& a = z[b.n];
        float s = a.size * (1 + .2f * a.close), y = a.y + (1 - a.up) * 640 * a.size;
        b.box = {a.x - 270 * s, y - 330 * s, 540 * s, H - y + 330 * s};
        b.keep = (a.st == SWAY || a.st == POUND) && a.close == 0 ? std::max(0.f, H - y - 205 * s) : 0; // who only sways moves the arms and the head
    }

    // ------------------------------------------------------------ what moves
    void step(float dt, P2 mouse) override {
        ++n;
        for (size_t i = 0; i < z.size(); ++i) {
            Z& a = z[i];
            Bit& b = bits[i];
            a.t += dt, a.phase += dt;
            bool busy = a.st != SWAY;
            float dx = mouse.x - a.x, dy = mouse.y - a.y + 80 * a.size, d = std::max(1.f, sqrtf(dx * dx + dy * dy)), f = std::min(1.f, d / (160 * k));
            a.eye.x += (dx / d * f - a.eye.x) * std::min(1.f, dt * 7), a.eye.y += (dy / d * f - a.eye.y) * std::min(1.f, dt * 7);
            bool blink = fmodf(a.phase + a.look, 3.7f) < .14f;
            if (a.st == SWAY) {
                a.close = a.close < .004f ? 0 : a.close - a.close * std::min(1.f, dt * 4), a.jaw += (.16f + .08f * sinf(a.phase * 1.7f) - a.jaw) * std::min(1.f, dt * 5);
                if (a.t > a.dur) {
                    float r = rnd();
                    int active = 0;
                    for (auto& o : z) active += o.st != SWAY;
                    a.t = 0;
                    if (active > 1) a.dur = rnd(1, 3); // two at a time are enough, the others wait
                    else if (r < .62f) a.st = POUND, a.hits = 2 + (int)rnd(0, 3.9f), a.hand = rnd() > .5f, a.dur = .5f;
                    else if (r < .86f) a.st = PRESS, a.dur = rnd(2.4f, 4);
                    else a.st = DUCK, a.dur = 2.6f, a.to_x = std::clamp(a.x + rnd(-150, 150) * k, W * .06f, W * .94f);
                }
            } else if (a.st == POUND) {
                a.jaw += (.75f - a.jaw) * std::min(1.f, dt * 8);
                if (a.t >= a.dur) { // the hand is on the glass
                    P2 h = hand_at(a, a.hand, 1);
                    float s = a.size * (1 + .2f * a.close);
                    if (rnd() < .55f) crack(a.x + h.x * s, a.y + h.y * s, rnd(80, 170) * k);
                    a.t = 0, a.hand ^= 1;
                    if (--a.hits <= 0) a.st = SWAY, a.dur = rnd(3, 8), hands(a);
                }
            } else if (a.st == PRESS) {
                float q = ease(a.t / .7f) * ease((a.dur - a.t) / .6f);
                a.close = q, a.jaw = .3f + .6f * q * (.6f + .4f * sinf(a.phase * 5));
                if (a.t > a.dur) a.st = SWAY, a.t = 0, a.dur = rnd(3, 7);
            } else {
                a.up = a.t < 1 ? 1 - ease(a.t) : ease((a.t - 1.5f) / 1.1f);
                if (a.t > 1.2f && a.to_x) a.x = a.to_x, a.to_x = 0, a.look = (a.look + 3) % 7, hands(a);
                if (a.t > a.dur) a.up = 1, a.st = SWAY, a.t = 0, a.dur = rnd(2, 6);
            }
            if (busy || a.st != SWAY || blink != a.blink || n % 3 == 0) b.dirty = true; // who only sways needs few pictures
            a.blink = blink;
            if (b.dirty) box(b);
        }
        for (size_t i = 0; i < cr.size(); ++i) {
            if (cr[i].a <= 0) continue;
            float was = cr[i].a;
            cr[i].a = std::max(0.f, was - dt / 26); // they close again, slowly
            Bit& b = bits[z.size() + i];
            if (b.dirty || (int)(was * 14) != (int)(cr[i].a * 14)) b.dirty = true, box(b);
        }
    }
    P2 hand_at(const Z& a, int side, float q) const { // q 0: drawn back, 1: on the glass
        P2 r = a.rest[side];
        if (a.st != POUND || side != a.hand) return {r.x + 5 * sinf(a.phase * 1.3f + side * 2), r.y + 7 * sinf(a.phase * 1.1f + side)};
        P2 hi{(side ? 1 : -1) * 150.f, -170}, to{(side ? 1 : -1) * 105.f, -60};
        return {hi.x + (to.x - hi.x) * q, hi.y + (to.y - hi.y) * q};
    }

    // ------------------------------------------------------------ how it looks
    static void hand(Pic& p, float x, float y, float s, int side, Col skin, bool flat) {
        Col pale = mix(skin, rgb(0xf0f2cf), flat ? .55f : .25f), dark = mix(skin, rgb(0x16231c), .55f);
        p.push(x, y, side ? s : -s, s, side ? 8.f : -8.f);
        const float an[] = {-34, -13, 7, 27}, len[] = {52, 62, 60, 48};
        for (int pass = 0; pass < 2; ++pass) {
            float w = pass ? 19.f : 24.f;
            Col c = pass ? skin : dark;
            for (int i = 0; i < 4; ++i) {
                float a = (an[i] - 90) * PI / 180, bx = -21 + i * 14.f;
                p.line(bx, -18, bx + cosf(a) * len[i], -18 + sinf(a) * len[i], w, c);
            }
            p.line(-24, 14, -58, -10, w, c);
            p.ell(0, 6, pass ? 34.f : 37.f, pass ? 37.f : 40.f, c);
        }
        if (flat) { // the skin turns pale where it touches
            p.ell(0, 14, 24, 20, fade(pale, .8f));
            for (int i = 0; i < 4; ++i) {
                float a = (an[i] - 90) * PI / 180, bx = -21 + i * 14.f;
                p.ell(bx + cosf(a) * len[i], -18 + sinf(a) * len[i], 8, 9, pale), p.ell(bx + cosf(a) * len[i] * .5f, -18 + sinf(a) * len[i] * .5f, 6.5f, 8, fade(pale, .5f));
            }
            p.ell(-56, -9, 8, 8, pale);
        } else for (int i = 0; i < 4; ++i) {
            float a = (an[i] - 90) * PI / 180, bx = -21 + i * 14.f;
            p.ell(bx + cosf(a) * (len[i] + 4), -18 + sinf(a) * (len[i] + 4), 5, 6, dark);
        }
        p.pop();
    }
    struct Tint { Col night, skin, dark, shirt, shirt2; };
    static Tint tint(const Z& a) {
        static const unsigned skins[] = {0x8fb07a, 0x7fa392, 0xa3ab70, 0x86a86c, 0x93a58c, 0x79a07e, 0xaab37e};
        static const unsigned shirts[] = {0x6b4d78, 0x8a4038, 0x3f6283, 0x7a6d3f, 0x51605c, 0x8c5a2e, 0x46507e};
        Tint q;
        q.night = rgb(0x12241f), q.skin = mix(rgb(skins[a.look]), q.night, a.back), q.dark = mix(q.skin, rgb(0x14211b), .5f), q.shirt = mix(rgb(shirts[a.look]), q.night, .15f + a.back), q.shirt2 = mix(q.shirt, rgb(0x0c1412), .4f);
        return q;
    }
    static void body(Pic& p, const Z& a) {
        const Tint& q = tint(a);
        const Col &night = q.night, &skin = q.skin, &dark = q.dark, &shirt = q.shirt, &shirt2 = q.shirt2;
        (void)skin;
        p.shape({{-58, 34}, {-140, 70}, {-172, 170}, {-160, 620}, {160, 620}, {172, 170}, {140, 70}, {58, 34}}, shirt);
        p.shape({{-40, 38}, {0, 118}, {40, 38}}, dark, false), p.shape({{-34, 36}, {0, 100}, {34, 36}}, skin, false);
        p.shape({{-96, 150}, {-60, 172}, {-84, 186}, {-52, 214}, {-104, 200}}, dark, false), p.shape({{70, 230}, {110, 214}, {98, 250}, {126, 268}, {76, 262}}, dark, false);
        if (a.look == 2) p.shape({{-10, 96}, {10, 96}, {17, 210}, {0, 232}, {-17, 210}}, mix(rgb(0xb03a3a), night, a.back), false); // came from the office
        if (a.look == 4) for (int i = 0; i < 5; ++i) p.line(-150, 170 + i * 44.f, 150, 176 + i * 44.f, 13, fade(shirt2, .6f));
    }
    struct Arm { P2 h; float on; };        // where the hand is, and how firmly on the glass
    Arm arm_at(const Z& a, int side) const {
        bool hits = a.st == POUND && side == a.hand;
        float q = hits ? (a.t < a.dur * .72f ? 0.f : ease((a.t - a.dur * .72f) / (a.dur * .28f))) : 1.f;
        return {hand_at(a, side, q), q};
    }
    static void arm(Pic& p, const Z& a, int side, Arm m) {
        Tint q = tint(a);
        float sx = side ? 1.f : -1.f;
        P2 sh{sx * 132, 118}, el{sx * (198 - 24 * m.on), m.h.y * .35f + 132}, wr{m.h.x + sx * 4, m.h.y + 40};
        p.curve({sh, {(sh.x + el.x) / 2 + sx * 8, (sh.y + el.y) / 2 + 6}, el}, 62, q.shirt2), p.curve({sh, {(sh.x + el.x) / 2 + sx * 8, (sh.y + el.y) / 2 + 6}, el}, 53, q.shirt);
        p.line(el.x, el.y, wr.x, wr.y, 43, q.dark), p.line(el.x, el.y, wr.x, wr.y, 35, q.skin);
    }
    static float grown(const Z& a, int side, float on) { return a.st == POUND && side == a.hand ? .82f + .36f * on : 1.f; }
    static void pupils(Pic& p, const Z& a, P2 eye) { // and the lids over them
        const Tint& q = tint(a);
        if (a.blink) return;
        float big = a.look % 3 == 0 ? 29.f : 23.f;
        for (int e : {0, 1}) {
            float ex = e ? 34.f : -34.f, r = e ? 46 - big + 3 : big;
            p.ell(ex + eye.x * r * .5f, -84 + eye.y * r * .5f, r * .42f, r * .42f, rgb(0xa8322a)), p.ell(ex + eye.x * r * .55f, -84 + eye.y * r * .55f, r * .22f, r * .24f, rgb(0x120a0a));
            p.shape({{ex - r - 4, -84 - r * .2f}, {ex - r, -84 - r - 5}, {ex + r, -84 - r - 5}, {ex + r + 4, -84 - r * .2f}, {ex, -84 - r * (e ? .55f : .35f)}}, q.skin); // heavy lids
        }
        p.line(-62, -122, -16, -110, 8, q.dark), p.line(62, -124, 18, -108, 8, q.dark);
    }
    static void head(Pic& p, const Z& a, float jaw) {
        const Tint& q = tint(a);
        const Col &night = q.night, &skin = q.skin, &dark = q.dark, &shirt = q.shirt, &shirt2 = q.shirt2;
        (void)shirt, (void)shirt2;
        p.rect({-27, -12, 54, 70}, dark, 14);
        if (a.look == 3) p.shape({{-92, -120}, {-104, 10}, {-84, 74}, {-40, 40}, {40, 40}, {84, 74}, {104, 10}, {92, -120}, {0, -205}}, mix(rgb(0x2a2024), night, a.back)); // long hair, behind
        p.ell(-79, -74, 15, 23, dark), p.ell(79, -74, 15, 23, dark), p.ell(-79, -74, 11, 18, skin), p.ell(79, -74, 11, 18, skin);
        vector<P2> face{{0, -180}, {56, -166}, {82, -112}, {74, -46}, {47, 6 + 14 * jaw}, {0, 24 + 26 * jaw}, {-47, 6 + 14 * jaw}, {-74, -46}, {-82, -112}, {-56, -166}};
        p.push(0, -78, 1.045f, 1.035f), p.push(0, 78), p.shape(face, dark), p.pop(), p.pop(), p.shape(face, skin);
        p.ell(-50, -22, 13, 25, fade(dark, .4f), 14), p.ell(50, -22, 13, 25, fade(dark, .4f), -14);
        // hair
        Col hair = mix(rgb(a.look % 2 ? 0x2b2320 : 0x3d3a2c), night, a.back);
        if (a.look == 0 || a.look == 5) for (int i = 0; i < 9; ++i) { float x = -56 + i * 14.f; p.line(x, -156 - 20 * sinf((i + .5f) / 9 * PI), x * 1.25f + (i % 3 - 1) * 9, -194 - 26 * sinf((i + .5f) / 9 * PI) - (i * 7 % 4) * 5, 11, hair); }
        if (a.look == 1) { // no lid any more
            Col br = mix(rgb(0xe39aa6), night, a.back);
            p.shape({{-58, -150}, {-52, -186}, {-20, -205}, {20, -205}, {52, -186}, {58, -150}, {0, -162}}, mix(br, rgb(0x5a1f2c), .5f)), p.shape({{-50, -154}, {-45, -183}, {-18, -199}, {18, -199}, {45, -183}, {50, -154}, {0, -166}}, br);
            for (int i = 0; i < 3; ++i) p.curve({{-34 + i * 28.f, -192}, {-26 + i * 28.f, -182}, {-38 + i * 28.f, -174}, {-27 + i * 28.f, -165}}, 3.4f, fade(rgb(0x8a3b4b), .8f));
        }
        if (a.look == 2) p.shape({{-84, -108}, {-80, -160}, {-30, -196}, {40, -192}, {80, -160}, {86, -112}, {58, -150}, {10, -150}, {-30, -158}, {-62, -140}}, hair);
        if (a.look == 3) p.shape({{-84, -96}, {-82, -160}, {-20, -200}, {40, -196}, {84, -150}, {84, -100}, {50, -150}, {0, -160}, {-54, -148}}, hair), p.shape({{30, -196}, {66, -222}, {62, -184}}, mix(rgb(0xc74b6b), night, a.back), false), p.shape({{30, -196}, {0, -226}, {-2, -190}}, mix(rgb(0xc74b6b), night, a.back), false);
        if (a.look == 4) p.shape({{-86, -120}, {-76, -176}, {0, -206}, {76, -176}, {86, -120}, {0, -142}}, mix(rgb(0x9b3b2f), night, a.back)), p.shape({{-88, -122}, {0, -146}, {88, -122}, {112, -108}, {0, -128}, {-80, -108}}, mix(rgb(0x7a2c23), night, a.back));
        if (a.look == 6) for (int i = 0; i < 4; ++i) p.line(-20 + i * 14.f, -172, -28 + i * 19.f, -198.f - i % 2 * 9, 5, hair);
        // eyes: they follow the mouse
        float big = a.look % 3 == 0 ? 29.f : 23.f;
        for (int e : {0, 1}) {
            float ex = e ? 34.f : -34.f, r = e ? 46 - big + 3 : big;
            p.ell(ex, -84, r + 7, r + 6, mix(dark, rgb(0x1a0f16), .4f));
            if (a.blink) { p.line(ex - r + 3, -82, ex + r - 3, -80, 4, rgb(0x141014)); continue; }
            p.ell(ex, -84, r, r, mix(rgb(0xf6f0bd), night, a.back * .7f));
            p.shape({{ex - r - 4, -84 - r * .2f}, {ex - r, -84 - r - 5}, {ex + r, -84 - r - 5}, {ex + r + 4, -84 - r * .2f}, {ex, -84 - r * (e ? .55f : .35f)}}, skin);
        }
        p.line(-62, -122, -16, -110, 8, dark), p.line(62, -124, 18, -108, 8, dark);
        p.ell(-7, -42, 5, 9, rgb(0x1f1416), 14), p.ell(7, -42, 5, 9, rgb(0x1f1416), -14);
        // mouth
        float j = jaw;
        p.shape({{-38, -20}, {0, -24}, {38, -20}, {34, -6 + 24 * j}, {0, 2 + 40 * j}, {-34, -6 + 24 * j}}, rgb(0x3a0d14));
        if (j > .3f) p.ell(0, -4 + 36 * j, 17, 9 * j, rgb(0x8c3a48));
        for (int i = 0; i < 6; ++i) if (i != a.look % 6) p.rect({-31 + i * 10.5f, -23 + std::abs(i - 2.5f) * 1.2f, 8.5f, 10 + (i * 5 % 4) * 1.5f}, rgb(0xe9e2b8), 2);
        for (int i = 0; i < 4; ++i) if (i != (a.look + 1) % 4) p.rect({-22 + i * 11.5f, -10 + 33 * j - std::abs(i - 1.5f) * 4 * j, 8.5f, 8}, rgb(0xd9d0a0), 2);
        if (a.look % 2) { p.line(44, -60, 66, -20, 3.5f, rgb(0x4a1c22)); for (int i = 0; i < 4; ++i) p.line(43 + i * 6.f, -46 + i * 9.f, 55 + i * 6.f, -53 + i * 9.f, 2.6f, rgb(0x2a1a1c)); }
        else p.ell(-46, -30, 9, 6, fade(rgb(0x7a2a2a), .7f), 20);
    }
    void zombie(Pic& p, Z& a) {
        float s = a.size * (1 + .2f * a.close);
        p.push(a.x, a.y + (1 - a.up) * 640 * a.size, s, s);
        body(p, a);
        Arm m[2] = {arm_at(a, 0), arm_at(a, 1)};
        for (int side : {0, 1}) arm(p, a, side, m[side]);
        p.push(sinf(a.phase * 1.1f) * 3, 0, 1, 1, sinf(a.phase * .9f + a.look) * 5), head(p, a, a.jaw), pupils(p, a, a.eye), p.pop();
        for (int side : {0, 1}) hand(p, m[side].h.x, m[side].h.y, grown(a, side, m[side].on), side, tint(a).skin, m[side].on > .9f);
        p.pop();
    }
    // The same from ready parts. All of them lie on whole dots and turn in small steps, so that most of them can be used again.
    void zombie_cut(uint32_t* to, RECT c, Z& a) {
        int big = std::lround(a.close * 12) * 2, X = std::lround(a.x), Y = std::lround(a.y + (1 - a.up) * 640 * a.size), dim = std::lround(a.back * 100);
        float s = a.size * (1 + .2f * big / 24);
        auto at = [&](Rc r) { return Rc{r.x * s, r.y * s, r.w * s, r.h * s}; };
        a.body.make(hash({a.look, big, dim}), {-192 * s, 30 * s, 384 * s, std::max(8.f, std::min(590 * s, H - a.y - 30 * s + 8))}, [&](Pic& p) { p.push(0, 0, s, s), body(p, a), p.pop(); });
        a.body.put(to, c, X, Y);
        Arm m[2];
        P2 way[2];
        for (int side : {0, 1}) {
            Arm& q = m[side];
            q = arm_at(a, side);
            if (a.st != POUND || side != a.hand) way[side] = {(float)std::lround((q.h.x - a.rest[side].x) * s), (float)std::lround((q.h.y - a.rest[side].y) * s)}, q.h = a.rest[side]; // the same arm, a little further
            int hx = std::lround(q.h.x * s), hy = std::lround(q.h.y * s), on = std::lround(q.on * 16);
            q.h = {hx / s, hy / s}, q.on = on / 16.f;
            float sx = side ? 1.f : -1.f, ex = sx * (198 - 24 * q.on), ey = q.h.y * .35f + 132, x0 = std::min({sx * 132, ex, q.h.x + sx * 4}) - 48, x1 = std::max({sx * 132, ex, q.h.x + sx * 4}) + 48, y0 = std::min({118.f, ey, q.h.y + 40}) - 48, y1 = std::max({118.f, ey, q.h.y + 40}) + 48;
            a.arm[side].make(hash({a.look, big, dim, hx, hy, on}), at({x0, y0, x1 - x0, y1 - y0}), [&](Pic& p) { p.push(0, 0, s, s), arm(p, a, side, q), p.pop(); });
            a.arm[side].put(to, c, X + (int)way[side].x, Y + (int)way[side].y);
        }
        int jaw = std::lround(a.jaw * 10), ex = std::lround(a.eye.x * 10), ey = std::lround(a.eye.y * 10), hx = X + (int)std::lround(sinf(a.phase * 1.1f) * 3 * s);
        float lean = tanf(sinf(a.phase * .9f + a.look) * 5 * PI / 180);
        a.head.make(hash({a.look, big, dim, jaw, a.blink}), at({-150, -264, 300, 350}), [&](Pic& p) { p.push(0, 0, s, s), head(p, a, jaw / 10.f), p.pop(); });
        a.head.put(to, c, hx, Y, lean);
        a.eyes.make(hash({a.look, big, dim, ex, ey, a.blink}), at({-76, -132, 152, 86}), [&](Pic& p) { p.push(0, 0, s, s), pupils(p, a, {ex / 10.f, ey / 10.f}), p.pop(); });
        a.eyes.put(to, c, hx, Y, lean);
        for (int side : {0, 1}) {
            bool flat = m[side].on > .9f;
            int g = std::lround(grown(a, side, m[side].on) * 20);
            float k_ = s * g / 20;
            a.palm[side].make(hash({a.look, big, dim, g, flat}), {-92 * k_, -110 * k_, 184 * k_, 176 * k_}, [&](Pic& p) { hand(p, 0, 0, k_, side, tint(a).skin, flat); });
            a.palm[side].put(to, c, X + (int)(std::lround(m[side].h.x * s) + way[side].x), Y + (int)(std::lround(m[side].h.y * s) + way[side].y));
        }
    }
    bool cuts() const override { return true; }
    void put(uint32_t* to, RECT r, Bit& b) override {
        if (b.n < 100) return zombie_cut(to, r, z[b.n]);
        Crack& c = cr[b.n - 100];
        if (c.a <= 0) return;
        c.c.make(hash({c.n, (int)(c.a * 14)}), {-c.r - 5, -c.r - 5, 2 * c.r + 10, 2 * c.r + 10}, [&](Pic& p) { p.push(-c.x, -c.y), draw(p, b), p.pop(); });
        c.c.put(to, r, std::lround(c.x), std::lround(c.y));
    }
    void draw(Pic& p, Bit& b) override {
        if (b.n < 100) return zombie(p, z[b.n]);
        Crack& c = cr[b.n - 100];
        if (c.a <= 0) return;
        float a = std::min(1.f, c.a * 1.6f);
        p.push(c.x, c.y);
        for (auto& l : c.l) p.push(1.4f * k, 1.8f * k), p.curve(l, 2.6f * k, rgb(0, .4f * a), false), p.pop(), p.curve(l, 1.7f * k, rgb(0xe9fff6, .72f * a), false);
        p.ell(0, 0, 9 * k, 8 * k, rgb(0xf2fffa, .5f * a)), p.glow(0, 0, c.r * .6f, rgb(0xd8fff0, .16f * a));
        p.pop();
    }
    void back(Pic& p) override {
        unsigned keep = seed;
        seed = 99;
        p.sky({0, 0, W, H}, rgb(0x081316), rgb(0x26463b));
        p.glow(W * .78f, H * .2f, H * .55f, rgb(0xb9e6b0, .30f)), p.ell(W * .78f, H * .2f, 74 * k, 74 * k, rgb(0xdff0c4)), p.ell(W * .78f - 20 * k, H * .2f - 14 * k, 15 * k, 13 * k, rgb(0xc3d8a6)), p.ell(W * .78f + 26 * k, H * .2f + 20 * k, 20 * k, 17 * k, rgb(0xc9ddac));
        for (int i = 0; i < 7; ++i) p.ell(rnd(0, W), rnd(.1f, .45f) * H, rnd(180, 420) * k, rnd(16, 40) * k, rgb(0x9cc7ae, .045f));
        for (float x = -40 * k; x < W;) { // a town nobody lives in
            float w = rnd(80, 190) * k, h = rnd(140, 380) * k, y = H * .7f - h;
            p.rect({x, y, w, h + 80 * k}, rgb(0x10211f));
            if (rnd() > .5f) p.shape({{x, y + 2}, {x + w * .3f, y - 34 * k}, {x + w * .5f, y + 2}, {x + w * .8f, y - 18 * k}, {x + w, y + 2}}, rgb(0x10211f), false);
            for (int i = 0; i < 10; ++i) p.rect({x + rnd(.1f, .8f) * w, y + rnd(.08f, .8f) * h, 9 * k, 14 * k}, rnd() > .86f ? rgb(0xd8b45a, .55f) : rgb(0x0a1716));
            x += w + rnd(-10, 60) * k;
        }
        for (float x : {.06f, .43f, .93f}) { // dead trees
            float X = W * x, Y = H * .76f;
            Col c = rgb(0x0b1817);
            p.curve({{X, Y}, {X + 8 * k, Y - 150 * k}, {X - 10 * k, Y - 290 * k}}, 24 * k, c);
            for (int i = 0; i < 6; ++i) { float s = i % 2 ? 1.f : -1.f, y = Y - (120 + i * 30) * k; p.curve({{X, y}, {X + s * 50 * k, y - 46 * k}, {X + s * (80 + i * 7) * k, y - (104 - i * 5) * k}}, (10 - i) * k, c); p.line(X + s * 50 * k, y - 46 * k, X + s * 94 * k, y - 50 * k, 4 * k, c); }
        }
        p.sky({0, H * .6f, W, H * .4f}, rgb(0x2f5546, 0), rgb(0x17302a));
        for (int i = 0; i < (int)(W / (92 * k)); ++i) { // the rest of them, further away
            float x = (i + rnd(-.2f, .2f)) * 92 * k + 40 * k, y = H * .73f + rnd(-30, 30) * k, s = rnd(.75f, 1) * k;
            Col c = mix(rgb(0x0d1f1b), rgb(0x1a3730), rnd());
            p.ell(x, y, 30 * s, 37 * s, c, rnd(-16, 16)), p.shape({{x - 26 * s, y + 26 * s}, {x - 62 * s, y + 60 * s}, {x - 66 * s, y + 420 * s}, {x + 66 * s, y + 420 * s}, {x + 62 * s, y + 60 * s}, {x + 26 * s, y + 26 * s}}, c);
            if (rnd() > .45f) { float d = rnd() > .5f ? 1.f : -1.f; p.curve({{x + d * 50 * s, y + 70 * s}, {x + d * 82 * s, y - 6 * s}, {x + d * 74 * s, y - 76 * s}}, 17 * s, c); }
            p.ell(x - 10 * s, y - 4 * s, 3.4f * s, 3.4f * s, rgb(0xe9e07a, .75f)), p.ell(x + 12 * s, y - 3 * s, 3.4f * s, 3.4f * s, rgb(0xe9e07a, .75f));
        }
        for (int i = 0; i < 9; ++i) p.ell(rnd(0, W), H * rnd(.8f, .98f), rnd(220, 460) * k, rnd(26, 60) * k, rgb(0x86b39c, .07f));
        p.shape({{W * .1f, 0}, {W * .2f, 0}, {-W * .02f, H}, {-W * .12f, H}}, rgb(0xffffff, .022f), false), p.shape({{W * .62f, 0}, {W * .66f, 0}, {W * .44f, H}, {W * .4f, H}}, rgb(0xffffff, .026f), false);
        seed = keep;
    }
};

// ================================================================ eyes
struct Eyes : Scene {
    P2 near_(const Bit& b) const override { float q = e[b.n].r / (62 * k); return {q, q}; }
    Col lamp() const override { return rgb(0xbfd0ff, .10f); }
    struct E { float x, y, r, gap; Col c; int kind; float t, open = 1; P2 look; bool awake = true; P2 seen{9, 9}; }; // seen: where it looks in the picture that is there
    vector<E> e;
    Eyes(float w, float h) : Scene(w, h) {
        const unsigned cs[] = {0xffd75a, 0x9dff7a, 0xff7a5a, 0x7ad7ff, 0xf6f2d0, 0xffa8e0, 0xc6a0ff};
        for (int tries = 0; tries < 900 && e.size() < 19; ++tries) {
            E a;
            a.r = rnd(.35f, 1) * rnd(.6f, 1) * 62 * k, a.gap = a.r * rnd(1.25f, 1.7f), a.x = rnd(.05f, .95f) * W, a.y = rnd(.12f, .9f) * H;
            if (std::any_of(e.begin(), e.end(), [&](auto& b) { return std::abs(b.x - a.x) < (b.r + a.r) * 2.9f && std::abs(b.y - a.y) < (b.r + a.r) * 1.6f; })) continue;
            a.c = rgb(cs[e.size() % 7]), a.kind = (int)rnd(0, 3.99f), a.t = rnd(0, 6);
            e.push_back(a), bits.push_back({{a.x - a.gap - a.r * 1.7f, a.y - a.r * 1.7f, (a.gap + a.r * 1.7f) * 2, a.r * 3.4f}, {}, true, (int)e.size() - 1});
        }
    }
    void step(float dt, P2 m) override {
        for (size_t i = 0; i < e.size(); ++i) {
            E& a = e[i];
            a.t += dt;
            float dx = m.x - a.x, dy = m.y - a.y, d = std::max(1.f, sqrtf(dx * dx + dy * dy)), f = std::min(1.f, d / (a.r * 3));
            P2 to{dx / d * f, dy / d * f};
            a.look.x += (to.x - a.look.x) * std::min(1.f, dt * 8), a.look.y += (to.y - a.look.y) * std::min(1.f, dt * 8);
            float cyc = fmodf(a.t + i * 1.7f, 6.5f + i % 4), want = cyc < .13f || (cyc > .3f && cyc < .4f && i % 3 == 0) ? 0.f : 1.f;
            if (d < a.r * 2.4f) want = .0f; // too close: they shut
            float o = a.open;
            a.open += (want - a.open) * std::min(1.f, dt * 22);
            if ((std::abs(a.look.x - a.seen.x) + std::abs(a.look.y - a.seen.y)) * a.r > 1.6f || std::abs(o - a.open) > .004f) bits[i].dirty = true, a.seen = a.look; // less than a dot is not worth painting
        }
    }
    void draw(Pic& p, Bit& b) override {
        E& a = e[b.n];
        Col night = rgb(0x070910);
        for (int s : {-1, 1}) {
            float x = a.x + s * a.gap, r = a.r, h = r * (a.kind == 1 ? .8f : 1) * a.open;
            p.glow(x, a.y, r * 1.65f, fade(a.c, .16f * a.open));
            if (a.open < .08f) { p.curve({{x - r * .8f, a.y}, {x, a.y + r * .16f}, {x + r * .8f, a.y}}, 3 * k, fade(a.c, .4f)); continue; }
            p.ell(x, a.y, r, h, a.c);
            if (a.kind == 3) p.ell(x + a.look.x * r * .45f, a.y + a.look.y * h * .4f, r * .2f, h * .74f, night); // a cat
            else p.ell(x + a.look.x * r * .45f, a.y + a.look.y * h * .45f, r * .46f, std::min(h, r * .46f), night);
            p.ell(x + a.look.x * r * .45f - r * .14f, a.y + a.look.y * h * .45f - h * .18f, r * .12f, h * .12f, rgb(0xffffff, .9f));
            if (a.kind == 0) p.shape({{x - s * r * 1.2f, a.y - h * .2f}, {x - s * r * 1.2f, a.y - h * 1.2f}, {x + s * r * 1.2f, a.y - h * 1.2f}, {x + s * r * 1.2f, a.y - h * .95f}}, night, false); // angry
            if (a.kind == 2) p.rect({x - r * 1.1f, a.y - h * 1.1f, r * 2.2f, h * .8f}, night); // tired
        }
    }
    void back(Pic& p) override {
        p.rect({0, 0, W, H}, rgb(0x070910));
        p.glow(W * .5f, H * 1.1f, H * .9f, rgb(0x1a2340, .5f));
    }
};

// ================================================================ under the sea
struct Sea : Scene {
    struct F { float x, y, v, size, y0, t, turn = 1; int kind; };
    struct B { float x, y, r, v, t; };
    vector<F> f;
    vector<B> b;
    P2 jelly;
    float t = 0, floor;
    unsigned n = 0;
    Sea(float w, float h) : Scene(w, h) {
        floor = h * .87f;
        for (int i = 0; i < 9; ++i) {
            F a{rnd(0, w), rnd(.16f, .74f) * h, (rnd() > .5f ? 1 : -1) * rnd(34, 84) * k, rnd(.55f, 1.25f) * k, 0, rnd(0, 9)};
            a.y0 = a.y, a.kind = i % 5, a.turn = a.v > 0 ? 1.f : -1.f, f.push_back(a);
            bits.push_back({{}, {}, true, i});
        }
        for (int i = 0; i < 11; ++i) b.push_back({rnd(0, w), rnd(0, h), rnd(4, 13) * k, rnd(46, 90) * k, rnd(0, 9)}), bits.push_back({{}, {}, true, 100 + i});
        for (int i = 0; i < 5; ++i) bits.push_back({{weed_x(i) - 70 * k, floor - 210 * k, 140 * k, 250 * k}, {}, true, 200 + i});
        jelly = {w * .2f, h * .4f}, bits.push_back({{}, {}, true, 300});
        boxes();
    }
    P2 near_(const Bit& q) const override { float d = q.n < 100 ? f[q.n].size / k * .8f : q.n < 200 ? 1.f : q.n == 300 ? .4f : 0; return {d, d}; }
    Col lamp() const override { return rgb(0xd6fbff, .16f); } // a light under water
    float weed_x(int i) const { const float x[] = {.09f, .15f, .47f, .83f, .9f}; return W * x[i]; }
    void boxes() {
        for (auto& q : bits) {
            if (q.n < 100) { F& a = f[q.n]; q.box = {a.x - 92 * a.size, a.y - 62 * a.size, 184 * a.size, 124 * a.size}; }
            else if (q.n < 200) { B& a = b[q.n - 100]; q.box = {a.x - a.r - 3, a.y - a.r - 3, 2 * a.r + 6, 2 * a.r + 6}; }
            else if (q.n == 300) q.box = {jelly.x - 66 * k, jelly.y - 66 * k, 132 * k, 220 * k};
        }
    }
    void step(float dt, P2 m) override {
        ++n, t += dt;
        for (auto& a : f) {
            float dx = a.x - m.x, dy = a.y - m.y, d = sqrtf(dx * dx + dy * dy), scare = std::max(0.f, 1 - d / (230 * k)); // the mouse is a shark
            if (scare > 0 && dx * a.v < 0) a.v = -a.v;
            a.t += dt * (1 + 3 * scare), a.x += a.v * (1 + 4 * scare) * dt, a.y0 += (dy > 0 ? 1 : -1) * 90 * k * scare * dt;
            a.y0 = std::clamp(a.y0, H * .1f, H * .78f), a.y = a.y0 + sinf(a.t * .9f) * 13 * k, a.turn += ((a.v > 0 ? 1.f : -1.f) - a.turn) * std::min(1.f, dt * 7);
            if (a.x < -110 * k) a.v = std::abs(a.v), a.y0 = rnd(.16f, .74f) * H;
            if (a.x > W + 110 * k) a.v = -std::abs(a.v), a.y0 = rnd(.16f, .74f) * H;
        }
        for (auto& a : b) { a.t += dt, a.y -= a.v * dt, a.x += sinf(a.t * 2.2f) * 13 * k * dt; if (a.y < -20 * k) a.y = floor, a.x = rnd(0, W); }
        jelly.x += 9 * k * dt, jelly.y = H * .38f + sinf(t * .5f) * 60 * k;
        if (jelly.x > W + 80 * k) jelly.x = -80 * k;
        for (auto& q : bits) q.dirty = q.n < 200 || (n + q.n) % 3 == 0;
        boxes();
    }
    void draw(Pic& p, Bit& q) override {
        if (q.n < 100) {
            F& a = f[q.n];
            static const unsigned c1[] = {0xff8a3c, 0x4fc3ff, 0xffd34d, 0xff6f91, 0x7be0a8}, c2[] = {0xffffff, 0x1f6fb2, 0x2b2b3a, 0xffc1cf, 0x2f9e6e};
            Col c = rgb(c1[a.kind]), d = rgb(c2[a.kind]);
            float w = sinf(a.t * 9) * 12, sx = std::abs(a.turn) < .15f ? .15f : a.turn;
            p.push(a.x, a.y, a.size * sx, a.size, sinf(a.t * .9f + 1.4f) * 4 * (a.turn > 0 ? 1 : -1));
            p.shape({{-44, 0}, {-84, -30 + w}, {-74, w * .7f}, {-84, 30 + w}}, mix(c, d, .35f), false);
            p.shape({{-22, -26}, {6, -52}, {24, -26}}, mix(c, d, .3f)), p.shape({{-14, 26}, {0, 46}, {16, 26}}, mix(c, d, .3f));
            p.shape({{60, 2}, {32, -27}, {-10, -32}, {-50, 0}, {-10, 32}, {32, 27}}, c);
            if (a.kind == 0) p.curve({{26, -29}, {20, 0}, {26, 29}}, 11, d), p.curve({{-16, -30}, {-22, 0}, {-16, 30}}, 11, d);
            if (a.kind == 2) for (int i = 0; i < 3; ++i) p.line(-24 + i * 22.f, -24, -24 + i * 22.f, 24, 6, d);
            if (a.kind == 1 || a.kind == 4) p.shape({{44, 14}, {0, 30}, {-40, 6}, {0, 16}}, mix(c, rgb(0xffffff), .55f));
            p.ell(4, 8, 13, 7 + w * .25f, mix(c, d, .4f), 24);
            p.ell(38, -7, 8.5f, 8.5f, rgb(0xffffff)), p.ell(40, -7, 4.6f, 4.6f, rgb(0x10131f)), p.ell(41.5f, -9, 1.6f, 1.6f, rgb(0xffffff));
            p.curve({{57, 8}, {50, 11}, {45, 9}}, 2.4f, mix(c, rgb(0x20101a), .6f));
            p.pop();
        } else if (q.n < 200) {
            B& a = b[q.n - 100];
            p.ell(a.x, a.y, a.r, a.r, rgb(0xcdf6ff, .16f)), p.ell(a.x - a.r * .3f, a.y - a.r * .35f, a.r * .28f, a.r * .28f, rgb(0xffffff, .7f));
            p.curve({{a.x + a.r * .8f, a.y + a.r * .2f}, {a.x + a.r * .5f, a.y + a.r * .7f}, {a.x, a.y + a.r * .86f}}, 1.3f * k, rgb(0xe9fcff, .55f));
        } else if (q.n < 300) {
            int i = q.n - 200;
            float x = weed_x(i);
            for (int j = 0; j < 4; ++j) {
                float s = sinf(t * .9f + i + j * .8f), h = (118 + j * 23) * k, X = x + (j - 1.5f) * 17 * k;
                p.curve({{X, floor + 24 * k}, {X + 7 * s * k, floor - h * .4f}, {X + (j - 1.5f) * 9 * k + 24 * s * k, floor - h}}, (13 - j) * k, mix(rgb(0x1e7d5a), rgb(0x52b56a), j / 3.f));
            }
        } else {
            float s = 1 + .07f * sinf(t * 3);
            p.push(jelly.x, jelly.y, k, k);
            for (int i = 0; i < 6; ++i) { float x = -34 + i * 13.6f; p.curve({{x, 14}, {x + 8 * sinf(t * 2 + i), 56}, {x - 8 * sinf(t * 2 + i), 98}, {x + 5 * sinf(t * 2 + i + 1), 136}}, 3.6f, rgb(0xffc0f0, .5f)); }
            p.glow(0, 0, 62, rgb(0xff9ae6, .3f)), p.shape({{-46 * s, 16}, {-42 * s, -20}, {0, -46 / s}, {42 * s, -20}, {46 * s, 16}, {23 * s, 9}, {0, 18}, {-23 * s, 9}}, rgb(0xff9ae0, .72f));
            p.ell(-14, -22, 12, 7, rgb(0xffffff, .4f), -24);
            p.pop();
        }
    }
    void back(Pic& p) override {
        unsigned keep = seed;
        seed = 41;
        p.sky({0, 0, W, H}, rgb(0x1aa0b4), rgb(0x06213f));
        for (int i = 0; i < 6; ++i) { float x = W * (.06f + i * .17f), w = rnd(50, 130) * k; p.shape({{x, -10}, {x + w, -10}, {x + w * 2.4f - 190 * k, H * .9f}, {x - 260 * k, H * .9f}}, rgb(0xd6fbff, .035f), false); }
        for (int n_ = 0; n_ < 2; ++n_) { vector<P2> v{{-20, H + 20}}; for (int i = 0; i <= 10; ++i) v.push_back({W * i / 10, H * (.7f + n_ * .07f) + rnd(-60, 50) * k}); v.push_back({W + 20, H + 20}); p.shape(v, n_ ? rgb(0x0b3a56) : rgb(0x0d4a66)); }
        vector<P2> v{{-20, H + 20}};
        for (int i = 0; i <= 12; ++i) v.push_back({W * i / 12, floor + rnd(-14, 18) * k});
        v.push_back({W + 20, H + 20}), p.shape(v, rgb(0x9c8a62)), p.sky({0, floor, W, H - floor}, rgb(0x06213f, .15f), rgb(0x06213f, .65f));
        for (int i = 0; i < 60; ++i) p.ell(rnd(0, W), rnd(floor + 30 * k, H), rnd(2, 6) * k, rnd(1, 3) * k, rgb(0xe8d9a8, .35f));
        const unsigned co[] = {0xd9576f, 0xe58b4a, 0xb05fc4};
        for (int i = 0; i < 6; ++i) { // corals
            float x = W * (.04f + i * .19f) + rnd(-40, 40) * k, y = floor + 26 * k;
            Col c = mix(rgb(co[i % 3]), rgb(0x0b3a56), .35f);
            for (int j = 0; j < 5; ++j) { float a = (-90 + (j - 2) * 24) * PI / 180, l = rnd(50, 105) * k; p.curve({{x, y}, {x + cosf(a) * l * .55f, y + sinf(a) * l * .7f}, {x + cosf(a) * l + (j - 2) * 6 * k, y + sinf(a) * l}}, 15 * k, c); p.ell(x + cosf(a) * l + (j - 2) * 6 * k, y + sinf(a) * l, 11 * k, 11 * k, mix(c, rgb(0xffffff), .15f)); }
        }
        p.shape({{W * .6f, floor + 40 * k}, {W * .62f, floor - 60 * k}, {W * .67f, floor - 88 * k}, {W * .73f, floor - 40 * k}, {W * .75f, floor + 40 * k}}, rgb(0x2c4a5c));
        seed = keep;
    }
};

// ================================================================ space
struct Space : Scene {
    struct S { float x, y, r, t, v; };
    vector<S> s;
    float t = 0, shot = 2;
    P2 star, dir, man, pull;
    P2 near_(const Bit& b) const override { return b.n < 100 ? P2{-.35f, -.35f} : b.n == 101 ? P2{1, 1} : P2{}; }
    Col lamp() const override { return rgb(0x9a86ff, .15f); }
    unsigned n = 0;
    Space(float w, float h) : Scene(w, h) {
        for (int i = 0; i < 22; ++i) s.push_back({rnd(.02f, .98f) * w, rnd(.03f, .9f) * h, rnd(2, 4.6f) * k, rnd(0, 9), rnd(.6f, 1.7f)}), bits.push_back({{s[i].x - s[i].r * 4, s[i].y - s[i].r * 4, s[i].r * 8, s[i].r * 8}, {}, true, i});
        bits.push_back({{}, {}, false, 100}), bits.push_back({{}, {}, true, 101});
        man = {w * .3f, h * .48f}, boxes();
    }
    void boxes() {
        float r = 150 * k;
        bits[22].box = {std::min(star.x, star.x - dir.x * 190 * k) - 8, std::min(star.y, star.y - dir.y * 190 * k) - 8, std::abs(dir.x) * 190 * k + 16, std::abs(dir.y) * 190 * k + 16};
        bits[23].box = {man.x - r, man.y - r, 2 * r, 2 * r};
    }
    void step(float dt, P2 m) override {
        ++n, t += dt, shot -= dt;
        if (deep) for (int i = 0; i < 2; ++i) { float& q = i ? pull.y : pull.x; q += (std::clamp((i ? m.y - man.y : m.x - man.x) * .22f, -150 * k, 150 * k) - q) * std::min(1.f, dt * .5f); } // he drifts to where somebody is
        for (size_t i = 0; i < s.size(); ++i) {
            float c = deep ? std::max(0.f, 1 - (std::abs(s[i].x - m.x) + std::abs(s[i].y - m.y)) / (260 * k)) : 0; // near ones twinkle
            s[i].t += dt * s[i].v * (1 + 4 * c), bits[i].dirty = c > 0 || (n + i) % 4 == 0;
        }
        if (shot < -1.1f) shot = rnd(4, 13), star = {rnd(.1f, .7f) * W, rnd(.02f, .3f) * H}, dir = {rnd(.75f, .95f), rnd(.25f, .5f)};
        if (shot < 0 && dir.x) star.x += dir.x * 1150 * k * dt, star.y += dir.y * 1150 * k * dt, bits[22].dirty = true;
        man.x = W * .3f + sinf(t * .13f) * 130 * k + pull.x, man.y = H * .48f + sinf(t * .21f) * 70 * k + pull.y, bits[23].dirty = n % 2 == 0;
        boxes();
    }
    void draw(Pic& p, Bit& b) override {
        if (b.n < 100) {
            S& a = s[b.n];
            float q = .45f + .55f * sinf(a.t * 2);
            q = std::max(.1f, q);
            p.glow(a.x, a.y, a.r * 3.6f, rgb(0xbcd4ff, .5f * q)), p.ell(a.x, a.y, a.r * .7f, a.r * .7f, rgb(0xffffff, .5f + .5f * q));
            p.line(a.x - a.r * 2.6f * q, a.y, a.x + a.r * 2.6f * q, a.y, 1.1f * k, rgb(0xffffff, .7f * q)), p.line(a.x, a.y - a.r * 2.6f * q, a.x, a.y + a.r * 2.6f * q, 1.1f * k, rgb(0xffffff, .7f * q));
        } else if (b.n == 100) {
            if (shot >= 0 || !dir.x) return;
            float a = std::max(0.f, 1 + shot / 1.1f);
            for (int i = 0; i < 6; ++i) p.line(star.x, star.y, star.x - dir.x * (190 - i * 30) * k, star.y - dir.y * (190 - i * 30) * k, (1 + i * .5f) * k, rgb(0xdfeaff, .2f * a));
            p.ell(star.x, star.y, 3.2f * k, 3.2f * k, rgb(0xffffff, a));
        } else { // an astronaut on a line
            p.push(man.x, man.y, k, k, sinf(t * .17f) * 26 - 12);
            float a = sinf(t * .8f) * 6;
            Col suit = rgb(0xeef1f7), sh = rgb(0xb7bfd0), or_ = rgb(0xff8a3c);
            p.rect({-40, -24, 80, 82}, rgb(0x9aa4b8), 16);
            p.curve({{-24, 46}, {-30, 78 + a}, {-26, 106}}, 28, sh), p.curve({{22, 46}, {30, 78 - a}, {40, 102}}, 28, suit);
            p.ell(-27, 112, 18, 12, or_), p.ell(43, 108, 18, 12, or_, -14);
            p.curve({{-30, -8}, {-62, 14 + a}, {-80, -14 + a}}, 24, sh), p.curve({{30, -8}, {66, -20 - a}, {84, -58 - a}}, 24, suit);
            p.ell(-82, -20 + a, 14, 14, or_), p.ell(86, -64 - a, 14, 14, or_);
            p.rect({-34, -28, 68, 84}, suit, 24), p.rect({-20, 10, 40, 24}, rgb(0x5b6a86), 6);
            for (int i = 0; i < 3; ++i) p.ell(-11 + i * 11.f, 22, 3.4f, 3.4f, i == 1 ? rgb(0x7bffb0) : or_);
            p.ell(0, -56, 42, 40, suit), p.ell(4, -55, 32, 28, rgb(0x16264d)), p.shape({{-16, -66}, {2, -78}, {22, -72}, {8, -64}, {-10, -54}}, rgb(0x9fd0ff, .65f)), p.ell(20, -42, 5, 4, rgb(0xffffff, .4f));
            p.pop();
        }
    }
    void back(Pic& p) override {
        unsigned keep = seed;
        seed = 5;
        p.sky({0, 0, W, H}, rgb(0x05060f), rgb(0x140c30));
        const unsigned c[] = {0x5a2f9e, 0x2342a0, 0x9e2f74, 0x1f6d8f};
        for (int i = 0; i < 9; ++i) p.glow(W * (.1f + .1f * i) + rnd(-90, 90) * k, H * (.75f - .06f * i) + rnd(-90, 90) * k, rnd(260, 480) * k, rgb(c[i % 4], .17f));
        for (int i = 0; i < 420; ++i) { float r = rnd() * rnd() * 1.9f * k + .5f; p.ell(rnd(0, W), rnd(0, H), r, r, rgb(rnd() > .8f ? 0xffe2b8 : 0xffffff, rnd(.25f, .95f))); }
        float x = W * .78f, y = H * .34f, r = 150 * k; // a planet with a ring, half of it behind
        auto ring = [&](bool front) { for (int j = 0; j < 4; ++j) { vector<P2> v; for (int i = 0; i <= 24; ++i) { float a = (front ? 0 : PI) + PI * i / 24, R = r * (1.55f + j * .12f), X = cosf(a) * R, Y = sinf(a) * R * .24f; v.push_back({x + X * .94f - Y * .34f * -1, y + X * -.2f + Y}); } p.curve(v, (j == 1 ? 13 : 8) * k, rgb(j % 2 ? 0xe9c9a0 : 0xbf94c9, .62f)); } };
        ring(false), p.glow(x, y, r * 1.5f, rgb(0xffb27a, .25f)), p.ell(x, y, r, r, rgb(0xe08a5b));
        for (int i = 0; i < 5; ++i) { float Y = -.62f + i * .31f, w = sqrtf(1 - Y * Y); p.ell(x, y + Y * r, w * r * .985f, r * .085f, i % 2 ? rgb(0xf2b083, .75f) : rgb(0xb9623f, .6f), -5); }
        p.ell(x + r * .3f, y + r * .28f, r * .19f, r * .1f, rgb(0x9e4a35, .75f), -5);
        for (int i = 0; i < 9; ++i) p.shape({{x - r * .2f - i * 7 * k, y - r}, {x - r * .98f, y - r * .3f}, {x - r * .98f, y + r * .3f}, {x - r * .2f - i * 7 * k, y + r}, {x - r * (.42f + i * .05f), y}}, rgb(0x0a0618, .1f));
        ring(true);
        p.ell(W * .12f, H * .2f, 38 * k, 38 * k, rgb(0xb8c0d4)), p.ell(W * .12f - 11 * k, H * .2f - 8 * k, 9 * k, 9 * k, rgb(0x98a1b8)), p.ell(W * .12f + 12 * k, H * .2f + 10 * k, 12 * k, 11 * k, rgb(0x9da6bc)), p.ell(W * .12f + 10 * k, H * .2f - 18 * k, 6 * k, 5 * k, rgb(0x98a1b8));
        seed = keep;
    }
};

// ================================================================ rain
struct Rain : Scene {
    struct D { float x, y, r, v, wait; };
    vector<D> d;
    struct L { float x, y, w, h; Col c; bool on; };
    vector<L> lights;
    unsigned n = 0;
    P2 near_(const Bit& b) const override { return b.n < 100 ? P2{-1, -1} : P2{}; } // the drops are on the pane, the town is behind it
    Col lamp() const override { return rgb(0xffd2a0, .13f); }
    Rain(float w, float h) : Scene(w, h) {
        for (int i = 0; i < 40; ++i) d.push_back({rnd(0, w), rnd(-.1f, 1) * h, rnd(5, 13) * k, 0, rnd(0, 14)}), bits.push_back({{}, {}, true, i});
        for (int i = 0; i < 8; ++i) lights.push_back({rnd(.05f, .95f) * w, rnd(.52f, .72f) * h, 11 * k, 15 * k, rgb(0xffd98a), true}), bits.insert(bits.begin(), {{lights[i].x - 3, lights[i].y - 3, lights[i].w + 6, lights[i].h + 6}, {}, true, 100 + i});
        boxes();
    }
    void boxes() { for (auto& b : bits) if (b.n < 100) { D& a = d[b.n]; float tail = std::min(70.f * k, a.v * .28f); b.box = {a.x - a.r - 3, a.y - a.r * 1.5f - tail - 3, 2 * a.r + 6, a.r * 2.7f + tail + 6}; } }
    void step(float dt, P2 m) override {
        ++n;
        for (auto& b : bits) {
            if (b.n >= 100) { L& l = lights[b.n - 100]; if (rnd() < dt * .12f) l.on = !l.on, b.dirty = true; continue; }
            D& a = d[b.n];
            a.wait -= dt;
            if (deep && a.wait > 0 && std::abs(a.x - m.x) + std::abs(a.y - m.y) < 70 * k) a.wait = 0; // a warm finger on the pane
            if (a.wait > 0) { if ((n + b.n) % 9 == 0) a.r = std::min(15 * k, a.r + .5f * k * dt * 9), b.dirty = true; continue; } // it grows until it is too heavy
            a.v += ((sinf(a.y * .02f / k + b.n) > -.2f ? 420 : 60) * k - a.v) * std::min(1.f, dt * 3), a.y += a.v * dt, a.x += sinf(a.y * .035f / k + b.n) * 16 * k * dt, a.r = std::max(5 * k, a.r - dt * 1.6f * k), b.dirty = true;
            if (a.y > H + 90 * k) a = {rnd(0, W), rnd(-.05f, .8f) * H, rnd(4, 9) * k, 0, rnd(2, 15)};
        }
        boxes();
    }
    void draw(Pic& p, Bit& b) override {
        if (b.n >= 100) { L& l = lights[b.n - 100]; p.rect({l.x, l.y, l.w, l.h}, l.on ? l.c : rgb(0x1a2238)); return; }
        D& a = d[b.n];
        float tail = std::min(70.f * k, a.v * .28f);
        if (tail > 6 * k) p.shape({{a.x, a.y - a.r - tail}, {a.x + a.r * .55f, a.y}, {a.x - a.r * .55f, a.y}}, rgb(0xcfe0ff, .13f), false);
        p.ell(a.x, a.y + 1.5f * k, a.r, a.r * 1.18f, rgb(0x050812, .5f)), p.ell(a.x, a.y, a.r * .94f, a.r * 1.12f, rgb(0x6f86b5, .55f));
        p.ell(a.x, a.y + a.r * .36f, a.r * .62f, a.r * .52f, rgb(0xdbe8ff, .5f)), p.ell(a.x - a.r * .32f, a.y - a.r * .42f, a.r * .24f, a.r * .24f, rgb(0xffffff, .92f));
    }
    void back(Pic& p) override {
        unsigned keep = seed;
        seed = 23;
        p.sky({0, 0, W, H}, rgb(0x0a1022), rgb(0x2b3358));
        p.glow(W * .5f, H * .8f, W * .5f, rgb(0xff9a6a, .2f));
        for (int l = 0; l < 3; ++l) // houses, the near ones darker
            for (float x = rnd(-60, 0) * k; x < W;) {
                float w = rnd(70, 170) * k, h = (rnd(170, 430) - l * 60) * k, y = H * (.78f + l * .06f) - h;
                p.rect({x, y, w, H - y}, l == 0 ? rgb(0x1c2546) : l == 1 ? rgb(0x141b36) : rgb(0x0c1125));
                for (float yy = y + 16 * k; yy < H * .93f; yy += 27 * k) for (float xx = x + 12 * k; xx < x + w - 16 * k; xx += 23 * k) if (rnd() > .67f) p.rect({xx, yy, 10 * k, 14 * k}, rgb(rnd() > .3f ? 0xffd27a : 0x9fc8ff, l == 0 ? .35f : .7f));
                x += w + rnd(-4, 26) * k;
            }
        const unsigned c[] = {0xffb35a, 0xff6a5a, 0x7ad0ff, 0xffe28a, 0xff8ad0};
        for (int i = 0; i < 34; ++i) { float r = rnd(16, 58) * k, x = rnd(0, W), y = H * rnd(.7f, 1); p.ell(x, y, r, r, rgb(c[i % 5], rnd(.05f, .17f))), p.ell(x, y, r * .9f, r * .9f, rgb(c[i % 5], .05f)); } // lights out of focus
        for (int i = 0; i < 420; ++i) { float r = rnd(.8f, 3.2f) * k, x = rnd(0, W), y = rnd(0, H); p.ell(x, y, r, r * 1.15f, rgb(0x9fb4e0, .28f)), p.ell(x - r * .3f, y - r * .3f, r * .35f, r * .35f, rgb(0xffffff, .55f)); } // fine drops on the pane
        seed = keep;
    }
};

// ================================================================ a valley whose light is that of the hour
struct Valley : Scene {
    struct Key { float at; unsigned top, low, tint; float light; }; // at: the part of the day this light belongs to
    struct Bird { float x, y, v, t; };
    vector<Bird> birds;
    P2 mill;
    float turn = 0, wait = 0, gust = 0, dusk = 0;
    P2 hand{-1, -1}; // where the mouse was
    int now = 0, fixed = 0; // fixed: always this minute of the day
    P2 near_(const Bit& b) const override { return b.n ? P2{.7f, .7f} : P2{}; }
    Col lamp() const override { return rgb(0xffd98a, .20f * dusk); }
    Valley(float w, float h, int fixed_ = 0) : Scene(w, h), fixed(fixed_) {
        mill = {W * .235f, H * .6f};
        bits.push_back({{mill.x - 118 * k, mill.y - 118 * k, 236 * k, 236 * k}, {}, true, 0});
        for (int i = 0; i < 5; ++i) birds.push_back({W * (.5f + .05f * (i % 3)), H * (.2f + .035f * i), rnd(30, 38) * k, rnd(0, 6)}), bits.push_back({{}, {}, true, i + 1});
        now = minute();
        for (auto& b : bits) box(b), b.was = b.box;
    }
    int minute() const {
        if (fixed) return fixed;
        SYSTEMTIME t = today();
#ifdef BARQ_PROF
        if (int n = (int)cfg.f("test.min", 0)) return n;
#endif
        return t.wHour * 60 + t.wMinute;
    }
    void box(Bit& b) { if (b.n) { Bird& a = birds[b.n - 1]; b.box = {a.x - 22 * k, a.y - 18 * k, 44 * k, 36 * k}; } }
    using Light = HourLight;
    static Light light_at(int min) {
        Light l{};
        sun_times(l.m);
        float up = (float)l.m[1], down = (float)std::max(l.m[4], l.m[1] + 200), t = (float)min;
        const Key keys[] = {{up - 80, 0x070b22, 0x1c2450, 0x0d1330, 0}, {up - 20, 0x2c2c66, 0xd9788a, 0x38305e, .25f}, {up + 25, 0x5a7fc4, 0xffc58f, 0x8a6a70, .6f}, {up + 110, 0x2f86dc, 0xbfe4ff, 0xffffff, 1},
            {down - 110, 0x3a86d4, 0xffe3b0, 0xffe9c8, .95f}, {down - 25, 0x4a4a9c, 0xff9a58, 0xc97a5e, .6f}, {down + 20, 0x2a2560, 0xe0607a, 0x4a3260, .25f}, {down + 80, 0x070b22, 0x1c2450, 0x0d1330, 0}};
        const int n = (int)std::size(keys);
        int i = 0;
        while (i < n && t >= keys[i].at) ++i;
        const Key &a = keys[i ? i - 1 : 0], &b = keys[i < n ? i : n - 1];
        float q = b.at > a.at ? std::clamp((t - a.at) / (b.at - a.at), 0.f, 1.f) : 0;
        l.top = mix(rgb(a.top), rgb(b.top), q), l.low = mix(rgb(a.low), rgb(b.low), q), l.tint = mix(rgb(a.tint), rgb(b.tint), q), l.light = a.light + (b.light - a.light) * q;
        l.sun = (t - up) / (down - up);
        return l;
    }
    virtual float cover() const { return 0; }  // how much of the sky is behind clouds
    virtual bool drawn() const { return true; } // has clouds that stand still
    virtual void shade(Light&) const {}
    virtual void sky_more(Pic&, const Light&) {} // behind the hills, and in front of everything
    virtual void front(Pic&, const Light&) {}
    Light light_now() const { Light l = light_at(now); shade(l); return l; }
    static Col lit(unsigned c, const Light& l, float far_ = 0) { // a colour of the day in this light
        Col d = rgb(c), n{d.r * l.tint.r, d.g * l.tint.g, d.b * l.tint.b, 1};
        return mix(mix(n, fade(l.tint, 1), .12f), l.low, far_);
    }
    void step(float dt, P2 q) override {
        int m = minute();
        if (std::abs(m - now) >= 4) now = m, stale = true; // every few minutes is enough
        if (deep) { // a quick hand makes some wind for the mill
            if (hand.x >= 0) gust = std::min(150.f, gust + (std::abs(q.x - hand.x) + std::abs(q.y - hand.y)) / k * .06f);
            hand = q, gust -= gust * std::min(1.f, dt * .6f);
        }
        turn += dt * (26 + gust), bits[0].dirty = true;
        float light = light_at(now).light;
        bool day = light > .3f && cover() < .9f;
        dusk = 1 - std::min(1.f, light * 2.4f);
        if (wait > 0) { wait -= dt; return; }
        bool any = false;
        for (size_t i = 0; i < birds.size(); ++i) {
            Bird& b = birds[i];
            if (!day && b.x < 0) continue;
            b.x += b.v * dt, b.t += dt, b.y += sinf(b.t * .7f) * 5 * k * dt, any |= b.x < W + 60 * k;
            bits[i + 1].dirty = true, box(bits[i + 1]);
        }
        if (!any && day) { float y = rnd(.12f, .34f) * H; wait = rnd(12, 40); for (size_t i = 0; i < birds.size(); ++i) birds[i].x = -60 * k - i * 46.f * k, birds[i].y = y + std::abs((int)i - 2) * 24 * k, birds[i].v = 36 * k; }
    }
    void draw(Pic& p, Bit& b) override {
        Light l = light_now();
        if (!b.n) {
            p.push(mill.x, mill.y, k, k, fmodf(turn, 360));
            Col wood = lit(0x6a4a35, l), sail = lit(0xf4ead6, l);
            for (int i = 0; i < 4; ++i) p.push(0, 0, 1, 1, i * 90.f), p.line(0, 0, 0, -108, 5, wood), p.shape({{3, -30}, {26, -34}, {26, -106}, {3, -106}}, sail, false), p.line(3, -54, 26, -56, 1.6f, wood), p.line(3, -80, 26, -81, 1.6f, wood), p.pop();
            p.ell(0, 0, 9, 9, wood), p.pop();
            return;
        }
        Bird& a = birds[b.n - 1];
        float f = sinf(a.t * 7) * 8;
        p.push(a.x, a.y, k, k), p.curve({{-17, -f}, {-8, -5 - f * .3f}, {0, 0}, {8, -5 - f * .3f}, {17, -f}}, 3, lit(0x26303c, l, .15f)), p.pop();
    }
    void ridge(Pic& p, float base, float amp, int n, Col c) {
        vector<P2> v{{-30, H + 30}, {-30, base * H}};
        for (int i = 0; i <= n; ++i) v.push_back({W * i / n, base * H + rnd(-amp, amp) * H});
        v.push_back({W + 30, base * H}), v.push_back({W + 30, H + 30}), p.shape(v, c);
    }
    void tree(Pic& p, float x, float y, float s, const Light& l, float far_) {
        p.rect({x - 3 * s, y - 14 * s, 6 * s, 20 * s}, lit(0x5a4030, l, far_));
        for (int i = 0; i < 3; ++i) p.shape({{x - (30 - i * 6) * s, y - (10 + i * 22) * s}, {x, y - (52 + i * 22) * s}, {x + (30 - i * 6) * s, y - (10 + i * 22) * s}}, lit(i % 2 ? 0x3f8a55 : 0x37794b, l, far_));
    }
    void back(Pic& p) override {
        unsigned keep = seed;
        seed = 77;
        Light l = light_now();
        const float clear = 1 - cover();
        p.sky({0, 0, W, H * .72f}, l.top, l.low), p.rect({0, H * .72f, W, H * .3f}, l.low);
        float night = 1 - std::min(1.f, l.light * 2.4f);
        for (int i = 0; i < 170; ++i) { float x = rnd(0, W), y = rnd(0, H * .55f), r = rnd(.7f, 2.1f) * k, a = rnd(.3f, .95f); if (night * clear > .02f) p.ell(x, y, r, r, rgb(0xffffff, a * night * clear)); }
        auto arc = [&](float q) { return P2{W * (.1f + .8f * q), H * (.6f - .47f * sinf(std::clamp(q, 0.f, 1.f) * PI))}; };
        if (l.sun > -.06f && l.sun < 1.06f && clear > .1f) {
            P2 s = arc(l.sun);
            float low = 1 - sinf(std::clamp(l.sun, 0.f, 1.f) * PI);
            Col c = fade(mix(rgb(0xfff6d8), rgb(0xffb066), low * low), clear);
            p.glow(s.x, s.y, 420 * k, fade(c, .5f)), p.glow(s.x, s.y, 150 * k, fade(c, .75f)), p.ell(s.x, s.y, 46 * k, 46 * k, c);
        }
        if (night > .15f && clear > .1f) {
            float len = (float)(1440 - l.m[4] + l.m[1]), q = fmodf((float)(now - l.m[4] + 1440), 1440) / std::max(60.f, len);
            P2 s = arc(std::clamp(q, 0.f, 1.f));
            p.glow(s.x, s.y, 260 * k, rgb(0xcfd8ff, .28f * night)), p.ell(s.x, s.y, 36 * k, 36 * k, rgb(0xf2f0dc, night)), p.ell(s.x - 11 * k, s.y - 8 * k, 8 * k, 7 * k, rgb(0xd6d3bd, night)), p.ell(s.x + 13 * k, s.y + 10 * k, 10 * k, 9 * k, rgb(0xd6d3bd, night));
        }
        if (drawn()) for (int i = 0; i < 6; ++i) { // clouds
            float x = rnd(0, W), y = rnd(.08f, .4f) * H, s = rnd(.7f, 1.5f) * k;
            Col c = mix(mix(rgb(0xffffff), l.low, .35f), l.top, night * .8f);
            for (int j = 0; j < 5; ++j) p.ell(x + (j - 2) * 44 * s, y - (2 - std::abs(j - 2)) * 13 * s, (46 - std::abs(j - 2) * 7) * s, (25 - std::abs(j - 2) * 4) * s, fade(c, .30f));
        }
        sky_more(p, l);
        ridge(p, .55f, .05f, 9, lit(0x7f97b8, l, .55f)), ridge(p, .61f, .035f, 8, lit(0x6f9a98, l, .35f)), ridge(p, .68f, .022f, 7, lit(0x6cae72, l, .16f));
        for (int i = 0; i < 26; ++i) { float x = rnd(0, W), s = rnd(.45f, .75f) * k; tree(p, x, H * rnd(.70f, .73f), s, l, .16f); }
        // the lake keeps the colours of the sky
        p.ell(W * .66f, H * .8f, W * .25f, H * .052f, lit(0x4a8a5c, l)), p.ell(W * .66f, H * .797f, W * .24f, H * .046f, mix(l.low, l.top, .45f));
        for (int i = 0; i < 9; ++i) { float x = W * rnd(.5f, .8f), y = H * rnd(.775f, .825f), w = rnd(30, 120) * k; p.line(x, y, x + w, y, 2 * k, fade(mix(l.low, rgb(0xffffff), .4f), .35f)); }
        // the mill
        p.shape({{mill.x - 40 * k, H * .8f}, {mill.x - 25 * k, mill.y - 6 * k}, {mill.x + 25 * k, mill.y - 6 * k}, {mill.x + 40 * k, H * .8f}}, lit(0xe9dcc4, l), false), p.shape({{mill.x - 33 * k, mill.y}, {mill.x, mill.y - 42 * k}, {mill.x + 33 * k, mill.y}}, lit(0xb5533f, l));
        Col glow = mix(lit(0x4a5a70, l), rgb(0xffd27a), night);
        p.rect({mill.x - 8 * k, mill.y + 62 * k, 16 * k, 22 * k}, glow, 7 * k);
        for (int i = 0; i < 3; ++i) { // a few houses
            float x = W * (.36f + i * .052f), y = H * (.79f + (i % 2) * .012f), s = k * (i == 1 ? 1.15f : .95f);
            p.rect({x - 34 * s, y - 44 * s, 68 * s, 50 * s}, lit(i == 1 ? 0xf2e2c8 : 0xe6cdb4, l)), p.shape({{x - 44 * s, y - 42 * s}, {x, y - 82 * s}, {x + 44 * s, y - 42 * s}}, lit(i == 1 ? 0xa84c3c : 0x8a5a4a, l));
            for (float q : {-17.f, 17.f}) p.rect({x + (q - 8) * s, y - 32 * s, 16 * s, 17 * s}, glow, 2 * s);
            if (night > .3f) p.glow(x, y - 22 * s, 90 * s, rgb(0xffc36a, .22f * night));
        }
        ridge(p, .86f, .016f, 6, lit(0x5da862, l));
        for (int i = 0; i < 12; ++i) { float x = (i < 6 ? rnd(0, .3f) : rnd(.7f, 1)) * W, s = rnd(1.1f, 1.7f) * k; tree(p, x, H * rnd(.9f, .95f), s, l, 0); }
        ridge(p, .945f, .012f, 6, lit(0x4b9455, l));
        const unsigned fl[] = {0xffd34d, 0xff7a8a, 0xffffff, 0xc79bff};
        for (int i = 0; i < 130; ++i) { float x = rnd(0, W), y = H * rnd(.955f, 1), r = rnd(1.6f, 3.6f) * k; p.ell(x, y, r, r, lit(fl[i % 4], l)); }
        front(p, l);
        seed = keep;
    }
};

// ================================================================ the same valley under the weather of outside
struct Weather_ : Valley { // Barq writes what it is like into "live.sky", "61:1": the code of the weather, and whether it is day
    enum { DROPS = 70, CLOUDS = 4 };
    struct D { float x, y, v, r; };
    struct C { float x, y, s, v; };
    vector<D> d;
    vector<C> c;
    int code = 0;
    bool sample = false;
    float t = 0, flash = 0, wait_ = 4, look_ = 0, bolt = .6f;
    static int code_of() { return _wtoi(cfg.s("live.sky", L"1").c_str()); }
    Weather_(float w, float h, int code_ = -1) : Valley(w, h, code_ >= 0 ? 1000 : 0), code(code_ >= 0 ? code_ : code_of()), sample(code_ >= 0) {
        for (int i = 0; i < CLOUDS; ++i) c.push_back({W * (i + rnd(.1f, .9f)) / (float)CLOUDS, H * rnd(.07f, .2f), rnd(.8f, 1.35f) * k, rnd(5, 11) * k}), bits.push_back({{}, {}, true, 100 + i});
        bits.push_back({{}, {}, true, 300});
        for (int i = 0; i < DROPS; ++i) d.push_back({rnd(0, W), rnd(0, H), rnd(.8f, 1.2f), rnd(.7f, 1.3f)}), bits.push_back({{}, {}, true, 200 + i});
        for (auto& b : bits) where(b);
    }
    bool fog() const { return code == 45 || code == 48; }
    bool snow() const { return (code >= 71 && code <= 77) || code == 85 || code == 86; }
    bool thunder() const { return code >= 95; }
    bool rain() const { return (code >= 51 && code <= 67) || (code >= 80 && code <= 82) || thunder(); }
    int many() const { // how many drops or flakes
        if (snow()) return code == 71 || code == 77 || code == 85 ? 40 : DROPS;
        if (!rain()) return 0;
        return code <= 55 ? 26 : code == 61 || code == 80 || code == 66 ? 42 : DROPS;
    }
    bool drawn() const override { return false; }
    float cover() const override { return rain() || snow() || fog() || code == 3 ? 1.f : code == 2 ? .45f : 0.f; }
    void shade(Light& l) const override {
        float g = thunder() ? .78f : rain() ? .62f : snow() ? .5f : fog() ? .7f : code == 3 ? .45f : 0;
        if (g <= 0) return;
        auto grey = [&](Col x, float bright) { float y = (x.r * .3f + x.g * .59f + x.b * .11f) * bright; return mix(x, Col{y * .94f, y, y * 1.07f, 1}, g); };
        float b = thunder() ? .55f : rain() ? .74f : 1.f;
        l.top = grey(l.top, b), l.low = grey(l.low, b), l.tint = grey(l.tint, rain() ? .86f : 1);
        if (snow() || fog()) l.low = mix(l.low, l.tint, .3f);
    }
    P2 near_(const Bit& b) const override { return b.n >= 200 ? P2{1, 1} : b.n >= 100 ? P2{.2f, .2f} : Valley::near_(b); }
    void where(Bit& b) { // its box
        if (b.n == 300) { b.box = flash > 0 ? Rc{W * bolt - 70 * k, H * .1f, 140 * k, H * .42f} : Rc{}; return; }
        if (b.n >= 200) {
            D& a = d[b.n - 200];
            if (b.n - 200 >= many()) b.box = {};
            else if (snow()) b.box = {a.x - 7 * k, a.y - 7 * k, 14 * k, 14 * k};
            else b.box = {a.x - 11 * k, a.y - 3 * k, 22 * k, 46 * k};
        } else if (b.n >= 100) {
            C& a = c[b.n - 100];
            if (code == 0 || fog() ? b.n > 100 : false) b.box = {};
            else b.box = {a.x - 150 * a.s, a.y - 62 * a.s, 300 * a.s, 106 * a.s};
        }
    }
    void step(float dt, P2 q) override {
        t += dt;
        if (!sample && (look_ -= dt) < 0) {
            look_ = 3;
            if (int n = code_of(); n != code) { code = n, stale = true; for (auto& b : bits) if (b.n >= 100) where(b), b.dirty = true; }
        }
        Valley::step(dt, q);
        bool wet = rain(), fall = wet || snow();
        if (fall) for (int i = 1; i <= 5; ++i) if (birds[i - 1].x > -50 * k) birds[i - 1].x = -60 * k, bits[i].dirty = true, box(bits[i]); // they have gone home
        for (auto& b : bits) {
            if (b.n < 100) continue;
            if (b.n == 300) {
                if (!thunder()) continue;
                if (flash > 0) { if ((flash -= dt) <= 0) b.dirty = true, where(b); }
                else if ((wait_ -= dt) < 0) wait_ = rnd(5, 16), flash = .16f, bolt = rnd(.2f, .85f), b.dirty = true, where(b);
            } else if (b.n >= 200) {
                if (b.n - 200 >= many()) continue;
                D& a = d[b.n - 200];
                if (wet) a.y += a.v * (code <= 55 ? 620 : 900) * k * dt, a.x -= a.v * 150 * k * dt;
                else a.y += a.v * 62 * k * dt, a.x += sinf(t * .9f + b.n) * 22 * k * dt;
                if (a.y > H + 8 * k || a.x < -20 * k) a.y = rnd(-60, -10) * k, a.x = rnd(0, 1.12f) * W;
                b.dirty = true, where(b);
            } else {
                C& a = c[b.n - 100];
                if (b.box.w <= 0) continue;
                float was = floorf(a.x);
                a.x += a.v * (rain() ? 2 : 1) * dt;
                if (a.x - 150 * a.s > W) a.x = -150 * a.s;
                if (floorf(a.x) != was) b.dirty = true, where(b); // not faster than a dot at a time
            }
        }
    }
    void draw(Pic& p, Bit& b) override {
        if (b.n < 100) return Valley::draw(p, b);
        if (b.box.w <= 0) return;
        Light l = light_now();
        float night = 1 - std::min(1.f, l.light * 2.4f);
        if (b.n == 300) {
            float x = W * bolt, y = H * .11f, s = H * .04f;
            unsigned keep = seed;
            seed = (unsigned)(bolt * 1000);
            vector<P2> v{{x, y}};
            for (int i = 1; i < 10; ++i) v.push_back({x + rnd(-46, 46) * k, y + s * i});
            seed = keep;
            return p.curve(v, 9 * k, rgb(0xcfd8ff, .25f), false), p.curve(v, 2.6f * k, rgb(0xffffff, .95f), false);
        }
        if (b.n >= 200) {
            D& a = d[b.n - 200];
            if (snow()) { float r = (1.8f + 2.6f * (a.r - .7f)) * k; p.ell(a.x, a.y, r * 1.6f, r * 1.6f, rgb(0xffffff, .22f)), p.ell(a.x, a.y, r, r, rgb(0xffffff, .92f)); }
            else p.line(a.x + 7 * k, a.y, a.x, a.y + 38 * k * a.r * .8f, 1.5f * k, mix(rgb(0xe6eef8, .45f), rgb(0x9fb2d8, .4f), night));
            return;
        }
        C& a = c[b.n - 100];
        bool dark = rain();
        Col base = mix(mix(rgb(dark ? 0x8a93a3 : 0xffffff), l.low, .3f), l.top, night * .75f);
        static const float bx[] = {-82, -34, 24, 78}, by[] = {2, -18, -10, 4}, br[] = {30, 40, 36, 28}; // one colour and a lighter top, as everything else here
        auto form = [&](float dy, float k2, Col c) { for (int j = 0; j < 4; ++j) p.ell(a.x + bx[j] * a.s, a.y + (by[j] + dy) * a.s, br[j] * 1.35f * k2 * a.s, br[j] * .86f * k2 * a.s, c); };
        p.ell(a.x, a.y + 12 * a.s, 118 * a.s, 23 * a.s, base), form(0, 1, base), form(-7, .74f, mix(base, rgb(0xffffff), dark ? .07f : .35f * (1 - night)));
    }
    void sky_more(Pic& p, const Light& l) override { // a closed sky
        if (cover() < .9f || fog()) return;
        float night = 1 - std::min(1.f, l.light * 2.4f);
        for (int n = 0; n < 3; ++n) { // three ceilings, each a little lower and lighter than the one before it
            Col c = mix(mix(mix(rgb(thunder() ? 0x3f4658 : rain() ? 0x6d7687 : 0xbfc7d2), l.low, .18f + .16f * (2 - n)), rgb(0xffffff), .03f), l.top, night * .7f);
            float low = H * (.27f - .08f * n);
            p.rect({0, 0, W, low}, c);
            for (float x = -60 * k; x < W + 60 * k;) { float s = rnd(70, 150) * k; p.ell(x, low + rnd(-12, 8) * k, s, s * rnd(.26f, .4f), c), x += s * rnd(.9f, 1.4f); }
        }
    }
    void front(Pic& p, const Light& l) override {
        if (snow()) { // it has been lying there for a while
            Col c = mix(rgb(0xf4f8ff), l.tint, .3f);
            p.sky({0, floorf(H * .5f), W, floorf(H * .7f) - floorf(H * .5f)}, fade(c, 0), fade(c, .55f)), p.rect({0, floorf(H * .7f), W, H}, fade(c, .55f));
            vector<P2> v{{-20, H + 20}, {-20, H * .95f}};
            for (int i = 0; i <= 8; ++i) v.push_back({W * i / 8, H * (.955f + rnd(-.01f, .01f))});
            v.push_back({W + 20, H + 20}), p.shape(v, mix(rgb(0xf6faff), l.tint, .35f));
        }
        if (fog()) {
            Col c = mix(rgb(0xe6ebf0), l.tint, .4f);
            const float at[] = {.1f, .42f, .6f, .7f, .8f, 1}, a[] = {0, .62f, .45f, .6f, .38f, .2f}; // banks of it
            for (int i = 0; i < 5; ++i) p.sky({0, floorf(H * at[i]), W, floorf(H * at[i + 1]) - floorf(H * at[i])}, fade(c, a[i]), fade(c, a[i + 1]));
        }
        if (rain()) p.rect({0, H * .5f, W, H * .5f}, fade(mix(rgb(0x6a7688), l.tint, .3f), .13f));
    }
};

// ================================================================ the sound
struct Music : Scene {
    vector<float> now, to, shown;
    float level = 0, top = 0, t = 0, base;
    unsigned n = 0;
    Music(float w, float h) : Scene(w, h), base(floorf(h * .74f)) {
        int c = std::clamp((int)(w / (34 * k)), 16, 64);
        now.assign(c, 0), to.assign(c, 0), shown.assign(c, -1);
        for (int i = 0; i < c; ++i) bits.push_back({{}, {}, true, i});
        for (auto& b : bits) box(b), b.was = b.box;
    }
    float tall(int i) const { return std::round((8 + 300 * now[i]) * k); }
    void box(Bit& b) { float cw = W / now.size(), h_ = tall(b.n); b.box = {floorf(b.n * cw + cw * .2f), base - h_, floorf(cw * .6f), h_ + std::ceil(h_ * .36f) + 4}; }
    Col ink(int i) const { float q = (float)i / now.size(); return q < .5f ? mix(rgb(0x38d6ff), rgb(0x9a6bff), q * 2) : mix(rgb(0x9a6bff), rgb(0xff6aa8), q * 2 - 1); }
    void step(float dt, P2) override {
        ++n, t += dt;
        float v = live ? loud_now() : .7f;
        top = std::max(v, top - dt * .05f), level = v / std::max(.08f, top); // soft music moves it as well as loud music
        bool hit = v > .004f;
        for (int i = 0; i < (int)now.size(); ++i) {
            float mid = 1 - std::abs((i + .5f) / now.size() * 2 - 1), wave = .5f + .28f * sinf(t * (2.1f + i % 5 * .5f) + i * 1.7f) + .22f * sinf(t * (4.3f + i % 3) - i * .9f);
            to[i] = hit ? level * level * (.25f + .75f * mid) * wave : 0;
            now[i] += (to[i] - now[i]) * std::min(1.f, dt * (to[i] > now[i] ? 16 : 5));
            if (now[i] < .004f) now[i] = 0;
            if (tall(i) == shown[i]) continue; // silence costs nothing
            shown[i] = tall(i), bits[i].dirty = true, box(bits[i]);
        }
    }
    bool cuts() const override { return true; }
    void put(uint32_t* o, RECT c, Bit& b) override {
        int l = std::max<int>(c.left, (int)b.box.x), r = std::min<int>(c.right, (int)b.box.r()), h_ = (int)tall(b.n), y0 = (int)base, cw = c.right - c.left;
        Col k_ = ink(b.n);
        uint32_t full = 0xff000000 | (uint32_t)(k_.r * 255) << 16 | (uint32_t)(k_.g * 255) << 8 | (uint32_t)(k_.b * 255);
        for (int y = std::max<int>(c.top, y0 - h_); y < std::min<int>(c.bottom, y0); ++y) std::fill_n(o + (size_t)(y - c.top) * cw + l - c.left, std::max(0, r - l), full);
        int low = (int)std::ceil(h_ * .36f);
        for (int y = std::max<int>(c.top, y0 + 4); y < std::min<int>(c.bottom, y0 + 4 + low); ++y) { // and in the water
            uint32_t a = (uint32_t)(70 * (1 - (float)(y - y0 - 4) / low)), q = 256 - a;
            uint32_t rb = (full & 0xff00ff) * a, g = (full & 0xff00) * a;
            for (int x = l; x < r; ++x) { uint32_t& d = o[(size_t)(y - c.top) * cw + x - c.left]; d = 0xff000000 | (((d & 0xff00ff) * q + rb) >> 8 & 0xff00ff) | (((d & 0xff00) * q + g) >> 8 & 0xff00); }
        }
    }
    void draw(Pic& p, Bit& b) override {
        float h_ = tall(b.n);
        p.rect({b.box.x, base - h_, b.box.w, h_}, ink(b.n)), p.sky({b.box.x, base + 4, b.box.w, std::ceil(h_ * .36f)}, fade(ink(b.n), .27f), fade(ink(b.n), 0));
    }
    void back(Pic& p) override {
        unsigned keep = seed;
        seed = 13;
        p.sky({0, 0, W, base}, rgb(0x0b0a24), rgb(0x3b1a5e));
        for (int i = 0; i < 150; ++i) { float r = rnd(.6f, 1.9f) * k, a = rnd(.2f, .8f); p.ell(rnd(0, W), rnd(0, base * .75f), r, r, rgb(0xffffff, a)); }
        float r = 210 * k, x = W / 2, y = base - 150 * k;
        p.glow(x, y, 520 * k, rgb(0xff5f9e, .34f)), p.ell(x, y, r, r, rgb(0xff7f7a)), p.ell(x, y - 24 * k, r * .93f, r * .87f, rgb(0xffa66a, .5f));
        for (int i = 0; i < 5; ++i) p.rect({x - r - 4, y + (8 + i * 34) * k, 2 * r + 8, (5 + i * 2.6f) * k}, mix(rgb(0x2c1652), rgb(0x3b1a5e), i / 5.f)); // stripes
        for (int n_ = 0; n_ < 2; ++n_) {
            vector<P2> v{{-20, base}};
            for (int i = 0; i <= 14; ++i) { float q = std::abs(i / 7.f - 1); v.push_back({W * i / 14, base - (20 + q * (n_ ? 110 : 190)) * k * rnd(.6f, 1.15f)}); }
            v.push_back({W + 20, base}), p.shape(v, rgb(n_ ? 0x160d36 : 0x221247), false);
        }
        p.sky({0, base, W, H - base}, rgb(0x1a1040), rgb(0x07061a)), p.glow(x, base, 330 * k, rgb(0xff5f9e, .12f));
        for (int i = 0; i < 9; ++i) { float w = (190 - i * 17) * k * rnd(.7f, 1.1f); p.line(x - w, base + (16 + i * 21) * k, x + w, base + (16 + i * 21) * k, 3 * k, rgb(0xff8f86, .30f - i * .028f)); } // the sun in the water
        p.rect({0, base, W, 2 * k}, rgb(0xff8ac0, .5f));
        seed = keep;
    }
};

HourLight hour_light(int minute) { return Valley::light_at(minute); }

std::unique_ptr<Scene> scene_make(const wstring& k, int w, int h) {
    if (k.rfind(L"make:", 0) == 0) return made_scene(k, w, h);
    seed = 7;
    if (k == L"zombies") return std::make_unique<Zombies>((float)w, (float)h);
    if (k == L"eyes") return std::make_unique<Eyes>((float)w, (float)h);
    if (k == L"sea") return std::make_unique<Sea>((float)w, (float)h);
    if (k == L"space") return std::make_unique<Space>((float)w, (float)h);
    if (k == L"day" || k == L"day:sample") return std::make_unique<Valley>((float)w, (float)h, k == L"day" && !demo ? 0 : 1000);
    if (k == L"weather") return std::make_unique<Weather_>((float)w, (float)h, demo ? 61 : -1);
    if (k.rfind(L"weather:", 0) == 0) return std::make_unique<Weather_>((float)w, (float)h, _wtoi(k.c_str() + 8));
    if (k == L"music") return std::make_unique<Music>((float)w, (float)h);
    if (k == L"rain") return std::make_unique<Rain>((float)w, (float)h);
    return nullptr;
}
void scene_still(Pic& p, const wstring& kind, int w, int h) {
    auto s = scene_make(kind, w, h);
    if (!s) return;
    for (int i = 0; i < 60; ++i) s->step(.066f, {w * .46f, h * .3f});
    s->back(p);
    for (auto& b : s->bits) s->draw(p, b);
}
bool selftest_scenes() { // what a step moves stays inside the box that is painted again
    bool ok = scene_kinds.size() == 8;
    vector<wstring> kinds;
    for (auto& k : scene_kinds) kinds.push_back(k.id);
    for (const wchar_t* c : {L"weather:0", L"weather:2", L"weather:45", L"weather:65", L"weather:75", L"weather:95"}) kinds.push_back(c);
    for (int deep = 0; deep < 2; ++deep) for (auto& k : kinds) {
        auto s = scene_make(k, 480, 270);
        if (!s) return false;
        s->deep = deep;
        vector<uint32_t> back = pic_pixels(480, 270, [&](Pic& p) { s->back(p); });
        for (int i = 0; i < 45; ++i) {
            s->step(.066f, {200 + (deep ? i * 4.f : 0), 90});
            if (i % 15) continue;
            for (auto& b : s->bits) {
                auto one = pic_pixels(480, 270, [&](Pic& p) { s->back(p), s->draw(p, b); });
                if (s->cuts()) { // from ready parts it looks the same as drawn
                    auto two = back;
                    s->put(two.data(), {0, 0, 480, 270}, b);
                    double off = 0, all = 1;
                    for (size_t q = 0; q < two.size(); ++q) if (one[q] != back[q] || two[q] != back[q]) ++all, off += std::abs((int)(one[q] >> 8 & 255) - (int)(two[q] >> 8 & 255));
                    if (all > 1500 && off / all > 14) ok = false;
#ifdef BARQ_PROF
                    if (all > 1500 && off / all > 14) wprintf(L"  bit %d at %d: %.1f off on %.0f dots\n", b.n, i, off / all, all);
#endif
                    one = two;
                }
                for (int y = 0; y < 270; ++y) for (int x = 0; x < 480; ++x)
                    if (one[y * 480 + x] != back[y * 480 + x] && (x + 1 < b.box.x || y + 1 < b.box.y || x > b.box.r() + 1 || y > b.box.b() + 1)) ok = false;
            }
        }
    }
    return ok;
}
