#pragma once
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cmath>

// Palette indices. Everything is drawn into low-res index buffers and only
// converted to BGRA when the dirty region is upscaled into the window DIB.
enum Pal : uint8_t {
    P_NONE = 0, P_OUTLINE, P_FUR, P_FUR_DARK, P_FUR_LIGHT, P_PINK, P_EYE, P_WHITE,
    P_SHADOW, P_RED, P_YARN, P_YARN_DARK, P_TOY, P_TOY_DARK, P_GOLD, P_DUST,
    P_LEAF, P_LEAF_DARK, P_LEAF_LIGHT, P_BARK, P_BARK_DARK, P_PURPLE, P_ORANGE, P_SCENE_LINE,
    P_COUNT
};

enum class CatColor : int { Ginger = 0, Gray, Black, White, Count };

struct Rng {
    uint64_t s = 0x9E3779B97F4A7C15ull;
    uint32_t next() { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return uint32_t(s >> 11); }
    float uni() { return (next() & 0xFFFFFF) / float(0x1000000); }
    float range(float a, float b) { return a + (b - a) * uni(); }
    bool chance(float p) { return uni() < p; }
};

struct IRect {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0; // half-open
    bool empty() const { return x1 <= x0 || y1 <= y0; }
    IRect unite(const IRect& o) const {
        if (empty()) return o;
        if (o.empty()) return *this;
        return { std::min(x0, o.x0), std::min(y0, o.y0), std::max(x1, o.x1), std::max(y1, o.y1) };
    }
    IRect clip(int w, int h) const {
        IRect r{ std::max(x0, 0), std::max(y0, 0), std::min(x1, w), std::min(y1, h) };
        if (r.empty()) return {};
        return r;
    }
    bool touches(const IRect& o, int margin) const {
        return !(o.x0 > x1 + margin || o.x1 < x0 - margin || o.y0 > y1 + margin || o.y1 < y0 - margin);
    }
};

struct Sprite {
    int w = 0, h = 0;
    std::vector<uint8_t> px;

    void resize(int nw, int nh) { w = nw; h = nh; px.assign(size_t(w) * h, 0); }
    void clear() { std::fill(px.begin(), px.end(), uint8_t(0)); }
    uint8_t get(int x, int y) const { return (x < 0 || y < 0 || x >= w || y >= h) ? 0 : px[size_t(y) * w + x]; }
    void set(int x, int y, uint8_t c) { if (x >= 0 && y >= 0 && x < w && y < h) px[size_t(y) * w + x] = c; }
    void setf(float x, float y, uint8_t c) { set(int(std::floor(x)), int(std::floor(y)), c); }

    void circle(float cx, float cy, float r, uint8_t c);
    void ellipse(float cx, float cy, float rx, float ry, float ang, uint8_t c);
    void capsule(float x0, float y0, float x1, float y1, float r, uint8_t c);
    void tri(float ax, float ay, float bx, float by, float qx, float qy, uint8_t c);
    // rows use: '.' empty, k outline, r red, w white, y gold, p pink
    void glyph(int x, int y, const char* const* rows, int nrows);
    void outline(uint8_t c);
    IRect bounds() const;
};

// Copies non-empty pixels of src into dst with src's top-left at (dx,dy).
void Blit(Sprite& dst, const Sprite& src, int dx, int dy, bool flipX);
// Same, but only writes pixels inside clip (dst coordinates).
void BlitClip(Sprite& dst, const Sprite& src, int dx, int dy, const IRect& clip);
// Clears the given rectangle of dst.
void ClearRect(Sprite& dst, const IRect& r);

void SetCatPalette(CatColor color);
bool CatHasStripes(CatColor color);
extern uint32_t g_palette[P_COUNT]; // premultiplied BGRA
