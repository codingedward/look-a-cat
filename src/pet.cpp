#include "pet.h"
#include <cstring>

namespace {

constexpr float kPi = 3.14159265f;
constexpr float kGravity = 520.f;
constexpr float kWalk = 28.f;
constexpr float kRun = 78.f;
constexpr int kCatW = 64, kCatH = 56, kCatOX = 32, kCatOY = 50;
constexpr float kKittenScale = 0.62f, kKittenHead = 0.82f;
constexpr size_t kMaxToys = 6;

float Lerp(float a, float b, float t) { return a + (b - a) * t; }
float Smooth(float t) { t = std::clamp(t, 0.f, 1.f); return t * t * (3 - 2 * t); }
float Sgn(float v) { return v < 0 ? -1.f : 1.f; }
// 0 at walking pace, 1 at a run, easing between so the gait changes smoothly with speed.
float RunBlend(float speed) { return Smooth((speed - 38) / 20); }

static_assert(sizeof(Pose) % sizeof(float) == 0, "Pose must be all floats");
Pose LerpPose(const Pose& a, const Pose& b, float t) {
    Pose r;
    const float* pa = reinterpret_cast<const float*>(&a);
    const float* pb = reinterpret_cast<const float*>(&b);
    float* pr = reinterpret_cast<float*>(&r);
    for (size_t i = 0; i < sizeof(Pose) / sizeof(float); ++i) pr[i] = Lerp(pa[i], pb[i], t);
    return r;
}

// Re-aims a leg (keeping its length) by angle a from vertical; positive = forward.
void SwingLeg(Leg& l, float a, float lift) {
    float len = l.fy - l.ty;
    l.fx = l.tx + std::sin(a) * len;
    l.fy = l.ty + std::cos(a) * len - lift;
}

// ---------------------------------------------------------------- poses
// Local coordinates: origin at the feet, +x is the direction the cat faces, -y is up.

Pose PoseStand() {
    Pose p{};
    p.bx = 0; p.by = -10; p.brx = 9; p.bry = 4.6f;
    p.hx = 9.5f; p.hy = -16;
    p.legs[0] = { 6, -9, 6.5f, -1.4f };
    p.legs[1] = { 4.5f, -9, 4.5f, -1.4f };
    p.legs[2] = { -5.5f, -9, -5.5f, -1.4f };
    p.legs[3] = { -7, -9, -7, -1.4f };
    p.tailX = -8; p.tailY = -11.5f; p.tailAng = 1.0f; p.tailCurl = 0.12f; p.tailSway = 1; p.tailR = 1.3f;
    p.legsVis = 1;
    return p;
}

Pose PoseWalk(float ph) {
    Pose p = PoseStand();
    const float offs[4] = { 0, kPi, kPi, 0 };
    for (int i = 0; i < 4; ++i) {
        float s = ph + offs[i];
        SwingLeg(p.legs[i], 0.42f * std::sin(s), std::max(0.f, std::cos(s)) * 1.6f);
    }
    p.by += 0.35f * std::sin(2 * ph);
    p.hy += 0.35f * std::sin(2 * ph + 0.6f);
    p.tailAng = 0.8f;
    return p;
}

Pose PoseRun(float ph) {
    Pose p = PoseStand();
    p.brx = 10; p.bx = -0.5f; p.hx = 10.5f; p.hy = -15;
    float bob = 1.6f * std::max(0.f, std::sin(ph));
    const float offs[4] = { 0, 0.5f, kPi, kPi + 0.5f };
    for (int i = 0; i < 4; ++i) {
        Leg& l = p.legs[i];
        float len = l.fy - l.ty;
        l.ty -= bob;
        l.fy = l.ty + len;
        float s = ph + offs[i];
        SwingLeg(l, 0.8f * std::sin(s), std::max(0.f, std::cos(s)) * 2.5f);
    }
    p.by -= bob; p.hy -= bob * 0.6f;
    p.bang = 0.07f * std::sin(ph);
    p.tailX = -8.5f; p.tailY = -11 - bob;
    p.tailAng = 0.35f; p.tailCurl = 0.04f; p.tailSway = 0.3f;
    return p;
}

Pose PoseSit() {
    Pose p = PoseStand();
    p.bx = -2; p.by = -9.5f; p.brx = 5; p.bry = 7; p.bang = 0.25f;
    p.hx = 2.5f; p.hy = -19.5f;
    p.hauX = -3.5f; p.hauY = -4.5f; p.hauR = 4.5f;
    p.legs[0] = { 2.5f, -8, 3, -1.4f };
    p.legs[1] = { 1, -8, 1.2f, -1.4f };
    p.legs[2] = { -1, -3, 1, -1.4f };
    p.legs[3] = { -5, -3, -5, -1.4f };
    p.tailX = -6; p.tailY = -3; p.tailAng = -0.1f; p.tailCurl = 0.18f; p.tailSway = 0.6f;
    return p;
}

Pose PoseSleep(float t) {
    Pose p = PoseStand();
    float breath = 0.4f * std::sin(t * 1.6f);
    p.bx = 0; p.by = -5 - breath * 0.5f; p.brx = 10; p.bry = 5 + breath;
    p.hx = 8; p.hy = -6.5f;
    p.hauX = -4; p.hauY = -4; p.hauR = 4;
    for (Leg& l : p.legs) { l.ty = -4; l.fy = -1.4f; }
    p.legsVis = 0;
    p.tailX = -9; p.tailY = -5; p.tailAng = -0.9f; p.tailCurl = -0.42f; p.tailSway = 0.15f;
    p.tailFront = 1;
    p.earsBack = 0.3f;
    return p;
}

Pose PoseCrouch(float t, float wiggle) {
    Pose p = PoseStand();
    float wg = std::sin(t * 25) * 0.6f * wiggle;
    p.bx = -1 + wg; p.by = -6.5f; p.brx = 10; p.bry = 4; p.bang = 0.08f;
    p.hx = 9.5f; p.hy = -9;
    p.legs[0] = { 6, -5, 8, -1.4f };
    p.legs[1] = { 4.5f, -5, 6.5f, -1.4f };
    p.legs[2] = { -6 + wg, -5, -4, -1.4f };
    p.legs[3] = { -7.5f + wg, -5, -5.5f, -1.4f };
    p.tailX = -9 + wg; p.tailY = -7; p.tailAng = 0.05f; p.tailCurl = 0.02f; p.tailSway = 0.4f;
    return p;
}

Pose PoseAir(float vy) {
    Pose p = PoseStand();
    p.by = -11; p.brx = 10.5f; p.bry = 4; p.bang = std::clamp(vy * 0.0025f, -0.35f, 0.35f);
    p.hx = 10.5f; p.hy = -15;
    p.legs[0] = { 6, -10, 12.5f, -9 };
    p.legs[1] = { 5, -10, 11.5f, -7.5f };
    p.legs[2] = { -6, -10, -12, -6 };
    p.legs[3] = { -7, -10, -12.5f, -7.5f };
    p.tailAng = 0.3f; p.tailCurl = 0; p.tailSway = 0;
    return p;
}

Pose PoseStartled() {
    Pose p = PoseStand();
    p.by = -14; p.brx = 8; p.bry = 5.5f;
    p.hx = 8.5f; p.hy = -16;
    p.legs[0] = { 5, -11, 5.5f, -1.4f };
    p.legs[1] = { 3.5f, -11, 3.5f, -1.4f };
    p.legs[2] = { -5, -11, -5.5f, -1.4f };
    p.legs[3] = { -6.5f, -11, -7, -1.4f };
    p.tailX = -7.5f; p.tailY = -15; p.tailAng = 1.3f; p.tailCurl = -0.1f; p.tailSway = 0; p.tailR = 2.0f;
    p.earsBack = 1;
    return p;
}

Pose PoseFall() {
    Pose p = PoseStand();
    p.by = -12;
    p.legs[0] = { 6, -10, 8, -2 };
    p.legs[1] = { 4.5f, -10, 6.5f, -2.5f };
    p.legs[2] = { -6, -10, -8, -2 };
    p.legs[3] = { -7, -10, -9.5f, -2.5f };
    p.tailAng = 1.3f; p.tailSway = 0.5f;
    p.earsBack = 0.6f;
    return p;
}

Pose PoseLand() {
    Pose p = PoseCrouch(0, 0);
    p.by = -7; p.brx = 10.5f;
    return p;
}

Pose PoseHeld(float t) {
    Pose p = PoseStand();
    float sw = std::sin(t * 3) * 1.2f;
    p.bx = 0; p.by = -11; p.brx = 4.2f; p.bry = 8; p.bang = 0.1f;
    p.hx = 1; p.hy = -22;
    p.legs[0] = { 2, -15, 3 + sw, -8 };
    p.legs[1] = { 0.5f, -15, 1.5f + sw, -8.5f };
    p.legs[2] = { 0, -5, 0.5f + sw * 0.6f, 1.5f };
    p.legs[3] = { -1.5f, -5, -1.5f + sw * 0.6f, 1 };
    p.tailX = -1; p.tailY = -4; p.tailAng = -1.3f; p.tailCurl = 0.25f; p.tailSway = 0.5f;
    p.earsBack = 0.5f;
    return p;
}

Pose PoseBat(float s) {
    Pose p = PoseStand();
    p.by = -9.5f; p.hy = -15.5f;
    float a = Lerp(1.45f, 0.35f, Smooth(s));
    Leg& l = p.legs[0];
    l = { 7, -9, 7, -1.4f };
    SwingLeg(l, a, 0);
    p.tailSway = 1.5f;
    return p;
}

Pose PoseGroom(float t) {
    Pose p = PoseSit();
    p.hy += 1.5f; p.hx += 0.5f;
    p.legs[0].fx = p.hx + 2.5f;
    p.legs[0].fy = p.hy + 3.5f + std::sin(t * 9) * 0.8f;
    p.tongue = 1;
    p.tailSway = 0.3f;
    return p;
}

// Curled into a ball for tumbling; DrawCat rotates it by Pose::roll about the body center.
Pose PoseBall() {
    Pose p = PoseStand();
    p.bx = 0; p.by = -7.2f; p.brx = 6.8f; p.bry = 6.2f; p.bang = 0;
    p.hx = 5; p.hy = -9;
    p.legs[0] = { 3, -5, 6, -3.2f };
    p.legs[1] = { 2, -5, 5, -2.2f };
    p.legs[2] = { -3, -5, -6, -3.2f };
    p.legs[3] = { -2, -4.5f, -5, -2.2f };
    // Tail hugs the body so nothing pokes through the ground as the ball turns.
    p.tailX = -5; p.tailY = -10; p.tailAng = 1.2f; p.tailCurl = -0.55f; p.tailSway = 0;
    p.earsBack = 0.3f;
    return p;
}

Pose PoseStretch() {
    Pose p = PoseStand();
    p.by = -8; p.brx = 10; p.bry = 4.2f; p.bang = 0.3f;
    p.hx = 11.5f; p.hy = -8.5f;
    p.legs[0] = { 6, -5, 13, -1.4f };
    p.legs[1] = { 5, -5, 11.5f, -1.4f };
    p.legs[2] = { -6.5f, -11, -6.5f, -1.4f };
    p.legs[3] = { -8, -11, -8, -1.4f };
    p.tailX = -8; p.tailY = -13; p.tailAng = 1.35f; p.tailCurl = 0.05f;
    return p;
}

// ---------------------------------------------------------------- drawing

// Body proportions: kittens are drawn smaller with a relatively bigger head, and a lighter coat
// is a palette remap so kittens can differ from mom without extra colors.
struct CatLook {
    float scale = 1, head = 1;
    bool stripes = true, lightCoat = false;
};

void DrawCat(Sprite& s, const Pose& p0, Eyes eyes, float lookX, float lookY, float t, const CatLook& look, bool clampTail) {
    s.clear();
    // Tumbling rotates every body point about the body center; head features rotate below.
    Pose p = p0;
    const float rc = std::cos(p0.roll), rs = std::sin(p0.roll);
    const bool rolling = std::fabs(std::remainder(p0.roll, 6.2831853f)) > 0.01f;
    if (rolling) {
        auto rot = [&](float& x, float& y) {
            float dx = x - p0.bx, dy = y - p0.by;
            x = p0.bx + dx * rc - dy * rs;
            y = p0.by + dx * rs + dy * rc;
        };
        for (Leg& l : p.legs) { rot(l.tx, l.ty); rot(l.fx, l.fy); }
        rot(p.hx, p.hy);
        rot(p.hauX, p.hauY);
        rot(p.tailX, p.tailY);
        p.bang += p0.roll;
        p.tailAng += p0.roll;
        clampTail = false;
    }
    const float ox = kCatOX, oy = kCatOY, S = look.scale, H = look.head;
    auto X = [&](float v) { return ox + v * S; };
    auto Y = [&](float v) { return oy + v * S; };
    const bool legs = p.legsVis > 0.5f;
    const float legR = std::max(1.0f, 1.4f * S), pawR = std::max(0.9f, 1.2f * S);

    if (legs) {
        for (int i : { 1, 3 }) {
            const Leg& l = p.legs[i];
            s.capsule(X(l.tx), Y(l.ty), X(l.fx), Y(l.fy), legR, P_FUR_DARK);
        }
    }

    auto tail = [&] {
        float x = p.tailX, y = p.tailY, a = p.tailAng;
        const int n = 7;
        const float seg = 1.9f, r = std::max(0.8f, p.tailR * S);
        for (int i = 0; i < n; ++i) {
            a += p.tailCurl + p.tailSway * 0.22f * std::sin(t * 2.4f - i * 0.6f);
            float nx = x - std::cos(a) * seg, ny = y - std::sin(a) * seg;
            if (clampTail) ny = std::min(ny, -1.2f);
            bool tip = i >= n - 2;
            s.capsule(X(x), Y(y), X(nx), Y(ny), r * (tip ? 0.9f : 1.0f), tip ? P_FUR_DARK : P_FUR);
            x = nx; y = ny;
        }
    };
    if (p.tailFront < 0.5f) tail();

    s.ellipse(X(p.bx), Y(p.by), p.brx * S, p.bry * S, p.bang, P_FUR);
    const float cs = std::cos(p.bang), sn = std::sin(p.bang);
    {
        float d = p.bry * 0.45f;
        s.ellipse(X(p.bx - sn * d + 0.5f), Y(p.by + cs * d), p.brx * 0.65f * S, p.bry * 0.5f * S, p.bang, P_FUR_LIGHT);
    }
    if (look.stripes && p.brx >= p.bry) {
        for (int k = -1; k <= 1; ++k) {
            float u = k * 3.2f - 0.5f;
            float v0 = -p.bry * 0.9f, v1 = -p.bry * 0.4f;
            s.capsule(X(p.bx + u * cs - v0 * sn), Y(p.by + u * sn + v0 * cs),
                      X(p.bx + u * cs - v1 * sn), Y(p.by + u * sn + v1 * cs), 0.7f, P_FUR_DARK);
        }
    }

    if (p.hauR > 0.3f) s.circle(X(p.hauX), Y(p.hauY), p.hauR * S, P_FUR);

    if (legs) {
        for (int i : { 0, 2 }) {
            const Leg& l = p.legs[i];
            s.capsule(X(l.tx), Y(l.ty), X(l.fx), Y(l.fy), legR, P_FUR);
            s.circle(X(l.fx), Y(l.fy), pawR, P_FUR_LIGHT);
        }
    }

    // head (kittens get a bigger head relative to the body, lifted a touch so it doesn't swallow the neck)
    const float hx = X(p.hx), hy = Y(p.hy) - (H - S) * 3, eb = p.earsBack;
    struct Pt { float x, y; };
    // A point on the head, given as an offset in head units; rotates with the body when tumbling.
    auto HP = [&](float dx, float dy) { return Pt{ hx + (dx * rc - dy * rs) * H, hy + (dx * rs + dy * rc) * H }; };
    auto tri = [&](Pt a, Pt b, Pt c, uint8_t col) { s.tri(a.x, a.y, b.x, b.y, c.x, c.y, col); };
    tri(HP(-4.4f, -1.2f), HP(-0.6f, -4.7f), HP(-4.0f - eb * 2.0f, -8.4f + eb * 3.2f), P_FUR);
    tri(HP(0.4f, -4.9f), HP(4.2f, -2.4f), HP(2.9f - eb * 2.6f, -8.6f + eb * 3.2f), P_FUR);
    tri(HP(1.3f, -4.4f), HP(3.4f, -3.0f), HP(2.7f - eb * 2.4f, -6.9f + eb * 2.8f), P_PINK);
    s.circle(hx, hy, 5.0f * H, P_FUR);
    { Pt m = HP(2.6f, 2.1f); s.ellipse(m.x, m.y, 2.5f * H, 1.7f * H, p0.roll, P_FUR_LIGHT); }
    { Pt n = HP(4.3f, 0.9f); s.setf(n.x, n.y, P_PINK); }

    const int lx = int(std::lround(lookX)), ly = int(std::lround(lookY));
    for (float ex : { -1.6f, 2.4f }) {
        Pt e = HP(ex, -1.2f);
        int x = int(std::floor(e.x)), y = int(std::floor(e.y));
        switch (eyes) {
        case Eyes::Open:
            s.set(x + lx, y + ly, P_EYE); s.set(x + lx, y + ly + 1, P_EYE);
            break;
        case Eyes::Wide:
            s.set(x, y, P_WHITE); s.set(x + 1, y, P_EYE); s.set(x, y + 1, P_EYE); s.set(x + 1, y + 1, P_EYE);
            break;
        case Eyes::Closed:
            s.set(x, y + 1, P_OUTLINE); s.set(x + 1, y + 1, P_OUTLINE);
            break;
        case Eyes::Happy:
            s.set(x - 1, y + 1, P_OUTLINE); s.set(x, y, P_OUTLINE); s.set(x + 1, y + 1, P_OUTLINE);
            break;
        }
    }
    if (p.mouth > 0.5f) {
        Pt m = HP(3.2f, 3.2f), t2 = HP(3.2f, 3.6f);
        s.circle(m.x, m.y, 1.2f * H, P_OUTLINE);
        s.setf(t2.x, t2.y, P_PINK);
    }
    if (p.tongue > 0.5f) {
        Pt a = HP(4.6f, 3.0f), b2 = HP(4.6f, 3.9f);
        s.setf(a.x, a.y, P_PINK);
        s.setf(b2.x, b2.y, P_PINK);
    }
    if (p.tailFront >= 0.5f) tail();
    if (look.lightCoat) {
        for (uint8_t& v : s.px) {
            if (v == P_FUR) v = P_FUR_LIGHT;
            else if (v == P_FUR_DARK) v = P_FUR;
            else if (v == P_FUR_LIGHT) v = P_WHITE;
        }
    }
    s.outline(P_OUTLINE);
}
void DrawYarn(Sprite& s, const Toy& t) {
    s.resize(16, 16);
    const float c = 8, r = t.r;
    s.circle(c, c, r, P_YARN);
    const float cs = std::cos(t.angle), sn = std::sin(t.angle);
    const float ri = (r - 0.6f) * (r - 0.6f);
    for (int y = 0; y < s.h; ++y)
        for (int x = 0; x < s.w; ++x) {
            float dx = x + 0.5f - c, dy = y + 0.5f - c;
            if (dx * dx + dy * dy > ri) continue;
            float u = dx * cs + dy * sn, v = -dx * sn + dy * cs;
            float w = u + 0.12f * v * v;
            if (std::fmod(w + 30.f, 2.6f) < 0.9f) s.set(x, y, P_YARN_DARK);
        }
    float a0 = t.angle + 2.2f, a1 = t.angle + 3.4f;
    float px0 = c + std::cos(a0) * r, py0 = c + std::sin(a0) * r;
    s.capsule(px0, py0, px0 + std::cos(a1) * 3, py0 + std::sin(a1) * 3, 0.55f, P_YARN_DARK);
    s.outline(P_OUTLINE);
}

void DrawToyMouse(Sprite& s) {
    s.resize(20, 12);
    s.capsule(5.8f, 8.5f, 3, 7, 0.55f, P_PINK);
    s.capsule(3, 7, 1, 8.5f, 0.55f, P_PINK);
    s.ellipse(10, 8, 4.5f, 3, 0, P_TOY);
    s.circle(12, 5.2f, 1.6f, P_TOY);
    s.circle(12, 5.2f, 0.8f, P_PINK);
    s.ellipse(9.5f, 9.5f, 3, 1.2f, 0, P_TOY_DARK);
    s.set(13, 7, P_EYE);
    s.set(14, 8, P_PINK);
    s.outline(P_OUTLINE);
}

const char* const kHeart[] = { ".kk.kk.", "krrkrrk", "krrrrrk", ".krrrk.", "..krk..", "...k..." };
const char* const kZ[] = { "wwwww", "...w.", "..w..", ".w...", "wwwww" };
const char* const kBang[] = { "y", "y", "y", ".", "y" };

// Tiny 4-pixel-tall lowercase font for the cat's "meow" speech bubbles.
struct Glyph { char c; const char* rows[4]; };
const Glyph kFont[] = {
    { 'm', { "kk.k.", "k.k.k", "k.k.k", "k.k.k" } },
    { 'e', { ".k.", "kkk", "k..", ".kk" } },
    { 'o', { ".k.", "k.k", "k.k", ".k." } },
    { 'w', { "k...k", "k.k.k", "k.k.k", ".k.k." } },
    { 'r', { "k.k", "kk.", "k..", "k.." } },
};
const char* const kWords[] = { "meow", "mew", "mrrr" };

// Dark letters on a white bubble with a little tail pointing back at the cat.
void DrawWord(Sprite& s, const char* word, bool tailRight) {
    int textW = -1;
    for (const char* ch = word; *ch; ++ch)
        for (const Glyph& g : kFont)
            if (g.c == *ch) textW += int(std::strlen(g.rows[0])) + 1;
    s.resize(textW + 4, 10);
    for (int y = 1; y <= 6; ++y)
        for (int x = 1; x <= s.w - 2; ++x)
            if (!((y == 1 || y == 6) && (x == 1 || x == s.w - 2))) s.set(x, y, P_WHITE);
    int tx = tailRight ? s.w - 4 : 3;
    s.set(tx, 7, P_WHITE);
    s.set(tailRight ? tx + 1 : tx - 1, 8, P_WHITE);
    int x = 2;
    for (const char* ch = word; *ch; ++ch)
        for (const Glyph& g : kFont)
            if (g.c == *ch) { s.glyph(x, 2, g.rows, 4); x += int(std::strlen(g.rows[0])) + 1; }
    s.outline(P_OUTLINE);
}

} // namespace

// ---------------------------------------------------------------- world

void World::reset(int width, float taskbarH, uint32_t seed) {
    rng_.s ^= uint64_t(seed) * 0x2545F4914F6CDD1Dull;
    rng_.next();
    resize(width, taskbarH);
    const int kittens = int(kittens_.size());
    kittens_.clear();
    cat_ = Cat{};
    cat_.x = std::max(40.f, w_ * 0.3f);
    cat_.y = groundY_;
    cat_.pose = cat_.from = PoseStand();
    setState(CatState::Sit, 3);
    startPhase(Phase::Lounge);
    setKittens(kittens);
}

void World::resize(int width, float taskbarH) {
    float ratio = w_ > 0 ? cat_.x / w_ : 0.3f;
    w_ = std::max(width, 64);
    taskbarH_ = taskbarH;
    groundY_ = float(kStripH - 1);
    cat_.x = clampX(ratio * w_);
    cat_.targetX = clampX(cat_.targetX);
    for (size_t i = 0; i < kittens_.size(); ++i) kittens_[i].x = clampX(cat_.x - cat_.facing * (24.f + 14.f * i));
    for (Toy& t : toys_) t.x = std::clamp(t.x, t.r, w_ - t.r);
}

float World::clampX(float x) const { return std::clamp(x, 14.f, w_ - 14.f); }

void World::feedMouse(bool valid, float x, float y, float dt) {
    MouseInfo& m = mouse_;
    if (!valid) { m.valid = false; m.speed = 0; return; }
    if (!m.valid || dt <= 0) {
        m.x = x; m.y = y; m.vx = m.vy = 0; m.valid = true; m.stillTime = 0;
        return;
    }
    float ivx = (x - m.x) / dt, ivy = (y - m.y) / dt;
    float k = std::min(1.f, dt * 15);
    m.vx = Lerp(m.vx, ivx, k);
    m.vy = Lerp(m.vy, ivy, k);
    m.speed = std::sqrt(m.vx * m.vx + m.vy * m.vy);
    m.stillTime = (x == m.x && y == m.y) ? m.stillTime + dt : 0;
    m.x = x; m.y = y;
}

// How long the body takes to move from one state's pose into the next: lying down and getting up
// are slow, settling between resting poses is unhurried, and reactions stay quick.
static float BlendTime(CatState from, CatState to) {
    auto quick = [](CatState s) {
        switch (s) {
        case CatState::Crouch: case CatState::Pounce: case CatState::Hop: case CatState::Startled:
        case CatState::Fall: case CatState::Land: case CatState::Bat: case CatState::Held: case CatState::Roll: return true;
        default: return false;
        }
    };
    auto resting = [](CatState s) {
        return s == CatState::Idle || s == CatState::Sit || s == CatState::Groom || s == CatState::Yawn ||
               s == CatState::Happy || s == CatState::Sniff;
    };
    if (quick(to)) return 0.12f;
    if (quick(from)) return 0.22f;
    if (from == CatState::Sleep || to == CatState::Sleep) return 1.0f;
    if (from == CatState::Wake || from == CatState::Stretch || to == CatState::Wake || to == CatState::Stretch) return 0.5f;
    if (resting(from) && resting(to)) return 0.45f;
    return 0.3f; // setting off or settling down
}

void World::setState(Cat& c, CatState s, float dur, float blend) {
    if (blend < 0) blend = BlendTime(c.state, s);
    c.from = c.pose;
    // A finished tumble ends a whole number of turns round; blend from upright, not back through the spin.
    c.from.roll = std::remainder(c.from.roll, 6.2831853f);
    c.blendT = 0;
    c.blendDur = blend;
    c.state = s;
    c.st = 0;
    c.dur = dur;
    c.batHit = false;
    if (s != CatState::Walk) c.afterWalk = AfterWalk::None;
}

void World::spawn(PKind k, float x, float y, int facing) {
    const float f = float(facing ? facing : cat_.facing);
    if (particles_.size() > 40) return;
    Particle p{ k, x, y, 0, 0, 1, 1 };
    switch (k) {
    case PKind::Heart: p.vy = -14; p.life = p.maxLife = 1.4f; break;
    case PKind::Z: p.vx = 4 * f; p.vy = -7; p.life = p.maxLife = 2.4f; break;
    case PKind::Exclaim: p.life = p.maxLife = 0.8f; break;
    case PKind::Dust: p.vx = rng_.range(-12, 12); p.vy = -rng_.range(2, 6); p.life = p.maxLife = 0.4f; break;
    case PKind::Word: p.vx = 3 * f; p.vy = -9; p.life = p.maxLife = 1.6f; break;
    }
    particles_.push_back(p);
}

void World::meow(Cat& c, int word) {
    static const float mouthOpen[] = { 0.7f, 0.35f, 0.45f };
    const size_t before = particles_.size();
    spawn(PKind::Word, headX(c) + c.facing * 5 * (c.kitten ? 0.7f : 1.f), headY(c) - (c.kitten ? 6.f : 9.f), c.facing);
    if (particles_.size() == before) return; // particle cap reached
    particles_.back().word = uint8_t(word % 3);
    c.meowTimer = mouthOpen[word % 3];
}

float World::headX(const Cat& c) const { return c.x + c.facing * c.pose.hx * (c.kitten ? kKittenScale : 1.f); }
float World::headY(const Cat& c) const { return c.y + c.pose.hy * (c.kitten ? kKittenScale : 1.f); }

void World::update(float dt) {
    time_ += dt;
    updateToys(dt);
    updateCat(dt);
    for (size_t i = 0; i < kittens_.size(); ++i) updateKitten(kittens_[i], int(i), dt);
    if (!cat_.moved) coast(cat_, dt);
    for (Cat& k : kittens_) if (!k.moved) coast(k, dt);
    updateParticles(dt);

    // Things moving along the ground brush the plants aside.
    const Cat& c = cat_;
    if (c.curSpeed > 0 && c.y >= groundY_ - 0.5f) garden_.push(c.x, 9, c.facing * c.curSpeed, dt);
    for (const Cat& k : kittens_) {
        if (k.curSpeed > 0 && k.y >= groundY_ - 0.5f) garden_.push(k.x, 5, k.facing * k.curSpeed * 0.7f, dt);
        if (k.curSpeed > 40) garden_.scareBugs(k.x, groundY_ - 6, 12);
    }
    for (const Toy& t : toys_)
        if (!t.held && t.y >= groundY_ - t.r - 1 && std::fabs(t.vx) > 3) garden_.push(t.x, t.r, t.vx, dt);
    if (c.curSpeed > 40) garden_.scareBugs(c.x, groundY_ - 8, 16);
    // A cat sitting or sleeping still makes a good perch for a butterfly.
    const bool still = (c.state == CatState::Sit || c.state == CatState::Sleep || c.state == CatState::Idle) &&
                       c.st > 1.0f && drag_ == Drag::None;
    garden_.setCatPerch(still, headX() + c.facing * 0.5f, headY() - 8);
    garden_.update(dt);
}

void World::updateToys(float dt) {
    for (size_t i = 0; i < toys_.size(); ++i) {
        Toy& t = toys_[i];
        if (t.held) {
            t.x = std::clamp(mouse_.x, t.r, w_ - t.r);
            t.y = std::clamp(mouse_.y, t.r, groundY_ - t.r);
            t.vx = mouse_.vx; t.vy = mouse_.vy;
            if (t.kind == ToyKind::Mouse && std::fabs(t.vx) > 5) t.face = t.vx > 0 ? 1 : -1;
            continue;
        }
        t.vy += kGravity * dt;
        t.x += t.vx * dt;
        t.y += t.vy * dt;
        const float floorY = groundY_ - t.r;
        if (t.y >= floorY) {
            t.y = floorY;
            if (t.vy > 60) garden_.impulse(t.x, 10, t.vy / 120);
            t.vy = t.vy > 60 ? -t.vy * 0.45f : 0;
            float fr = t.kind == ToyKind::Yarn ? 0.9f : 2.5f;
            t.vx *= std::exp(-fr * dt);
            if (std::fabs(t.vx) < 2) t.vx = 0;
        }
        if (t.y < t.r) { t.y = t.r; t.vy = std::fabs(t.vy) * 0.5f; }
        if (t.x < t.r) { t.x = t.r; t.vx = std::fabs(t.vx) * 0.6f; }
        if (t.x > w_ - t.r) { t.x = w_ - t.r; t.vx = -std::fabs(t.vx) * 0.6f; }
        if (t.kind == ToyKind::Yarn) t.angle += t.vx * dt / t.r;
        else if (std::fabs(t.vx) > 3) t.face = t.vx > 0 ? 1 : -1;
    }
}

void World::updateParticles(float dt) {
    for (Particle& p : particles_) {
        p.life -= dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
        if (p.kind == PKind::Heart) p.x += std::sin(p.life * 6) * 6 * dt;
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(), [](const Particle& p) { return p.life <= 0; }),
                     particles_.end());
}

void World::kickToys(Cat& c) {
    for (Toy& t : toys_) {
        if (t.held || t.y + t.r < groundY_ - 2) continue;
        if (std::fabs(t.x - (c.x + c.facing * (c.kitten ? 7 : 11))) < t.r + 1.5f && t.vx * c.facing < c.curSpeed + 10) {
            t.vx = c.facing * (c.curSpeed * 1.4f + 25);
            t.vy = -rng_.range(20, 60);
        }
    }
}

bool World::moveToward(Cat& c, float tx, float speed, float dt) {
    tx = clampX(tx);
    const float d = tx - c.x;
    c.moved = true;
    if (std::fabs(d) < 1.0f) { c.moveSpeed = 0; return true; }
    const int dir = d > 0 ? 1 : -1;
    // Speed builds up and dies away instead of switching on and off.
    const float accel = std::max(90.f, speed * 2.5f), brake = accel * 1.6f;
    if (dir != c.facing && c.moveSpeed > 12) {
        // Heading back the other way: pull up first (carrying on a touch), then turn round.
        c.moveSpeed = std::max(0.f, c.moveSpeed - brake * dt);
        c.x = clampX(c.x + c.facing * c.moveSpeed * dt);
    } else {
        c.facing = dir;
        const float want = std::min(speed, std::sqrt(2 * brake * std::fabs(d)) + 8); // ease into the stop
        c.moveSpeed = c.moveSpeed < want ? std::min(want, c.moveSpeed + accel * dt) : std::max(want, c.moveSpeed - brake * dt);
        c.x = clampX(c.x + dir * std::min(std::fabs(d), c.moveSpeed * dt));
    }
    c.curSpeed = std::max(c.moveSpeed, 1.f);
    // Shorter legs take more steps for the same distance; the stride lengthens as a walk becomes a run.
    c.phase += c.moveSpeed * dt * Lerp(0.48f, 0.26f, RunBlend(c.moveSpeed)) * c.gait / (c.kitten ? kKittenScale : 1.f);
    kickToys(c);
    return std::fabs(tx - c.x) < 1.0f;
}

// Stopping mid-stride (when plans change) carries on a few pixels while the momentum dies away.
void World::coast(Cat& c, float dt) {
    if (c.moveSpeed <= 0) return;
    if (c.y < groundY_ - 0.5f || c.state == CatState::Held || c.state == CatState::Roll) { c.moveSpeed = 0; return; }
    c.moveSpeed = std::max(0.f, c.moveSpeed - 400 * dt);
    c.x = clampX(c.x + c.facing * c.moveSpeed * dt);
}

bool World::airborne(Cat& c, float dt) {
    c.vy += kGravity * dt;
    c.x += c.vx * dt;
    c.y += c.vy * dt;
    if (c.x < 14) { c.x = 14; c.vx = std::fabs(c.vx) * 0.3f; }
    if (c.x > w_ - 14) { c.x = w_ - 14.f; c.vx = -std::fabs(c.vx) * 0.3f; }
    if (c.y < 30) { c.y = 30; c.vy = std::max(c.vy, 0.f); }
    if (std::fabs(c.vx) > 5) c.facing = c.vx > 0 ? 1 : -1;
    c.moveSpeed = std::min(std::fabs(c.vx), 120.f); // carry the momentum on after landing
    c.moved = true;
    if (c.y >= groundY_ && c.vy >= 0) {
        float impact = c.vy;
        c.y = groundY_;
        if (impact > 120) { spawn(PKind::Dust, c.x - 6, groundY_ - 1); spawn(PKind::Dust, c.x + 6, groundY_ - 1); }
        garden_.impulse(c.x, c.kitten ? 12.f : 18.f, impact / (c.kitten ? 90 : 60));
        return true;
    }
    return false;
}

void World::land() {
    Cat& c = cat_;
    c.landedFrom = c.state;
    if (c.state == CatState::Pounce && c.goal == Goal::Play && c.toy >= 0 && c.toy < int(toys_.size())) {
        Toy& t = toys_[c.toy];
        if (!t.held && std::fabs(t.x - (c.x + c.facing * 8)) < 10 + t.r) {
            t.vx = c.facing * rng_.range(60, 170);
            t.vy = -rng_.range(20, 90);
            c.boredom -= 8;
        }
    }
    c.vx = c.vy = 0;
    setState(CatState::Land, 0.16f, 0.05f);
}

void World::afterLand() {
    Cat& c = cat_;
    switch (c.landedFrom) {
    case CatState::Pounce:
        if (c.stung) {
            // A bee zapped the cat's nose: yelp and hop back.
            c.stung = false;
            c.goal = Goal::None;
            c.bugId = -1;
            c.grumpy = 4;
            c.huntCd = restDur(8, 15);
            spawn(PKind::Exclaim, c.x + c.facing * 6, c.y - 34);
            c.vx = -c.facing * 45.f;
            c.vy = -120;
            setState(CatState::Startled, 10, 0.06f);
            return;
        }
        if ((c.goal == Goal::Hunt && ++c.huntCount >= 4) || (c.goal == Goal::Bug && ++c.huntCount >= 3)) { endGoal(); return; }
        if (c.goal != Goal::None) { setState(CatState::Chase, 30); return; }
        setState(CatState::Sit, restDur(2, 4));
        return;
    case CatState::Startled:
        if (mouse_.valid && rng_.chance(0.5f)) {
            c.targetX = clampX(c.x + (mouse_.x > c.x ? -1 : 1) * rng_.range(80, 160));
            setState(CatState::Run, 10);
        } else {
            setState(CatState::Sit, restDur(2, 4));
        }
        return;
    case CatState::Fall:
        setState(CatState::Sit, restDur(1.5f, 3));
        if (rng_.chance(0.4f)) meow(1); // indignant "mew" after being dropped
        return;
    default:
        if (c.goal != Goal::None) setState(CatState::Chase, 30);
        else setState(CatState::Idle, restDur(1, 2.5f));
        return;
    }
}

void World::startle() {
    Cat& c = cat_;
    c.goal = Goal::None;
    c.vx = 0; c.vy = -190;
    c.startleCd = 6;
    c.grumpy = 3;
    setState(CatState::Startled, 10, 0.06f);
    spawn(PKind::Exclaim, c.x + c.facing * 6, c.y - 34);
}

void World::startPlay() {
    Cat& c = cat_;
    if (toys_.empty()) return;
    int best = -1;
    float bestD = 1e9f;
    for (size_t i = 0; i < toys_.size(); ++i) {
        if (toys_[i].held) continue;
        float d = std::fabs(toys_[i].x - c.x);
        if (d < bestD) { bestD = d; best = int(i); }
    }
    if (best < 0) return;
    c.toy = best;
    c.goal = Goal::Play;
    c.playTime = 0;
    c.playLimit = rng_.range(12, 25);
    setState(CatState::Chase, 30);
}

void World::endGoal() {
    Cat& c = cat_;
    if (c.goal == Goal::Hunt) c.huntCd = restDur(5, 12);
    if (c.goal == Goal::Bug) c.huntCd = restDur(20, 45);
    c.goal = Goal::None;
    c.toy = -1;
    c.bugId = -1;
    if (c.energy < 22) setState(CatState::Yawn, 1.0f);
    else setState(CatState::Sit, restDur(2, 5));
}

// ---------------------------------------------------------------- mom's phases
// Mom spends minutes at a time in one mood (lounging, strolling, playing, napping) and only picks
// moment-to-moment states that fit it, so the scene changes at a relaxed pace.

float World::longDur(float lo, float hi) { return rng_.range(lo, hi) / std::pow(std::max(activity, 0.1f), 0.7f); }

void World::startPhase(Phase p) {
    Cat& c = cat_;
    c.mood = p;
    c.phaseTime = 0;
    const float a = std::max(activity, 0.1f);
    switch (p) {
    case Phase::Lounge: c.phaseLen = longDur(120, 300); break;
    case Phase::Stroll:
        c.phaseLen = rng_.range(60, 180) / std::pow(a, 0.3f);
        c.strollDir = c.x < w_ / 2.f ? 1 : -1; // head out across the screen
        break;
    case Phase::Play:
        c.phaseLen = rng_.range(45, 120) * std::pow(a, 0.3f);
        c.boredom = std::max(c.boredom, 50.f);
        break;
    case Phase::Nap: c.phaseLen = longDur(180, 480); break;
    }
}

Phase World::nextPhase() {
    const Cat& c = cat_;
    if (c.energy < 35) return Phase::Nap;
    if (c.mood == Phase::Nap) { // ease into the day, sometimes with a burst of energy
        const float r = rng_.uni();
        return r < 0.55f ? Phase::Lounge : r < 0.8f ? Phase::Stroll : Phase::Play;
    }
    const float a = activity;
    float w[3] = { 1.0f / a, 1.0f, (c.energy > 55 ? 1.3f : 0.3f) * std::sqrt(a) }; // lounge, stroll, play
    if (c.mood == Phase::Lounge) w[0] *= 0.4f;
    if (c.mood == Phase::Stroll) w[1] *= 0.4f;
    if (c.mood == Phase::Play) w[2] *= 0.3f;
    float r = rng_.uni() * (w[0] + w[1] + w[2]);
    if ((r -= w[0]) < 0) return Phase::Lounge;
    if ((r -= w[1]) < 0) return Phase::Stroll;
    return Phase::Play;
}

void World::walkToSniff(float flowerX) {
    Cat& c = cat_;
    // Stand so the lowered head ends up over the flower.
    const float side = flowerX >= c.x ? 1.f : -1.f;
    c.sniffX = flowerX;
    c.targetX = clampX(flowerX - side * 11);
    setState(CatState::Walk, 30);
    c.afterWalk = AfterWalk::Sniff;
}

void World::beginNap() {
    Cat& c = cat_;
    // Prefer a nap in the shade of the tree when it's not too far away.
    if (garden_.hasTree() && std::fabs(garden_.treeX() - c.x) < w_ * 0.6f && rng_.chance(0.7f)) {
        c.targetX = clampX(garden_.treeX() + rng_.range(6, 14) * (rng_.chance(0.5f) ? 1 : -1));
        if (std::fabs(c.targetX - c.x) > 4) {
            setState(CatState::Walk, 60);
            c.afterWalk = AfterWalk::Nap;
            return;
        }
    }
    setState(CatState::Yawn, 1.0f);
}

void World::chooseNext() {
    Cat& c = cat_;
    // Phases only change at natural breaks like this one; exhaustion cuts any phase short.
    const Phase was = c.mood;
    if (c.energy < 22 && c.mood != Phase::Nap) startPhase(Phase::Nap);
    else if (c.phaseTime > c.phaseLen) startPhase(nextPhase());

    // A beat between moods, so she never flips straight from one to the next: a wash to cool down
    // after playing, and a stretch or a look around before setting off.
    if (c.mood != was && c.mood != Phase::Nap) {
        if (was == Phase::Play) { setState(rng_.chance(0.6f) ? CatState::Groom : CatState::Sit, rng_.range(5, 10)); return; }
        if (c.mood != Phase::Lounge) {
            if (rng_.chance(0.6f)) setState(CatState::Stretch, 1.8f, 0.5f);
            else { setState(CatState::Idle, rng_.range(2, 4)); c.lookTimer = 0; }
            return;
        }
    }

    float flowerX = 0;
    switch (c.mood) {
    case Phase::Nap:
        beginNap();
        return;

    case Phase::Lounge: {
        const float r = rng_.uni();
        if (r < 0.50f) setState(CatState::Sit, longDur(20, 60));
        else if (r < 0.68f) setState(CatState::Groom, longDur(6, 14));
        else if (r < 0.83f) setState(CatState::Idle, longDur(5, 12));
        else if (r < 0.91f && garden_.nearestFlower(c.x, 120, flowerX)) walkToSniff(flowerX);
        else if (r < 0.97f) {
            c.targetX = clampX(c.x + rng_.range(20, 70) * (rng_.chance(0.5f) ? 1 : -1)); // shift to a new spot
            setState(CatState::Walk, 30);
        } else setState(CatState::Stretch, 1.6f, 0.3f);
        return;
    }

    case Phase::Stroll: {
        const float r = rng_.uni();
        if (r < 0.25f && garden_.nearestFlower(c.x + c.strollDir * 60, 200, flowerX)) walkToSniff(flowerX);
        else if (r < 0.40f) setState(CatState::Sit, longDur(5, 12));
        else if (r < 0.50f) setState(CatState::Idle, longDur(3, 6));
        else {
            if ((c.strollDir > 0 && c.x > w_ * 0.85f) || (c.strollDir < 0 && c.x < w_ * 0.15f)) c.strollDir = -c.strollDir;
            c.targetX = clampX(c.x + c.strollDir * rng_.range(120, 400));
            setState(CatState::Walk, 60);
        }
        return;
    }

    case Phase::Play: {
        if (!toys_.empty() && c.boredom > 25 && rng_.chance(0.5f)) {
            startPlay();
            if (c.goal == Goal::Play) return;
        }
        const float r = rng_.uni();
        if (r < 0.40f && c.energy > 30) {
            c.targetX = clampX(c.x < w_ / 2.f ? rng_.range(w_ * 0.55f, w_ - 20.f) : rng_.range(20.f, w_ * 0.45f));
            setState(CatState::Run, 30); // zoomies
        } else if (r < 0.58f) {
            c.vx = c.facing * 30.f;
            c.vy = -120;
            setState(CatState::Hop, 10, 0.08f);
        } else if (r < 0.75f) {
            c.targetX = clampX(c.x + rng_.range(40, 150) * (rng_.chance(0.5f) ? 1 : -1));
            setState(CatState::Walk, 30);
        } else if (r < 0.88f) setState(CatState::Sit, rng_.range(2, 5)); // catch her breath
        else if (r < 0.95f) setState(CatState::Groom, rng_.range(2, 4));
        else setState(CatState::Stretch, 1.6f, 0.3f);
        return;
    }
    }
}
float World::restDur(float lo, float hi) { return rng_.range(lo, hi) / std::pow(std::max(activity, 0.1f), 1.5f); }

void World::updateCat(float dt) {
    Cat& c = cat_;
    c.st += dt;
    c.phaseTime += dt;
    c.moved = false;
    // How readily she gets drawn into chasing the cursor or a bug depends on her mood.
    const float lively = c.mood == Phase::Play ? 2.f : c.mood == Phase::Stroll ? 1.f : c.mood == Phase::Lounge ? 0.3f : 0.f;
    c.curSpeed = 0;
    c.startleCd -= dt;
    c.huntCd -= dt;
    c.grumpy = std::max(0.f, c.grumpy - dt);

    float drain = 0.08f;
    switch (c.state) {
    case CatState::Walk: drain = 0.2f; break;
    case CatState::Run: case CatState::Chase: case CatState::Bat: drain = 0.6f; break;
    case CatState::Pounce: case CatState::Crouch: drain = 0.9f; break;
    case CatState::Sleep: drain = -1.1f; break;
    default: break;
    }
    c.energy = std::clamp(c.energy - drain * dt, 0.f, 100.f);
    if (c.goal == Goal::Play) { c.boredom -= 2.5f * dt; c.playTime += dt; }
    else if (c.state != CatState::Sleep) c.boredom += 0.5f * activity * dt;
    c.boredom = std::clamp(c.boredom, 0.f, 100.f);

    c.blinkTimer -= dt;
    if (c.blinkTimer <= 0) { c.blinkTimer = rng_.range(2, 6); c.blinkLeft = 0.13f; }
    c.blinkLeft -= dt;

    const bool asleep = c.state == CatState::Sleep || c.state == CatState::Yawn;
    const float dx = mouse_.x - c.x;
    const bool mouseClose = mouse_.valid && drag_ == Drag::None && mouse_.y > -8 &&
                            mouse_.y < kStripH + taskbarH_ + 4 && std::fabs(dx) < 220;

    // eyes follow the cursor, otherwise glance around
    if (!asleep && mouseClose) {
        c.lookTX = std::clamp(dx * c.facing / 40.f, -1.f, 1.f);
        c.lookTY = std::clamp((mouse_.y - (c.y - 18)) / 30.f, -1.f, 1.f);
    } else if ((c.lookTimer -= dt) <= 0) {
        c.lookTimer = rng_.range(1, 3);
        c.lookTX = rng_.range(-1, 1) * 0.8f;
        c.lookTY = rng_.range(-1, 0.5f);
    }
    if (const Bug* b = c.goal == Goal::Bug ? garden_.bug(c.bugId) : nullptr) {
        c.lookTX = std::clamp((b->x - c.x) * c.facing / 30.f, -1.f, 1.f);
        c.lookTY = std::clamp((b->y - (c.y - 18)) / 20.f, -1.f, 1.f);
    } else if (!asleep && garden_.bugOnCat()) {
        c.lookTX = 0.4f; // cross-eyed glance up at the butterfly on its head
        c.lookTY = -1;
    }

    // When everyone has settled down and the kittens are all off to one side, mom turns to face them
    // (after a moment) and keeps a fond eye on them.
    {
        const bool momResting = c.goal == Goal::None &&
            (c.state == CatState::Sit || c.state == CatState::Idle || c.state == CatState::Groom);
        int side = 0;
        float sumX = 0;
        bool settled = momResting && !kittens_.empty();
        for (const Cat& k : kittens_) {
            const bool resting = k.state == CatState::Sit || k.state == CatState::Idle || k.state == CatState::Groom ||
                                 k.state == CatState::Sleep || k.state == CatState::Yawn;
            const int s = k.x > c.x + 6 ? 1 : (k.x < c.x - 6 ? -1 : 0);
            if (!resting || s == 0 || (side != 0 && s != side)) { settled = false; break; }
            side = s;
            sumX += k.x;
        }
        if (settled && side != c.facing) {
            if ((c.faceTimer += dt) > c.faceDelay) {
                c.facing = side;
                c.faceTimer = 0;
                c.faceDelay = rng_.range(0.6f, 1.8f);
            }
        } else {
            c.faceTimer = 0;
        }
        if (settled && side == c.facing && !mouseClose) {
            const float kx = sumX / kittens_.size();
            c.lookTX = std::clamp((kx - c.x) * c.facing / 40.f, -1.f, 1.f);
            c.lookTY = 0.4f; // gazing down at them
        }
    }
    float lk = std::min(1.f, dt * 10);
    c.lookX = Lerp(c.lookX, c.lookTX, lk);
    c.lookY = Lerp(c.lookY, c.lookTY, lk);

    // reactions to the cursor
    const bool calm = c.goal == Goal::None &&
        (c.state == CatState::Idle || c.state == CatState::Sit || c.state == CatState::Walk ||
         c.state == CatState::Groom || c.state == CatState::Run || c.state == CatState::Sniff);
    const bool grounded = calm || c.state == CatState::Chase || c.state == CatState::Bat || c.state == CatState::Crouch;
    if (grounded && c.startleCd <= 0 && mouse_.valid && drag_ == Drag::None && mouse_.speed > 1100 &&
        std::fabs(dx) < 22 && mouse_.y > c.y - 34 && mouse_.y < c.y + 6) {
        startle();
    } else if (calm && c.huntCd <= 0 && mouseClose && mouse_.y > groundY_ - 40 && std::fabs(dx) > 12 &&
               std::fabs(dx) < 180 && mouse_.speed > 25 && mouse_.speed < 900 && c.energy > 30 &&
               rng_.uni() < dt * 0.9f * activity * lively) {
        c.goal = Goal::Hunt;
        c.huntCount = 0;
        setState(CatState::Chase, 30);
    } else if (calm && c.huntCd <= 0 && c.energy > 30 && rng_.uni() < dt * 0.15f * activity * activity * lively) {
        int id = garden_.nearestBug(c.x, 170, 45);
        if (id >= 0) {
            c.goal = Goal::Bug;
            c.bugId = id;
            c.huntCount = 0;
            setState(CatState::Chase, 30);
        }
    }
    if (c.state == CatState::Sleep) {
        bool shaking = mouse_.valid && std::fabs(dx) < 26 && mouse_.y > c.y - 30 && mouse_.speed > 700;
        c.disturb = shaking ? c.disturb + dt : std::max(0.f, c.disturb - dt);
        if (c.disturb > 0.6f) {
            c.disturb = 0;
            c.grumpy = 4;
            spawn(PKind::Exclaim, c.x + c.facing * 6, c.y - 30);
            setState(CatState::Sit, restDur(3, 5), 0.25f);
        }
    }

    // Now and then the cat just says something (how often follows the activity setting).
    c.meowCd -= dt;
    const bool chatty = c.goal == Goal::None && c.meowTimer <= 0 &&
        (c.state == CatState::Idle || c.state == CatState::Sit || c.state == CatState::Walk ||
         c.state == CatState::Groom || c.state == CatState::Sniff);
    if (chatty && c.meowCd <= 0 && rng_.uni() < dt * activity / 150) {
        float r = rng_.uni();
        meow(r < 0.6f ? 0 : r < 0.85f ? 1 : 2);
        c.meowCd = 20;
    }

    switch (c.state) {
    case CatState::Idle:
    case CatState::Sit:
    case CatState::Groom:
        if (c.st >= c.dur) chooseNext();
        break;
    case CatState::Sniff:
        if (c.st < 0.4f) garden_.push(c.sniffX, 1, c.facing * 15.f, dt);
        if (c.st >= c.dur) {
            if (rng_.chance(0.3f)) { c.fxTimer = 0; setState(CatState::Happy, 1.6f); }
            else setState(CatState::Sit, restDur(2, 5));
        }
        break;
    case CatState::Walk:
        if (moveToward(c.targetX, kWalk, dt)) {
            if (c.afterWalk == AfterWalk::Nap) { setState(CatState::Yawn, 1.0f); break; }
            if (c.afterWalk == AfterWalk::Sniff) {
                c.facing = c.sniffX >= c.x ? 1 : -1;
                setState(CatState::Sniff, restDur(2, 4), 0.3f);
                break;
            }
            chooseNext();
        }
        break;
    case CatState::Run:
        if (moveToward(c.targetX, kRun, dt)) {
            if (rng_.chance(0.4f)) { c.vx = c.facing * 40.f; c.vy = -130; setState(CatState::Hop, 10, 0.08f); }
            else setState(CatState::Sit, restDur(2, 5));
        }
        break;
    case CatState::Chase: {
        float tx = c.x, reach = 26;
        if (c.goal == Goal::Hunt) {
            if (!mouseClose || mouse_.stillTime > 2.5f || c.st > 12 || c.energy < 20) { endGoal(); break; }
            tx = mouse_.x;
        } else if (c.goal == Goal::Play && c.toy >= 0 && c.toy < int(toys_.size())) {
            if (c.playTime > c.playLimit || c.energy < 22) { endGoal(); break; }
            const Toy& t = toys_[c.toy];
            if (t.held) { c.lookTX = 1; break; }
            tx = t.x;
            reach = 12 + t.r;
        } else if (c.goal == Goal::Bug) {
            const Bug* b = garden_.bug(c.bugId);
            if (!b || b->mode == BugMode::Leaving || b->mode == BugMode::Perched || c.st > 15 || c.energy < 20 ||
                std::fabs(b->x - c.x) > 300) {
                endGoal();
                break;
            }
            tx = b->x;
            reach = 14;
            if (std::fabs(tx - c.x) <= reach && groundY_ - b->y > 34) {
                // Out of reach: stand underneath and watch it.
                if (std::fabs(tx - c.x) > 2) c.facing = tx > c.x ? 1 : -1;
                break;
            }
        } else {
            endGoal();
            break;
        }
        float d = tx - c.x;
        if (std::fabs(d) > reach) {
            moveToward(tx - Sgn(d) * (reach - 2), std::fabs(d) > 60 ? kRun : kWalk, dt);
        } else {
            if (std::fabs(d) > 2) c.facing = d > 0 ? 1 : -1;
            if (c.goal == Goal::Hunt || c.goal == Goal::Bug) {
                c.pounceTarget = tx;
                setState(CatState::Crouch, c.goal == Goal::Bug ? rng_.range(0.3f, 0.7f) : rng_.range(0.4f, 1.0f));
            } else {
                const Toy& t = toys_[c.toy];
                if (t.y > groundY_ - t.r - 6 && std::fabs(t.vx) < 150) {
                    c.pounceTarget = tx;
                    if (rng_.chance(0.55f)) setState(CatState::Bat, 0.5f);
                    else setState(CatState::Crouch, rng_.range(0.3f, 0.7f));
                }
            }
        }
        break;
    }
    case CatState::Crouch: {
        if (c.goal == Goal::Hunt && mouse_.valid) c.pounceTarget = mouse_.x;
        else if (c.goal == Goal::Play && c.toy >= 0 && c.toy < int(toys_.size())) c.pounceTarget = toys_[c.toy].x;
        else if (const Bug* b = c.goal == Goal::Bug ? garden_.bug(c.bugId) : nullptr) c.pounceTarget = b->x;
        float d = c.pounceTarget - c.x;
        if (std::fabs(d) > 2) c.facing = d > 0 ? 1 : -1;
        if (c.st >= c.dur) {
            if (c.goal == Goal::Bug) {
                // Leap high enough for the head to reach the bug.
                const Bug* b = garden_.bug(c.bugId);
                float h = b ? groundY_ - b->y - 12 : 10;
                c.vy = -std::clamp(std::sqrt(2 * kGravity * std::max(h, 4.f)), 130.f, 230.f);
            } else {
                c.vy = c.goal == Goal::Hunt ? -150.f : -130.f;
            }
            float flight = 2 * std::fabs(c.vy) / kGravity;
            c.vx = std::clamp(d / flight, -160.f, 160.f);
            if (std::fabs(c.vx) < 20) c.vx = c.facing * 20.f;
            setState(CatState::Pounce, 10, 0.08f);
        }
        break;
    }
    case CatState::Pounce:
    case CatState::Hop:
    case CatState::Startled:
    case CatState::Fall:
        if (c.state == CatState::Pounce && c.goal == Goal::Bug) {
            const Bug* b = garden_.bug(c.bugId);
            if (b && b->mode != BugMode::Fleeing) {
                float bx = b->x - headX(), by = b->y - headY();
                if (bx * bx + by * by < 81) {
                    // The bug always gets away; bees sometimes zap the cat on the way.
                    if (b->kind == BugKind::Bee && rng_.chance(0.35f)) c.stung = true;
                    garden_.scareBugs(b->x, b->y, 2);
                }
            }
        }
        if (airborne(dt)) land();
        break;
    case CatState::Land:
        if (c.st >= c.dur) afterLand();
        break;
    case CatState::Bat:
        if (!c.batHit && c.st >= 0.2f && c.toy >= 0 && c.toy < int(toys_.size())) {
            Toy& t = toys_[c.toy];
            if (!t.held && std::fabs(t.x - (c.x + c.facing * 12)) < t.r + 7 && t.y > groundY_ - 20) {
                t.vx = c.facing * rng_.range(110, 240);
                t.vy = -rng_.range(60, 170);
                c.boredom -= 8;
            }
            c.batHit = true;
        }
        if (c.st >= c.dur) {
            if (c.goal == Goal::Play) setState(CatState::Chase, 30);
            else setState(CatState::Sit, restDur(2, 4));
        }
        break;
    case CatState::Happy:
        if ((c.fxTimer -= dt) <= 0) {
            c.fxTimer = 0.45f;
            spawn(PKind::Heart, headX() + rng_.range(-3, 3), headY() - 8);
        }
        if (c.st >= c.dur) setState(CatState::Sit, restDur(2, 4));
        break;
    case CatState::Yawn:
        if (c.st >= c.dur) {
            c.sleepMin = std::max(c.sleepMin, c.mood == Phase::Nap ? c.phaseLen - c.phaseTime : restDur(15, 30));
            setState(CatState::Sleep, 0, 1.0f);
        }
        break;
    case CatState::Sleep:
        if ((c.fxTimer -= dt) <= 0) {
            c.fxTimer = 1.7f;
            spawn(PKind::Z, headX() + c.facing * 3, headY() - 7);
        }
        if (c.st > c.sleepMin && c.energy > 60) {
            c.sleepMin = 0;
            startPhase(nextPhase());
            setState(CatState::Wake, 3.0f, 1.0f); // sit up groggily, yawn, then a long stretch
        }
        break;
    case CatState::Wake:
    case CatState::Stretch:
        if (c.st >= c.dur) {
            if (c.happyAfterWake) { c.happyAfterWake = false; setState(CatState::Happy, 2.6f); }
            else {
                // Take a moment to come round before getting on with anything.
                setState(c.state == CatState::Wake ? CatState::Sit : CatState::Idle,
                         c.state == CatState::Wake ? restDur(3, 7) : restDur(1, 2));
                if (rng_.chance(0.25f)) meow(0); // good-morning meow
            }
        }
        break;
    case CatState::Held:
        c.facing = mouse_.vx > 30 ? 1 : (mouse_.vx < -30 ? -1 : c.facing);
        c.x = std::clamp(mouse_.x, 14.f, w_ - 14.f);
        c.y = std::clamp(mouse_.y + 24, 32.f, groundY_);
        break;
    }

    blendPose(c, dt);
}

void World::blendPose(Cat& c, float dt) {
    c.blendT += dt;
    // Turning round takes a moment: the sprite flips halfway through, while the body is foreshortened.
    if (c.y < groundY_ - 0.5f || c.state == CatState::Held || c.state == CatState::Roll) {
        c.drawFacing = c.facing;
        c.turnT = 1;
    } else if (c.turnT >= 1) {
        if (c.facing != c.drawFacing) c.turnT = 0;
    } else {
        const bool flipping = c.facing != c.drawFacing;
        if ((c.turnT < 0.5f) != flipping) c.turnT = 1 - c.turnT; // changed its mind partway round
        c.turnT = std::min(1.f, c.turnT + dt / (c.kitten ? 0.2f : 0.28f));
        if (c.turnT >= 0.5f) c.drawFacing = c.facing;
    }
    Pose target = targetPose(c);
    if (c.grumpy > 0) target.earsBack = std::max(target.earsBack, 0.8f);
    if (c.meowTimer > 0) { c.meowTimer -= dt; target.mouth = 1; target.tongue = 0; }
    c.pose = c.blendT >= c.blendDur ? target : LerpPose(c.from, target, Smooth(c.blendT / c.blendDur));
}

// ---------------------------------------------------------------- kittens

void World::setKittens(int count) {
    count = std::clamp(count, 0, 2);
    if (drag_ == Drag::Cat && dragCat_ > count) { drag_ = Drag::None; dragCat_ = 0; }
    while (int(kittens_.size()) > count) kittens_.pop_back();
    while (int(kittens_.size()) < count) {
        const int idx = int(kittens_.size());
        Cat k;
        k.kitten = true;
        k.lightCoat = idx == 1; // the second kitten takes after the lighter side of the family
        k.facing = cat_.facing;
        k.x = clampX(cat_.x - cat_.facing * (24 + 14 * idx));
        k.y = groundY_;
        k.energy = rng_.range(60, 90);
        k.playCd = rng_.range(5, 20);
        k.blinkTimer = rng_.range(1, 4);
        k.pose = k.from = PoseSit();
        // Personality: each kitten has its own pace, stride and reaction distances.
        k.speedMul = rng_.range(0.88f, 1.12f);
        if (idx == 1 && std::fabs(k.speedMul - kittens_[0].speedMul) < 0.08f)
            k.speedMul = kittens_[0].speedMul + (kittens_[0].speedMul < 1 ? 0.1f : -0.1f);
        k.gait = rng_.range(0.88f, 1.15f);
        k.wobble = rng_.range(0, 6.28f);
        k.phase = rng_.range(0, 6.28f);
        k.lagDist = rng_.range(10, 20);
        k.dashDist = rng_.range(35, 60);
        k.leash = rng_.range(70, 150);
        kittens_.push_back(k);
        setState(kittens_.back(), CatState::Sit, 2);
    }
}

void World::kittenPounce(Cat& k, float targetX, float vy) {
    float d = targetX - k.x;
    if (std::fabs(d) > 1) k.facing = d > 0 ? 1 : -1;
    k.vy = vy;
    float flight = 2 * std::fabs(vy) / kGravity;
    k.vx = std::clamp(d / flight, -120.f, 120.f);
    if (std::fabs(k.vx) < 15) k.vx = k.facing * 15.f;
    setState(k, CatState::Pounce, 10, 0.08f);
}

void World::kittenRoll(Cat& k, int dir, float vx, int turns) {
    k.rollDir = dir;
    k.rollTurns = float(turns);
    k.rollAngle = 0;
    k.vx = vx;
    k.vy = 0;
    k.y = groundY_;
    setState(k, CatState::Roll, 0.5f * turns, 0.1f);
}

void World::kittenDecide(Cat& k) {
    // Play has breathers: after a pounce, a kitten sometimes sits for a moment before the next one.
    if (k.kmode != KMode::Follow && k.kmode != KMode::Nap && k.kmode != KMode::Explore && rng_.chance(0.35f))
        setState(k, rng_.chance(0.6f) ? CatState::Sit : CatState::Idle, rng_.range(1.5f, 4));
    else if (k.kmode != KMode::Follow && k.kmode != KMode::Nap) setState(k, CatState::Chase, 30);
    else setState(k, CatState::Sit, restDur(1.5f, 3));
}

void World::updateKitten(Cat& k, int idx, float dt) {
    k.st += dt;
    k.curSpeed = 0;
    k.moved = false;
    k.modeTime += dt;
    k.playCd -= dt;
    k.grumpy = std::max(0.f, k.grumpy - dt);

    float drain = 0.12f;
    switch (k.state) {
    case CatState::Walk: drain = 0.25f; break;
    case CatState::Run: case CatState::Chase: case CatState::Bat: drain = 0.7f; break;
    case CatState::Pounce: case CatState::Crouch: drain = 1.0f; break;
    case CatState::Sleep: drain = -1.6f; break;
    default: break;
    }
    k.energy = std::clamp(k.energy - drain * dt, 0.f, 100.f);

    k.blinkTimer -= dt;
    if (k.blinkTimer <= 0) { k.blinkTimer = rng_.range(2, 6); k.blinkLeft = 0.13f; }
    k.blinkLeft -= dt;

    Cat* sib = kittens_.size() == 2 ? &kittens_[1 - idx] : nullptr;
    const Cat& m = cat_;

    // Kittens keep an eye on whatever they're interested in, mostly mom.
    float lx = m.x, ly = m.y - 18;
    if (k.kmode == KMode::Wrestle && sib) { lx = sib->x; ly = sib->y - 8; }
    else if (k.kmode == KMode::Toy && k.toy >= 0 && k.toy < int(toys_.size())) { lx = toys_[k.toy].x; ly = toys_[k.toy].y; }
    else if (const Bug* b = k.kmode == KMode::Bug ? garden_.bug(k.bugId) : nullptr) { lx = b->x; ly = b->y; }
    k.lookTX = std::clamp((lx - k.x) * k.facing / 30.f, -1.f, 1.f);
    k.lookTY = std::clamp((ly - (k.y - 11)) / 20.f, -1.f, 1.f);
    const float lk = std::min(1.f, dt * 10);
    k.lookX = Lerp(k.lookX, k.lookTX, lk);
    k.lookY = Lerp(k.lookY, k.lookTY, lk);

    switch (k.state) {
    case CatState::Held:
        k.facing = mouse_.vx > 30 ? 1 : (mouse_.vx < -30 ? -1 : k.facing);
        k.x = std::clamp(mouse_.x, 14.f, w_ - 14.f);
        k.y = std::clamp(mouse_.y + 15, 32.f, groundY_);
        break;
    case CatState::Pounce:
        if (!k.batHit) {
            if (k.kmode == KMode::Wrestle && sib && sib->y >= groundY_ - 0.5f && std::fabs(sib->x - k.x) < 9 &&
                sib->state != CatState::Held && sib->state != CatState::Sleep) {
                k.batHit = true;
                spawn(PKind::Dust, sib->x, groundY_ - 1);
                if (rng_.chance(0.35f)) {
                    // Both tumble over together in a ball of fluff.
                    const int dir = k.facing;
                    const int turns = rng_.chance(0.5f) ? 2 : 1;
                    const float v = dir * rng_.range(30, 55);
                    kittenRoll(k, dir, v, turns);
                    kittenRoll(*sib, dir, v, turns);
                    sib->x = clampX(k.x + dir * 5);
                    break;
                }
                // Otherwise the sibling bounces away and the chase continues the other way round.
                sib->vx = (sib->x >= k.x ? 1 : -1) * rng_.range(40, 80);
                sib->vy = -rng_.range(80, 120);
                setState(*sib, CatState::Hop, 10, 0.06f);
            } else if (k.kmode == KMode::Bug) {
                if (const Bug* b = garden_.bug(k.bugId)) {
                    float bx = b->x - headX(k), by = b->y - headY(k);
                    if (bx * bx + by * by < 49) { k.batHit = true; garden_.scareBugs(b->x, b->y, 2); }
                }
            }
        }
        [[fallthrough]];
    case CatState::Hop:
    case CatState::Fall:
    case CatState::Startled:
        if (airborne(k, dt)) {
            if (k.state == CatState::Pounce) {
                if (k.kmode == KMode::Toy && k.toy >= 0 && k.toy < int(toys_.size())) {
                    Toy& t = toys_[k.toy];
                    if (!t.held && std::fabs(t.x - (k.x + k.facing * 5)) < 7 + t.r) {
                        t.vx = k.facing * rng_.range(50, 120);
                        t.vy = -rng_.range(20, 70);
                    }
                } else if (k.kmode == KMode::TailPounce && std::fabs(k.x - (m.x - m.facing * 16)) < 10 && rng_.chance(0.12f) &&
                           (m.state == CatState::Sit || m.state == CatState::Idle)) {
                    meow(cat_, 2); // mom's patient "mrrr"
                }
            }
            k.landedFrom = k.state;
            k.vx = k.vy = 0;
            setState(k, CatState::Land, 0.14f, 0.05f);
        }
        break;
    case CatState::Land:
        if (k.st >= k.dur) {
            kittenDecide(k);
            if (k.landedFrom == CatState::Fall && rng_.chance(0.5f)) meow(k, 1);
        }
        break;
    case CatState::Roll: {
        const float prog = std::clamp(k.st / k.dur, 0.f, 1.f);
        k.rollAngle = k.rollDir * 6.2831853f * k.rollTurns * (1 - (1 - prog) * (1 - prog)); // eases out
        k.x = clampX(k.x + k.vx * dt);
        k.vx *= std::exp(-2.0f * dt);
        k.curSpeed = std::fabs(k.vx);
        if ((k.fxTimer -= dt) <= 0 && std::fabs(k.vx) > 10) {
            k.fxTimer = 0.18f;
            spawn(PKind::Dust, k.x - k.rollDir * 4, groundY_ - 1);
        }
        if (k.st >= k.dur) {
            k.rollAngle = 0;
            if (k.kmode == KMode::Wrestle && rng_.chance(0.5f)) {
                // Pop out of the tumble with a little bounce.
                k.vx = -k.rollDir * rng_.range(20, 50);
                k.vy = -rng_.range(70, 100);
                setState(k, CatState::Hop, 10, 0.06f);
            } else {
                kittenDecide(k);
            }
        }
        break;
    }
    case CatState::Crouch: {
        float tx = k.pounceTarget;
        if (k.kmode == KMode::Wrestle && sib) tx = sib->x;
        else if (k.kmode == KMode::TailPounce) tx = m.x - m.facing * 16;
        else if (k.kmode == KMode::Toy && k.toy >= 0 && k.toy < int(toys_.size())) tx = toys_[k.toy].x;
        else if (const Bug* b = k.kmode == KMode::Bug ? garden_.bug(k.bugId) : nullptr) tx = b->x;
        if (std::fabs(tx - k.x) > 1) k.facing = tx > k.x ? 1 : -1;
        if (k.st >= k.dur) {
            float vy = k.kmode == KMode::TailPounce ? -90.f : -110.f;
            if (const Bug* b = k.kmode == KMode::Bug ? garden_.bug(k.bugId) : nullptr)
                vy = -std::clamp(std::sqrt(2 * kGravity * std::max(groundY_ - b->y - 8, 4.f)), 100.f, 190.f);
            kittenPounce(k, tx, vy);
        }
        break;
    }
    case CatState::Bat:
        if (!k.batHit && k.st >= 0.18f && k.toy >= 0 && k.toy < int(toys_.size())) {
            Toy& t = toys_[k.toy];
            if (!t.held && std::fabs(t.x - (k.x + k.facing * 8)) < t.r + 5 && t.y > groundY_ - 16) {
                t.vx = k.facing * rng_.range(60, 140);
                t.vy = -rng_.range(40, 110);
            }
            k.batHit = true;
        }
        if (k.st >= k.dur) kittenDecide(k);
        break;
    case CatState::Happy:
        if ((k.fxTimer -= dt) <= 0) {
            k.fxTimer = 0.5f;
            spawn(PKind::Heart, headX(k) + rng_.range(-2, 2), headY(k) - 6);
        }
        if (k.st >= k.dur) setState(k, CatState::Sit, restDur(1.5f, 3));
        break;
    case CatState::Yawn:
        if (k.st >= k.dur) {
            k.sleepMin = longDur(60, 180); // kittens nap properly
            setState(k, CatState::Sleep, 0, 1.0f);
        }
        break;
    case CatState::Sleep: {
        if ((k.fxTimer -= dt) <= 0) {
            k.fxTimer = rng_.range(2.2f, 3.2f);
            spawn(PKind::Z, headX(k) + k.facing * 2, headY(k) - 5, k.facing);
        }
        const bool momAwake = m.state != CatState::Sleep && m.state != CatState::Yawn;
        if (momAwake && k.energy > 60 && k.st > k.sleepMin) {
            k.kmode = KMode::Follow;
            setState(k, CatState::Wake, rng_.range(2.2f, 3.0f), 0.9f);
        }
        break;
    }
    case CatState::Wake:
    case CatState::Stretch:
        if (k.st >= k.dur) setState(k, k.state == CatState::Wake ? CatState::Sit : CatState::Idle, restDur(1.5f, 4));
        break;
    default:
        kittenThink(k, idx, dt);
        break;
    }

    blendPose(k, dt);
}

void World::startExplore(Cat& k, int idx, bool withSibling) {
    k.kmode = KMode::Explore;
    k.lead = -1;
    k.modeTime = 0;
    k.waypoints = 5 + int(rng_.next() % 5);
    k.exploreDone = false;
    k.modeLimit = longDur(120, 300);
    pickWaypoint(k);
    Cat* sib = kittens_.size() == 2 ? &kittens_[1 - idx] : nullptr;
    if (withSibling && sib) {
        sib->kmode = KMode::Explore;
        sib->lead = idx;
        sib->modeTime = 0;
        sib->modeLimit = k.modeLimit + 15;
    }
}

void World::kittenThink(Cat& k, int idx, float dt) {
    const Cat& m = cat_;
    Cat* sib = kittens_.size() == 2 ? &kittens_[1 - idx] : nullptr;
    const bool momAsleep = m.state == CatState::Sleep || m.state == CatState::Yawn;
    // After a play session they have a good long rest before the next one.
    auto stopPlay = [&] { k.kmode = KMode::Follow; k.lead = -1; k.playCd = longDur(40, 120); };

    // When mom settles down for a nap, a well-rested kitten sometimes stays up and goes exploring.
    if (momAsleep && !k.sawMomNap) {
        k.sawMomNap = true;
        k.napOut = k.energy > 70 && k.kmode != KMode::Nap && rng_.chance(0.35f);
        if (k.napOut && k.kmode == KMode::Follow) startExplore(k, idx, false);
    } else if (!momAsleep) {
        k.sawMomNap = false;
        k.napOut = false;
    }
    if (k.napOut && k.kmode != KMode::Explore) k.napOut = false; // back from the adventure: time to curl up

    if (k.energy < 25 || (momAsleep && !k.napOut)) {
        k.kmode = KMode::Nap; // explorers come home for a nap too
        k.lead = -1;
    } else if (k.kmode == KMode::Nap) {
        k.kmode = KMode::Follow;
    }
    if (k.kmode != KMode::Follow && k.kmode != KMode::Nap && k.modeTime > k.modeLimit) stopPlay();

    // Now and then, start a play session or an outing.
    if (k.kmode == KMode::Follow && k.playCd <= 0 && k.energy > 30 && rng_.uni() < dt * 0.45f * activity) {
        const bool canWrestle = sib && sib->kmode == KMode::Follow && std::fabs(sib->x - k.x) < 150 &&
                                sib->state != CatState::Sleep && sib->state != CatState::Held && sib->energy > 35;
        const bool canTail = (m.state == CatState::Sit || m.state == CatState::Idle || m.state == CatState::Groom) &&
                             std::fabs(m.x - k.x) < 120;
        int toy = -1;
        for (size_t i = 0; i < toys_.size(); ++i)
            if (!toys_[i].held && (toy < 0 || std::fabs(toys_[i].x - k.x) < std::fabs(toys_[toy].x - k.x))) toy = int(i);
        const int bug = garden_.nearestBug(k.x, 150, 40);
        const bool canPair = sib && sib->kmode == KMode::Follow && sib->state != CatState::Sleep &&
                             sib->state != CatState::Held && sib->energy > 35;
        const float w[] = { canWrestle ? 1.0f : 0.f, canTail ? 0.7f : 0.f, toy >= 0 ? 0.8f : 0.f, bug >= 0 ? 0.8f : 0.f,
                            1.8f /* wander off alone */, canPair ? 1.6f : 0.f /* wander off together */ };
        const int count = int(sizeof(w) / sizeof(w[0]));
        float total = 0;
        for (float v : w) total += v;
        if (total <= 0) {
            k.playCd = 3;
        } else {
            float r = rng_.uni() * total;
            int pick = 0;
            while (pick < count - 1 && r >= w[pick]) r -= w[pick++];
            k.modeTime = 0;
            // Play sessions run until they're done (or tired), not just a few seconds.
            switch (pick) {
            case 0:
                k.kmode = KMode::Wrestle;
                k.modeLimit = longDur(30, 90);
                sib->kmode = KMode::Wrestle;
                sib->modeTime = 0;
                sib->modeLimit = k.modeLimit;
                setState(*sib, CatState::Chase, 30);
                break;
            case 1: k.kmode = KMode::TailPounce; k.modeLimit = rng_.range(15, 35); break;
            case 2: k.kmode = KMode::Toy; k.toy = toy; k.modeLimit = longDur(30, 60); break;
            case 3: k.kmode = KMode::Bug; k.bugId = bug; k.modeLimit = rng_.range(20, 40); break;
            default:
                startExplore(k, idx, pick == 5);
                return;
            }
            setState(k, CatState::Chase, 30);
            return;
        }
    }
    auto approach = [&](float tx, float speed) {
        // Each kitten has its own pace that drifts a little, so siblings never move in lockstep.
        speed *= k.speedMul * (1 + 0.12f * std::sin(time_ * 1.7f + k.wobble) + 0.06f * std::sin(time_ * 4.3f + k.wobble * 2));
        moveToward(k, tx, speed, dt);
        // The gait follows how fast it's actually going (with a little hysteresis so it doesn't flicker).
        const bool running = k.moveSpeed > (k.state == CatState::Run ? 34.f : 46.f);
        const CatState want = running ? CatState::Run : CatState::Walk;
        if (k.state != CatState::Chase && k.state != want) setState(k, want, 30);
        // Now and then a running kitten bounds along with a little skip.
        if (running && rng_.uni() < dt * 0.12f * activity) {
            k.vx = k.facing * k.moveSpeed;
            k.vy = -rng_.range(60, 90);
            setState(k, CatState::Hop, 10, 0.06f);
        }
    };

    switch (k.kmode) {
    case KMode::Follow:
    case KMode::Nap: {
        float tx;
        if (momAsleep) tx = m.x + m.facing * (idx == 0 ? -15.f : 16.f); // curl up against mom
        else if (k.kmode == KMode::Nap) tx = k.x;                        // too tired to keep up
        else tx = m.x - m.facing * (24.f + 14.f * idx);                  // trail behind her
        tx = clampX(tx);
        const float d = tx - k.x;
        const bool moving = k.state == CatState::Walk || k.state == CatState::Run || k.state == CatState::Chase;
        bool wantMove = std::fabs(d) > (moving ? 3.f : k.lagDist);
        // Loose leash: while mom stays put, a kitten happily hangs about anywhere within its comfort range.
        const bool momStill = m.curSpeed == 0 && m.y >= groundY_ - 0.5f;
        if (k.kmode == KMode::Follow && !momAsleep && momStill && std::fabs(m.x - k.x) < k.leash * (moving ? 0.5f : 1.f))
            wantMove = false;
        // Keep running until well caught up (and only start once well behind), so the gait doesn't flicker.
        const float dash = k.state == CatState::Run ? k.dashDist * 0.5f : k.dashDist;
        if (wantMove) {
            approach(tx, std::fabs(d) > dash ? 70.f : 32.f);
        } else if (k.kmode == KMode::Follow && !momStill && !momAsleep && moving) {
            // Mom's still on the move: fall in step behind her instead of stopping and starting.
            approach(tx, std::max(m.curSpeed, 20.f));
        } else if (k.kmode == KMode::Nap) {
            k.facing = m.facing;
            setState(k, CatState::Yawn, 0.8f, 0.2f);
        } else if (moving) {
            k.facing = m.x >= k.x ? 1 : -1;
            setState(k, rng_.chance(0.6f) ? CatState::Sit : CatState::Idle, longDur(8, 25));
        } else if (k.st >= k.dur) {
            float r = rng_.uni();
            if (r < 0.03f * activity && k.energy > 50) {
                kittenRoll(k, rng_.chance(0.5f) ? 1 : -1, 0, 1); // a happy flop and roll
                break;
            }
            setState(k, r < 0.55f ? CatState::Sit : r < 0.8f ? CatState::Idle : CatState::Groom, longDur(8, 25));
            if (rng_.chance(0.08f * activity)) meow(k, 1);
        }
        break;
    }
    case KMode::Wrestle: {
        if (!sib || sib->kmode != KMode::Wrestle || sib->state == CatState::Held || sib->state == CatState::Sleep) {
            stopPlay();
            break;
        }
        if ((k.state == CatState::Sit || k.state == CatState::Idle) && k.st < k.dur) break; // catching its breath
        const float d = sib->x - k.x;
        if (std::fabs(d) > 12) approach(sib->x - Sgn(d) * 8, 65);
        else if (rng_.uni() < dt * 0.15f) {
            kittenRoll(k, d >= 0 ? -1 : 1, 0, 1); // flop over playfully
        } else if (sib->y >= groundY_ - 0.5f && sib->state != CatState::Roll && rng_.uni() < dt * 1.2f) {
            k.facing = d >= 0 ? 1 : -1;
            setState(k, CatState::Crouch, rng_.range(0.2f, 0.5f));
        }
        break;
    }
    case KMode::TailPounce: {
        if (m.state != CatState::Sit && m.state != CatState::Idle && m.state != CatState::Groom) { stopPlay(); break; }
        if ((k.state == CatState::Sit || k.state == CatState::Idle) && k.st < k.dur) break; // catching its breath
        const float tail = clampX(m.x - m.facing * 16);
        const float d = tail - k.x;
        if (std::fabs(d) > 12) approach(tail - Sgn(d) * 10, 32);
        else if (rng_.uni() < dt * 2) {
            k.facing = d >= 0 ? 1 : -1;
            setState(k, CatState::Crouch, rng_.range(0.4f, 0.9f));
        }
        break;
    }
    case KMode::Toy: {
        if (k.toy < 0 || k.toy >= int(toys_.size()) || toys_[k.toy].held) { stopPlay(); break; }
        if ((k.state == CatState::Sit || k.state == CatState::Idle) && k.st < k.dur) break; // catching its breath
        const Toy& t = toys_[k.toy];
        const float d = t.x - k.x, reach = 8 + t.r;
        if (std::fabs(d) > reach) approach(t.x - Sgn(d) * (reach - 2), std::fabs(d) > 40 ? 70.f : 32.f);
        else if (t.y > groundY_ - t.r - 4 && std::fabs(t.vx) < 120) {
            k.facing = d >= 0 ? 1 : -1;
            if (rng_.chance(0.5f)) setState(k, CatState::Bat, 0.45f);
            else setState(k, CatState::Crouch, rng_.range(0.3f, 0.6f));
        }
        break;
    }
    case KMode::Bug: {
        const Bug* b = garden_.bug(k.bugId);
        if (!b || b->mode == BugMode::Leaving || b->mode == BugMode::Perched || std::fabs(b->x - k.x) > 250) {
            stopPlay();
            break;
        }
        const float d = b->x - k.x;
        if (std::fabs(d) > 10) approach(b->x - Sgn(d) * 6, std::fabs(d) > 40 ? 70.f : 32.f);
        else if (groundY_ - b->y < 26 && rng_.uni() < dt * 3) {
            k.facing = d >= 0 ? 1 : -1;
            setState(k, CatState::Crouch, rng_.range(0.3f, 0.6f));
        }
        break;
    }
    case KMode::Explore: {
        const bool moving = k.state == CatState::Walk || k.state == CatState::Run || k.state == CatState::Chase;
        if (k.lead >= 0) {
            // Tagging along behind the sibling who's leading the expedition.
            if (!sib || sib->kmode != KMode::Explore || sib->lead >= 0) { stopPlay(); break; }
            const float tx = clampX(sib->x - sib->facing * (16.f + k.lagDist * 0.6f));
            const float d = tx - k.x;
            const bool leaderMoving = sib->curSpeed > 0;
            const float dash = k.state == CatState::Run ? k.dashDist * 0.5f : k.dashDist;
            if (std::fabs(d) > (moving ? 3.f : k.lagDist)) {
                approach(tx, std::fabs(d) > dash ? 70.f : 32.f);
            } else if (moving && leaderMoving) {
                approach(tx, std::max(sib->curSpeed, 20.f)); // keep in step while the leader is walking
            } else if (moving) {
                k.facing = sib->x >= k.x ? 1 : -1;
                setState(k, rng_.chance(0.6f) ? CatState::Sit : CatState::Idle, longDur(3, 10));
            } else if (k.st >= k.dur) {
                const float r = rng_.uni();
                setState(k, r < 0.5f ? CatState::Sit : r < 0.8f ? CatState::Idle : CatState::Groom, longDur(5, 15));
            }
            break;
        }
        if (!moving && k.st < k.dur) break; // pausing at a stop
        if (k.exploreDone) { // time to head back to mom
            stopPlay();
            k.playCd = longDur(30, 90); // a rest, then off again: kittens like to roam
            break;
        }
        const float d = k.exploreX - k.x;
        if (std::fabs(d) > 1.5f) {
            approach(k.exploreX, std::fabs(d) > 150 ? 55.f : 30.f); // amble, trotting on longer legs of the trip
            break;
        }
        // Arrived: look around (or sniff the flower it came for), then pick the next stop.
        if (k.exploreSniff) {
            k.exploreSniff = false;
            k.facing = k.sniffX >= k.x ? 1 : -1;
            garden_.push(k.sniffX, 1, k.facing * 15.f, 0.4f);
            setState(k, CatState::Sniff, restDur(1.5f, 3), 0.3f);
        } else {
            const float r = rng_.uni();
            setState(k, r < 0.35f ? CatState::Sit : r < 0.7f ? CatState::Idle : CatState::Groom, longDur(5, 15));
            if (rng_.chance(0.1f)) meow(k, 1);
        }
        if (--k.waypoints <= 0) {
            k.exploreDone = true;
            // At the last stop it often settles in for a while before heading home.
            const float r = rng_.uni();
            if (r < 0.25f && k.energy < 80) setState(k, CatState::Yawn, 0.8f, 0.2f); // a catnap away from mom
            else if (r < 0.75f) setState(k, rng_.chance(0.6f) ? CatState::Sit : CatState::Groom, longDur(15, 40));
        } else {
            pickWaypoint(k);
        }
        break;
    }
    }
}

void World::pickWaypoint(Cat& k) {
    float fx;
    if (rng_.chance(0.35f) && garden_.nearestFlower(k.x + rng_.range(-80, 80), 120, fx)) {
        const float side = fx >= k.x ? 1.f : -1.f;
        k.exploreX = clampX(fx - side * 7);
        k.sniffX = fx;
        k.exploreSniff = true;
        return;
    }
    // Head off in a random direction, turning back from the screen edges.
    float dir = rng_.chance(0.5f) ? 1.f : -1.f;
    if (k.x < w_ * 0.15f) dir = 1;
    else if (k.x > w_ * 0.85f) dir = -1;
    k.exploreX = clampX(k.x + dir * rng_.range(100, 300));
    k.exploreSniff = false;
}

Pose World::targetPose(const Cat& c) const {
    // Walking blends into running as the speed picks up.
    auto gait = [&](bool run) {
        if (c.curSpeed <= 0) return run ? PoseRun(c.phase) : PoseWalk(c.phase);
        const float t = RunBlend(c.curSpeed);
        if (t <= 0) return PoseWalk(c.phase);
        if (t >= 1) return PoseRun(c.phase);
        return LerpPose(PoseWalk(c.phase), PoseRun(c.phase), t);
    };
    switch (c.state) {
    case CatState::Walk: return gait(false);
    case CatState::Run: return gait(true);
    case CatState::Chase:
        if (c.curSpeed > 0) return gait(true);
        return (c.goal == Goal::Hunt || (c.kitten && c.kmode != KMode::Follow)) ? PoseCrouch(time_, 0) : PoseStand();
    case CatState::Sit:
    case CatState::Happy: return PoseSit();
    case CatState::Groom: return PoseGroom(time_);
    case CatState::Yawn: { Pose p = PoseSit(); p.mouth = c.st > 0.2f && c.st < 0.8f ? 1.f : 0.f; return p; }
    case CatState::Sleep: return PoseSleep(time_);
    case CatState::Wake: {
        // Sit up with a yawn first, then ease forward into the stretch.
        const float u = c.dur > 0 ? c.st / c.dur : 1;
        Pose sit = PoseSit();
        sit.mouth = u > 0.1f && u < 0.3f ? 1.f : 0.f;
        const float t = Smooth((u - 0.38f) / 0.25f);
        return t <= 0 ? sit : LerpPose(sit, PoseStretch(), t);
    }
    case CatState::Stretch: { Pose p = PoseStretch(); p.mouth = c.st > 0.3f && c.st < 1.0f ? 1.f : 0.f; return p; }
    case CatState::Crouch: return PoseCrouch(time_, 1);
    case CatState::Pounce:
    case CatState::Hop: return PoseAir(c.vy);
    case CatState::Startled: return PoseStartled();
    case CatState::Fall: return PoseFall();
    case CatState::Land: return PoseLand();
    case CatState::Bat: return PoseBat(std::clamp(c.st / 0.3f, 0.f, 1.f));
    case CatState::Held: return PoseHeld(time_);
    case CatState::Roll: { Pose p = PoseBall(); p.roll = c.rollAngle; return p; }
    case CatState::Sniff: {
        Pose p = PoseStand();
        p.by = -9.5f;
        p.hx = 11.5f;
        p.hy = -10.5f + std::sin(time_ * 7) * 0.4f;
        p.tailSway = 0.5f;
        return p;
    }
    case CatState::Idle:
    default: return PoseStand();
    }
}

Eyes World::eyes(const Cat& c) const {
    switch (c.state) {
    case CatState::Sleep: return Eyes::Closed;
    case CatState::Yawn: return c.st > 0.2f ? Eyes::Closed : Eyes::Open;
    case CatState::Happy:
    case CatState::Roll: return Eyes::Happy;
    case CatState::Groom: return Eyes::Closed;
    case CatState::Sniff: return c.st > 0.4f ? Eyes::Closed : Eyes::Open;
    case CatState::Startled: return Eyes::Wide;
    case CatState::Held: return Eyes::Closed;
    case CatState::Wake: return (c.dur > 0 && c.st / c.dur < 0.32f) ? Eyes::Closed : Eyes::Open; // still groggy
    case CatState::Stretch: return (c.st > 0.3f && c.st < 1.0f) ? Eyes::Closed : Eyes::Open;
    case CatState::Crouch:
    case CatState::Pounce: return Eyes::Wide;
    default: break;
    }
    if (c.goal == Goal::Hunt || c.goal == Goal::Bug || (c.kitten && c.kmode == KMode::Bug)) return Eyes::Wide;
    return c.blinkLeft > 0 ? Eyes::Closed : Eyes::Open;
}

void World::renderCat(Cat& c, Sprite& cv, std::vector<IRect>& rects) {
    CatLook look;
    look.stripes = CatHasStripes(color);
    if (c.kitten) {
        look.scale = kKittenScale;
        look.head = kKittenHead;
        look.lightCoat = c.lightCoat;
    }
    if (c.sprite.w != kCatW) c.sprite.resize(kCatW, kCatH);
    Pose p = c.pose;
    if (c.turnT < 1) {
        const float s = 1 - 0.55f * std::sin(3.14159265f * c.turnT);
        p.bx *= s; p.brx *= s; p.hx *= s; p.hauX *= s; p.tailX *= s;
        for (Leg& l : p.legs) { l.tx *= s; l.fx *= s; }
    }
    DrawCat(c.sprite, p, eyes(c), c.lookX, c.lookY, time_, look, c.state != CatState::Held);
    c.sprFlip = c.drawFacing < 0;
    c.sprDX = int(std::lround(c.x)) - (c.sprFlip ? (kCatW - 1 - kCatOX) : kCatOX);
    c.sprDY = int(std::lround(c.y)) - kCatOY;
    IRect b = c.sprite.bounds();
    if (c.state == CatState::Roll && !b.empty() && b.y1 > kCatOY + 1) c.sprDY -= b.y1 - (kCatOY + 1); // keep the tumbling ball on the ground
    Blit(cv, c.sprite, c.sprDX, c.sprDY, c.sprFlip);
    if (!b.empty()) {
        if (c.sprFlip) b = IRect{ kCatW - b.x1, b.y0, kCatW - b.x0, b.y1 };
        rects.push_back(IRect{ c.sprDX + b.x0, c.sprDY + b.y0, c.sprDX + b.x1, c.sprDY + b.y1 });
    }
}

void World::render(Sprite& cv, std::vector<IRect>& rects) {
    auto shadow = [&](float x, float rx) {
        cv.ellipse(x, groundY_ - 0.6f, rx, 1.3f, 0, P_SHADOW);
        rects.push_back(IRect{ int(x - rx) - 1, int(groundY_) - 3, int(x + rx) + 2, int(groundY_) + 1 });
    };
    auto lift = [&](const Cat& c) { return std::clamp(1 - (groundY_ - c.y) / 50, 0.35f, 1.f); };
    shadow(cat_.x, 9 * lift(cat_));
    for (const Cat& k : kittens_) shadow(k.x, 9 * kKittenScale * lift(k));
    for (const Toy& t : toys_) shadow(t.x, t.r * std::clamp(1 - (groundY_ - t.r - t.y) / 50, 0.35f, 1.f));

    for (const Toy& t : toys_) {
        if (t.kind == ToyKind::Yarn) DrawYarn(tmp_, t);
        else DrawToyMouse(tmp_);
        int dx = int(std::lround(t.x)) - (t.kind == ToyKind::Yarn ? 8 : (t.face < 0 ? 11 : 10));
        int dy = int(std::lround(t.y)) - 8;
        Blit(cv, tmp_, dx, dy, t.kind == ToyKind::Mouse && t.face < 0);
        rects.push_back(IRect{ dx, dy, dx + tmp_.w, dy + tmp_.h });
    }

    // Kittens behind mom; a kitten being carried is drawn on top.
    for (Cat& k : kittens_)
        if (k.state != CatState::Held) renderCat(k, cv, rects);
    renderCat(cat_, cv, rects);
    for (Cat& k : kittens_)
        if (k.state == CatState::Held) renderCat(k, cv, rects);

    for (const Particle& p : particles_) {
        int px = int(std::lround(p.x)), py = int(std::lround(p.y));
        if (p.kind == PKind::Dust) {
            float r = 0.6f + 1.6f * (p.life / p.maxLife);
            cv.circle(p.x, p.y, r, P_DUST);
            rects.push_back(IRect{ px - 3, py - 3, px + 4, py + 4 });
            continue;
        }
        if (p.kind == PKind::Word) {
            // The bubble sits on the side the cat faces, so its tail points back toward the head.
            const bool tailRight = p.vx < 0;
            DrawWord(tmp_, kWords[p.word % 3], tailRight);
            int dx = tailRight ? px - tmp_.w + 4 : px - 3, dy = py - 8;
            Blit(cv, tmp_, dx, dy, false);
            rects.push_back(IRect{ dx, dy, dx + tmp_.w, dy + tmp_.h });
            continue;
        }
        tmp_.resize(p.kind == PKind::Exclaim ? 3 : 9, 8);
        if (p.kind == PKind::Heart) tmp_.glyph(1, 1, kHeart, 6);
        else if (p.kind == PKind::Z) { tmp_.glyph(1, 1, kZ, 5); tmp_.outline(P_OUTLINE); }
        else { tmp_.glyph(1, 1, kBang, 5); tmp_.outline(P_OUTLINE); }
        int dx = px - tmp_.w / 2, dy = py - 4;
        Blit(cv, tmp_, dx, dy, false);
        rects.push_back(IRect{ dx, dy, dx + tmp_.w, dy + tmp_.h });
    }
}

int World::hitCat(int x, int y) const {
    auto hit = [&](const Cat& c) {
        int sx = x - c.sprDX, sy = y - c.sprDY;
        if (c.sprite.w == 0 || sx < 0 || sy < 0 || sx >= kCatW || sy >= kCatH) return false;
        if (c.sprFlip) sx = kCatW - 1 - sx;
        return c.sprite.get(sx, sy) != P_NONE;
    };
    // Front to back: a carried kitten, then mom, then the rest.
    for (size_t i = 0; i < kittens_.size(); ++i)
        if (kittens_[i].state == CatState::Held && hit(kittens_[i])) return int(i) + 1;
    if (hit(cat_)) return 0;
    for (size_t i = 0; i < kittens_.size(); ++i)
        if (hit(kittens_[i])) return int(i) + 1;
    return -1;
}
int World::hitToy(int x, int y) const {
    for (int i = int(toys_.size()) - 1; i >= 0; --i) {
        const Toy& t = toys_[i];
        float dx = x + 0.5f - t.x, dy = y + 0.5f - t.y;
        float r = t.r + 2.5f;
        if (dx * dx + dy * dy <= r * r) return i;
    }
    return -1;
}

void World::onCatClicked(int who) {
    if (who > 0 && who <= int(kittens_.size())) {
        Cat& k = kittens_[who - 1];
        if (k.state == CatState::Pounce || k.state == CatState::Hop || k.state == CatState::Fall ||
            k.state == CatState::Held) return;
        k.kmode = KMode::Follow;
        k.fxTimer = 0;
        setState(k, CatState::Happy, 2.2f);
        if (rng_.chance(0.5f)) meow(k, 1);
        return;
    }
    Cat& c = cat_;
    if (c.state == CatState::Sleep || c.state == CatState::Yawn) {
        c.happyAfterWake = true;
        startPhase(Phase::Lounge);
        c.sleepMin = 0;
        setState(CatState::Wake, 1.6f, 0.4f);
        return;
    }
    if (c.state == CatState::Pounce || c.state == CatState::Hop || c.state == CatState::Fall ||
        c.state == CatState::Startled || c.state == CatState::Held) return;
    c.goal = Goal::None;
    c.toy = -1;
    c.grumpy = 0;
    c.boredom = std::max(0.f, c.boredom - 10);
    c.fxTimer = 0;
    setState(CatState::Happy, 2.6f);
    if (rng_.chance(0.4f)) meow(2); // contented trill when petted
}
void World::pokeToy(int i) {
    if (i < 0 || i >= int(toys_.size())) return;
    toys_[i].vy = -170;
    toys_[i].vx += rng_.range(-60, 60);
}

void World::beginDragCat(int who) {
    if (drag_ != Drag::None) return;
    if (who > 0 && who <= int(kittens_.size())) {
        Cat& k = kittens_[who - 1];
        k.kmode = KMode::Follow;
        drag_ = Drag::Cat;
        dragCat_ = who;
        setState(k, CatState::Held, 0, 0.08f);
        return;
    }
    Cat& c = cat_;
    c.goal = Goal::None;
    c.toy = -1;
    drag_ = Drag::Cat;
    dragCat_ = 0;
    setState(CatState::Held, 0, 0.08f);
}
void World::beginDragToy(int i) {
    if (drag_ != Drag::None || i < 0 || i >= int(toys_.size())) return;
    drag_ = Drag::Toy;
    dragToy_ = i;
    toys_[i].held = true;
}

void World::endDrag() {
    if (drag_ == Drag::Cat) {
        Cat& c = dragCat_ > 0 && dragCat_ <= int(kittens_.size()) ? kittens_[dragCat_ - 1] : cat_;
        if (c.state == CatState::Held) {
            c.vx = std::clamp(mouse_.vx, -400.f, 400.f) * 0.6f;
            c.vy = std::clamp(mouse_.vy, -400.f, 400.f) * 0.6f;
            setState(c, CatState::Fall, 10, 0.1f);
        }
    } else if (drag_ == Drag::Toy && dragToy_ >= 0 && dragToy_ < int(toys_.size())) {
        Toy& t = toys_[dragToy_];
        t.held = false;
        t.vx = std::clamp(mouse_.vx, -600.f, 600.f);
        t.vy = std::clamp(mouse_.vy, -600.f, 600.f);
        Cat& c = cat_;
        bool calm = c.goal == Goal::None && (c.state == CatState::Idle || c.state == CatState::Sit ||
                                             c.state == CatState::Walk || c.state == CatState::Groom);
        if (calm && std::fabs(t.vx) + std::fabs(t.vy) > 80) { c.boredom += 30; startPlay(); }
    }
    drag_ = Drag::None;
    dragToy_ = -1;
}

void World::addToy(ToyKind kind) {
    if (toys_.size() >= kMaxToys) {
        toys_.erase(toys_.begin());
        if (cat_.toy >= 0) --cat_.toy;
        for (Cat& k : kittens_)
            if (k.toy >= 0) --k.toy;
    }
    Toy t;
    t.kind = kind;
    t.r = kind == ToyKind::Yarn ? 4.f : 3.f;
    float side = cat_.x < w_ / 2.f ? 1.f : -1.f;
    t.x = std::clamp(cat_.x + side * rng_.range(60, 160), t.r, w_ - t.r);
    t.y = 8;
    t.vx = side * rng_.range(20, 90);
    t.vy = -40;
    t.face = side > 0 ? 1 : -1;
    toys_.push_back(t);
    for (Toy& o : toys_) o.held = false;
    if (drag_ == Drag::Toy) drag_ = Drag::None;
    cat_.boredom = std::min(100.f, cat_.boredom + 25);
    if (!sleeping() && cat_.mood != Phase::Play) startPhase(Phase::Play);
    if (cat_.goal == Goal::Play) cat_.toy = int(toys_.size()) - 1;
}

void World::clearToys() {
    toys_.clear();
    if (drag_ == Drag::Toy) drag_ = Drag::None;
    if (cat_.goal == Goal::Play) endGoal();
    for (Cat& k : kittens_) {
        k.toy = -1;
        if (k.kmode == KMode::Toy) k.kmode = KMode::Follow;
    }
}

void World::napNow() {
    Cat& c = cat_;
    if (c.state == CatState::Held) return;
    c.goal = Goal::None;
    startPhase(Phase::Nap);
    c.sleepMin = 0;
    c.y = groundY_;
    setState(CatState::Yawn, 1.0f, 0.2f);
}

void World::wakeUp() {
    if (sleeping()) { cat_.sleepMin = 0; startPhase(Phase::Lounge); setState(CatState::Wake, 1.6f, 0.4f); }
}

bool World::sleeping() const { return cat_.state == CatState::Sleep || cat_.state == CatState::Yawn; }

bool World::busy() const {
    if (cat_.state != CatState::Sleep || drag_ != Drag::None || garden_.animating()) return true;
    for (const Cat& k : kittens_)
        if (k.state != CatState::Sleep) return true;
    for (const Toy& t : toys_)
        if (t.vx != 0 || t.vy != 0 || t.y < groundY_ - t.r - 0.01f) return true;
    return false;
}

void RenderCatIcon(CatColor color, uint32_t* out) {
    SetCatPalette(color);
    Sprite s;
    s.resize(kCatW, kCatH);
    Pose p = PoseSit();
    p.tailSway = 0;
    CatLook look;
    look.stripes = CatHasStripes(color);
    DrawCat(s, p, Eyes::Open, 0, 0, 0, look, true);
    IRect b = s.bounds();
    std::memset(out, 0, 32 * 32 * sizeof(uint32_t));
    if (b.empty()) return;
    int bw = b.x1 - b.x0, bh = b.y1 - b.y0;
    int side = std::max(bw, bh);
    int offX = b.x0 - (side - bw) / 2, offY = b.y0 - (side - bh);
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            int sx = offX + x * side / 32, sy = offY + y * side / 32;
            out[y * 32 + x] = g_palette[s.get(sx, sy)];
        }
}

void RenderPoseSheet(CatColor color, Sprite& out) {
    SetCatPalette(color);
    struct Entry { Pose p; Eyes e; bool clamp; };
    const Entry entries[] = {
        { PoseStand(), Eyes::Open, true }, { PoseWalk(0), Eyes::Open, true }, { PoseWalk(1.6f), Eyes::Open, true },
        { PoseRun(0), Eyes::Open, true }, { PoseRun(1.6f), Eyes::Open, true }, { PoseRun(3.2f), Eyes::Open, true },
        { PoseSit(), Eyes::Open, true }, { PoseSit(), Eyes::Happy, true }, { PoseGroom(0), Eyes::Closed, true },
        { PoseSleep(0), Eyes::Closed, true }, { PoseCrouch(0, 0), Eyes::Wide, true }, { PoseAir(-150), Eyes::Wide, true },
        { PoseAir(150), Eyes::Wide, true }, { PoseStartled(), Eyes::Wide, true }, { PoseFall(), Eyes::Open, true },
        { PoseLand(), Eyes::Open, true }, { PoseBat(0), Eyes::Open, true }, { PoseBat(1), Eyes::Open, true },
        { PoseHeld(0), Eyes::Closed, false }, { PoseStretch(), Eyes::Closed, true }, { PoseSit(), Eyes::Open, true },
        { PoseBall(), Eyes::Happy, false }, { PoseBall(), Eyes::Happy, false }, { PoseBall(), Eyes::Happy, false },
        { PoseBall(), Eyes::Happy, false },
    };
    const int n = int(sizeof(entries) / sizeof(entries[0]));
    const int cols = 10;
    const int momRows = (n + cols - 1) / cols;
    out.resize(kCatW * cols, kCatH * momRows + 2 * (kCatH - 16) + 20);
    Sprite s;
    s.resize(kCatW, kCatH);
    CatLook look;
    look.stripes = CatHasStripes(color);
    for (int i = 0; i < n; ++i) {
        Pose p = entries[i].p;
        if (i == 19 || i == 20) p.mouth = 1; // yawn-stretch, meowing
        if (i >= 21) p.roll = (i - 21) * 1.5708f; // tumbling a quarter turn at a time
        DrawCat(s, p, entries[i].e, 0, 0, 0, look, entries[i].clamp);
        Blit(out, s, (i % cols) * kCatW, (i / cols) * kCatH, false);
    }
    // Kittens in both coats (they're short, so their rows are packed tighter).
    const Entry kitten[] = {
        { PoseStand(), Eyes::Open, true }, { PoseWalk(1.6f), Eyes::Open, true }, { PoseRun(1.6f), Eyes::Open, true },
        { PoseSit(), Eyes::Open, true }, { PoseSit(), Eyes::Happy, true }, { PoseSleep(0), Eyes::Closed, true },
        { PoseCrouch(0, 0), Eyes::Wide, true }, { PoseAir(-120), Eyes::Wide, true }, { PoseBat(0), Eyes::Open, true },
        { PoseBall(), Eyes::Happy, false },
    };
    for (int coat = 0; coat < 2; ++coat) {
        CatLook kl = look;
        kl.scale = kKittenScale;
        kl.head = kKittenHead;
        kl.lightCoat = coat == 1;
        for (int i = 0; i < 10; ++i) {
            Pose kp = kitten[i].p;
            if (i == 9) kp.roll = 2.4f + coat; // mid-tumble
            DrawCat(s, kp, kitten[i].e, 0, 0, 0, kl, kitten[i].clamp);
            Blit(out, s, i * kCatW, momRows * kCatH + coat * (kCatH - 16) - 16, false);
        }
    }
    Toy t;
    t.r = 4;
    Sprite ts;
    for (int i = 0; i < 4; ++i) {
        t.angle = i * 0.8f;
        DrawYarn(ts, t);
        Blit(out, ts, 4 + i * 20, out.h - 18, false);
    }
    DrawToyMouse(ts);
    Blit(out, ts, 90, out.h - 16, false);
    for (int i = 0; i < 3; ++i) {
        DrawWord(ts, kWords[i], i == 1);
        Blit(out, ts, 120 + i * 26, out.h - 14, false);
    }
}
