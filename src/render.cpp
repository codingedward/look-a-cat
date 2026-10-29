#include "render.h"

uint32_t g_palette[P_COUNT];

static uint32_t Premul(int r, int g, int b, int a = 255) {
    r = r * a / 255; g = g * a / 255; b = b * a / 255;
    return (uint32_t(a) << 24) | (uint32_t(r) << 16) | (uint32_t(g) << 8) | uint32_t(b);
}

void SetCatPalette(CatColor color) {
    g_palette[P_NONE]      = 0;
    g_palette[P_PINK]      = Premul(240, 140, 160);
    g_palette[P_EYE]       = Premul(30, 30, 35);
    g_palette[P_WHITE]     = Premul(255, 255, 255);
    g_palette[P_SHADOW]    = Premul(0, 0, 0, 70);
    g_palette[P_RED]       = Premul(235, 60, 90);
    g_palette[P_YARN]      = Premul(90, 150, 230);
    g_palette[P_YARN_DARK] = Premul(50, 95, 175);
    g_palette[P_TOY]       = Premul(170, 170, 180);
    g_palette[P_TOY_DARK]  = Premul(110, 110, 125);
    g_palette[P_GOLD]      = Premul(255, 205, 60);
    g_palette[P_DUST]      = Premul(225, 225, 225, 150);
    g_palette[P_LEAF]       = Premul(95, 175, 70);
    g_palette[P_LEAF_DARK]  = Premul(55, 128, 58);
    g_palette[P_LEAF_LIGHT] = Premul(160, 212, 95);
    g_palette[P_BARK]       = Premul(130, 88, 56);
    g_palette[P_BARK_DARK]  = Premul(92, 60, 40);
    g_palette[P_PURPLE]     = Premul(165, 115, 225);
    g_palette[P_ORANGE]     = Premul(240, 150, 50);
    g_palette[P_SCENE_LINE] = Premul(28, 58, 34);

    switch (color) {
    default:
    case CatColor::Ginger:
        g_palette[P_OUTLINE]   = Premul(60, 35, 25);
        g_palette[P_FUR]       = Premul(235, 145, 60);
        g_palette[P_FUR_DARK]  = Premul(185, 95, 40);
        g_palette[P_FUR_LIGHT] = Premul(252, 222, 180);
        break;
    case CatColor::Gray:
        g_palette[P_OUTLINE]   = Premul(40, 40, 48);
        g_palette[P_FUR]       = Premul(150, 155, 168);
        g_palette[P_FUR_DARK]  = Premul(100, 105, 118);
        g_palette[P_FUR_LIGHT] = Premul(220, 222, 230);
        break;
    case CatColor::Black:
        g_palette[P_OUTLINE]   = Premul(10, 10, 14);
        g_palette[P_FUR]       = Premul(48, 48, 56);
        g_palette[P_FUR_DARK]  = Premul(30, 30, 36);
        g_palette[P_FUR_LIGHT] = Premul(90, 90, 102);
        g_palette[P_EYE]       = Premul(250, 210, 70);
        break;
    case CatColor::White:
        g_palette[P_OUTLINE]   = Premul(95, 95, 110);
        g_palette[P_FUR]       = Premul(246, 246, 248);
        g_palette[P_FUR_DARK]  = Premul(205, 205, 215);
        g_palette[P_FUR_LIGHT] = Premul(255, 255, 255);
        g_palette[P_EYE]       = Premul(60, 140, 200);
        break;
    }
}

bool CatHasStripes(CatColor color) { return color == CatColor::Ginger || color == CatColor::Gray; }

void Sprite::circle(float cx, float cy, float r, uint8_t c) {
    int x0 = std::max(0, int(std::floor(cx - r))), x1 = std::min(w - 1, int(std::ceil(cx + r)));
    int y0 = std::max(0, int(std::floor(cy - r))), y1 = std::min(h - 1, int(std::ceil(cy + r)));
    float r2 = r * r;
    for (int y = y0; y <= y1; ++y) {
        float dy = y + 0.5f - cy;
        for (int x = x0; x <= x1; ++x) {
            float dx = x + 0.5f - cx;
            if (dx * dx + dy * dy <= r2) px[size_t(y) * w + x] = c;
        }
    }
}

void Sprite::ellipse(float cx, float cy, float rx, float ry, float ang, uint8_t c) {
    float r = std::max(rx, ry);
    int x0 = std::max(0, int(std::floor(cx - r))), x1 = std::min(w - 1, int(std::ceil(cx + r)));
    int y0 = std::max(0, int(std::floor(cy - r))), y1 = std::min(h - 1, int(std::ceil(cy + r)));
    float cs = std::cos(ang), sn = std::sin(ang);
    float irx = 1.0f / (rx * rx), iry = 1.0f / (ry * ry);
    for (int y = y0; y <= y1; ++y) {
        float dy = y + 0.5f - cy;
        for (int x = x0; x <= x1; ++x) {
            float dx = x + 0.5f - cx;
            float u = dx * cs + dy * sn, v = -dx * sn + dy * cs;
            if (u * u * irx + v * v * iry <= 1.0f) px[size_t(y) * w + x] = c;
        }
    }
}

void Sprite::capsule(float ax, float ay, float bx, float by, float r, uint8_t c) {
    int x0 = std::max(0, int(std::floor(std::min(ax, bx) - r))), x1 = std::min(w - 1, int(std::ceil(std::max(ax, bx) + r)));
    int y0 = std::max(0, int(std::floor(std::min(ay, by) - r))), y1 = std::min(h - 1, int(std::ceil(std::max(ay, by) + r)));
    float ex = bx - ax, ey = by - ay;
    float len2 = ex * ex + ey * ey;
    float r2 = r * r;
    for (int y = y0; y <= y1; ++y) {
        float py = y + 0.5f - ay;
        for (int x = x0; x <= x1; ++x) {
            float pxl = x + 0.5f - ax;
            float t = len2 > 0 ? std::clamp((pxl * ex + py * ey) / len2, 0.0f, 1.0f) : 0.0f;
            float dx = pxl - ex * t, dy = py - ey * t;
            if (dx * dx + dy * dy <= r2) px[size_t(y) * w + x] = c;
        }
    }
}

void Sprite::tri(float ax, float ay, float bx, float by, float qx, float qy, uint8_t c) {
    int x0 = std::max(0, int(std::floor(std::min({ ax, bx, qx })))), x1 = std::min(w - 1, int(std::ceil(std::max({ ax, bx, qx }))));
    int y0 = std::max(0, int(std::floor(std::min({ ay, by, qy })))), y1 = std::min(h - 1, int(std::ceil(std::max({ ay, by, qy }))));
    auto edge = [](float x0, float y0, float x1, float y1, float x, float y) { return (x1 - x0) * (y - y0) - (y1 - y0) * (x - x0); };
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            float fx = x + 0.5f, fy = y + 0.5f;
            float e0 = edge(ax, ay, bx, by, fx, fy), e1 = edge(bx, by, qx, qy, fx, fy), e2 = edge(qx, qy, ax, ay, fx, fy);
            if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) px[size_t(y) * w + x] = c;
        }
    }
}

void Sprite::glyph(int gx, int gy, const char* const* rows, int nrows) {
    for (int j = 0; j < nrows; ++j) {
        for (int i = 0; rows[j][i]; ++i) {
            uint8_t c = 0;
            switch (rows[j][i]) {
            case 'k': c = P_OUTLINE; break;
            case 'r': c = P_RED; break;
            case 'w': c = P_WHITE; break;
            case 'y': c = P_GOLD; break;
            case 'p': c = P_PINK; break;
            default: break;
            }
            if (c) set(gx + i, gy + j, c);
        }
    }
}

void Sprite::outline(uint8_t c) {
    static thread_local std::vector<uint8_t> src;
    src = px;
    auto solid = [&](int x, int y) {
        if (x < 0 || y < 0 || x >= w || y >= h) return false;
        uint8_t v = src[size_t(y) * w + x];
        return v != P_NONE && v != P_SHADOW && v != P_DUST;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (src[size_t(y) * w + x] == P_NONE && (solid(x - 1, y) || solid(x + 1, y) || solid(x, y - 1) || solid(x, y + 1)))
                px[size_t(y) * w + x] = c;
}

IRect Sprite::bounds() const {
    IRect r{ w, h, 0, 0 };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (px[size_t(y) * w + x]) {
                r.x0 = std::min(r.x0, x); r.x1 = std::max(r.x1, x + 1);
                r.y0 = std::min(r.y0, y); r.y1 = std::max(r.y1, y + 1);
            }
    return r.empty() ? IRect{} : r;
}

void Blit(Sprite& dst, const Sprite& src, int dx, int dy, bool flipX) {
    for (int y = 0; y < src.h; ++y) {
        int ty = dy + y;
        if (ty < 0 || ty >= dst.h) continue;
        const uint8_t* row = &src.px[size_t(y) * src.w];
        for (int x = 0; x < src.w; ++x) {
            uint8_t c = row[flipX ? (src.w - 1 - x) : x];
            if (!c) continue;
            int tx = dx + x;
            if (tx < 0 || tx >= dst.w) continue;
            dst.px[size_t(ty) * dst.w + tx] = c;
        }
    }
}

void BlitClip(Sprite& dst, const Sprite& src, int dx, int dy, const IRect& clip) {
    IRect c = clip.clip(dst.w, dst.h);
    int y0 = std::max(c.y0, dy), y1 = std::min(c.y1, dy + src.h);
    int x0 = std::max(c.x0, dx), x1 = std::min(c.x1, dx + src.w);
    for (int y = y0; y < y1; ++y) {
        const uint8_t* row = &src.px[size_t(y - dy) * src.w];
        uint8_t* out = &dst.px[size_t(y) * dst.w];
        for (int x = x0; x < x1; ++x)
            if (uint8_t v = row[x - dx]) out[x] = v;
    }
}

void ClearRect(Sprite& dst, const IRect& r) {
    IRect c = r.clip(dst.w, dst.h);
    for (int y = c.y0; y < c.y1; ++y) std::fill_n(&dst.px[size_t(y) * dst.w + c.x0], c.x1 - c.x0, uint8_t(0));
}
