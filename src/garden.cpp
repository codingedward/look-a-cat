#include "garden.h"
#include <cmath>

namespace {

struct Size { int w, h; };
Size SpriteSize(PlantKind k) {
    switch (k) {
    case PlantKind::Tree: return { 72, 64 };
    case PlantKind::Bush: return { 32, 18 };
    case PlantKind::Fern: return { 34, 20 };
    case PlantKind::Mushroom: return { 12, 10 };
    case PlantKind::Flower: return { 26, 22 };
    case PlantKind::Grass: default: return { 26, 14 };
    }
}

float Reach(PlantKind k) {
    switch (k) {
    case PlantKind::Bush: return 8;
    case PlantKind::Fern: return 6;
    case PlantKind::Flower: return 2.5f;
    case PlantKind::Grass: return 4;
    default: return -1; // trees and mushrooms aren't brushed aside
    }
}

float MaxSway(PlantKind k) {
    switch (k) {
    case PlantKind::Tree: return 0.35f;
    case PlantKind::Bush: return 0.5f;
    case PlantKind::Fern: return 0.6f;
    default: return 0.8f;
    }
}

Rng Seeded(uint32_t seed) {
    Rng r;
    r.s = uint64_t(seed) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    r.next();
    return r;
}

bool Overlaps(const IRect& a, const IRect& b) {
    return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

void MergeRects(std::vector<IRect>& rs) {
    for (bool merged = true; merged;) {
        merged = false;
        for (size_t i = 0; i < rs.size() && !merged; ++i)
            for (size_t j = i + 1; j < rs.size(); ++j)
                if (rs[i].touches(rs[j], 2)) {
                    rs[i] = rs[i].unite(rs[j]);
                    rs.erase(rs.begin() + j);
                    merged = true;
                    break;
                }
    }
}

} // namespace

void Garden::generate(int width, int groundY, unsigned parts, uint32_t seed) {
    plants_.clear();
    leaves_.clear();
    bugs_.clear();
    flowers_.clear();
    pendingErase_.clear();
    treeIdx_ = -1;
    parts_ = parts & GardenAll;
    w_ = width;
    ground_ = groundY;
    needRedraw_ = true;
    rng_ = Seeded(seed);
    gustTimer_ = rng_.range(30, 90);
    gustDir_ = 0;
    if (!parts_) return;

    auto partOf = [](PlantKind k) {
        return (k == PlantKind::Flower || k == PlantKind::Mushroom) ? unsigned(GardenFlowers)
             : k == PlantKind::Tree ? unsigned(GardenTree) : unsigned(GardenGrass);
    };
    auto add = [&](PlantKind k, float x, unsigned part) {
        Plant p;
        p.kind = k;
        p.x = std::clamp(x, 8.f, w_ - 8.f);
        p.seed = rng_.next() | 1;
        p.part = uint8_t(part);
        if (parts_ & part) plants_.push_back(p);
    };

    {
        // Near one end of the taskbar so it stays out of the way; far enough in to keep the canopy on screen.
        float inset = rng_.range(30, 45);
        float tx = rng_.chance(0.5f) ? inset : w_ - inset;
        add(PlantKind::Tree, tx, GardenTree);
        add(rng_.chance(0.5f) ? PlantKind::Mushroom : PlantKind::Fern, tx + rng_.range(8, 16) * (rng_.chance(0.5f) ? 1 : -1), GardenTree);
    }

    const int patches = std::max(3, w_ / 220);
    for (int i = 0; i < patches; ++i) {
        float center = rng_.range(20, w_ - 20.f), half = rng_.range(30, 110);
        for (float x = center - half; x < center + half; x += rng_.range(5, 11)) {
            float r = rng_.uni();
            PlantKind k = r < 0.62f ? PlantKind::Grass : r < 0.85f ? PlantKind::Flower : r < 0.92f ? PlantKind::Fern
                        : r < 0.97f ? PlantKind::Bush : PlantKind::Mushroom;
            add(k, x, partOf(k));
        }
    }
    for (float x = rng_.range(0, 40); x < w_; x += rng_.range(40, 110)) {
        PlantKind k = rng_.chance(0.2f) ? PlantKind::Flower : PlantKind::Grass;
        add(k, x, partOf(k));
    }

    // Enum order is back-to-front draw order.
    std::stable_sort(plants_.begin(), plants_.end(), [](const Plant& a, const Plant& b) {
        return a.kind != b.kind ? a.kind < b.kind : a.x < b.x;
    });
    for (size_t i = 0; i < plants_.size(); ++i) {
        Plant& p = plants_[i];
        Size sz = SpriteSize(p.kind);
        int dx = int(std::lround(p.x)) - sz.w / 2, dy = ground_ - (sz.h - 1);
        p.rect = IRect{ dx, dy, dx + sz.w, dy + sz.h };
        if (p.kind == PlantKind::Tree) treeIdx_ = int(i);
        if (p.kind == PlantKind::Flower) flowers_.push_back(int(i));
    }
    // Drawn after the layout so adding bugs doesn't change existing garden layouts.
    bugTimer_ = rng_.range(8, 25);
}

void Garden::kick(Plant& p, float dv) {
    p.swayV += dv;
    p.active = true;
    needRedraw_ = true;
}

void Garden::push(float x, float halfWidth, float vx, float dt) {
    if (std::fabs(vx) < 1) return;
    for (Plant& p : plants_) {
        float reach = Reach(p.kind);
        if (reach < 0 || std::fabs(p.x - x) >= halfWidth + reach) continue;
        kick(p, std::clamp(vx, -160.f, 160.f) * (p.kind == PlantKind::Bush ? 0.12f : 0.25f) * dt);
    }
}

void Garden::impulse(float x, float radius, float strength) {
    for (Plant& p : plants_) {
        float d = std::fabs(p.x - x);
        float dir = p.x >= x ? 1.f : -1.f;
        if (p.kind == PlantKind::Tree) {
            if (d < radius + 10) {
                kick(p, dir * strength * 0.3f);
                dropLeaves(1 + int(rng_.uni() * 2 * std::min(strength, 3.f)));
            }
        } else if (Reach(p.kind) >= 0 && d < radius) {
            kick(p, dir * strength * 2 * (1 - d / radius));
        }
    }
}

void Garden::dropLeaves(int count) {
    if (!hasTree()) return;
    for (int i = 0; i < count && leaves_.size() < 20; ++i) {
        FallingLeaf l;
        l.x = treeX() + rng_.range(-15, 15);
        l.y = ground_ - rng_.range(32, 48);
        l.vx = rng_.range(-4, 4);
        l.phase = rng_.range(0, 6.28f);
        l.life = rng_.range(3, 6);
        l.color = rng_.chance(0.7f) ? P_LEAF_LIGHT : P_ORANGE;
        l.drawnTilt = false;
        l.rect = IRect{};
        leaves_.push_back(l);
    }
    needRedraw_ = true;
}

void Garden::update(float dt) {
    if (plants_.empty()) return;

    // Occasional wind gust sweeping across the whole garden.
    if (gustDir_ == 0) {
        if ((gustTimer_ -= dt) <= 0) {
            gustDir_ = rng_.chance(0.5f) ? 1.f : -1.f;
            gustX_ = gustDir_ > 0 ? -30.f : w_ + 30.f;
        }
    } else {
        gustX_ += gustDir_ * 110 * dt;
        for (Plant& p : plants_) {
            if (std::fabs(p.x - gustX_) >= 22 || p.kind == PlantKind::Mushroom) continue;
            float f = p.kind == PlantKind::Tree ? 1.5f : p.kind == PlantKind::Bush ? 2.5f : 5.f;
            kick(p, gustDir_ * f * dt);
            if (p.kind == PlantKind::Tree && rng_.uni() < dt * 2.5f) dropLeaves(1);
        }
        if (gustX_ < -40 || gustX_ > w_ + 40) { gustDir_ = 0; gustTimer_ = rng_.range(50, 140); }
    }

    bool any = false;
    for (Plant& p : plants_) {
        if (!p.active) { any = any || p.drawnActive; continue; }
        float k = p.kind == PlantKind::Tree ? 25.f : p.kind == PlantKind::Bush ? 90.f : 60.f;
        float c = p.kind == PlantKind::Tree ? 2.5f : 4.f;
        p.swayV += (-k * p.sway - c * p.swayV) * dt;
        p.sway += p.swayV * dt;
        float m = MaxSway(p.kind);
        if (std::fabs(p.sway) > m) { p.sway = std::copysign(m, p.sway); p.swayV *= -0.3f; }
        if (std::fabs(p.sway) < 0.004f && std::fabs(p.swayV) < 0.03f) { p.sway = p.swayV = 0; p.active = false; }
        any = true;
    }

    bool falling = false;
    for (FallingLeaf& l : leaves_) {
        if (l.y < ground_ - 1) {
            l.phase += dt * 3;
            l.x += (l.vx + std::sin(l.phase) * 8) * dt;
            l.y = std::min(float(ground_ - 1), l.y + 9 * dt);
            falling = true;
        } else {
            l.life -= dt;
        }
    }
    for (size_t i = 0; i < leaves_.size();) {
        if (leaves_[i].life <= 0) {
            pendingErase_.push_back(leaves_[i].rect);
            leaves_.erase(leaves_.begin() + i);
        } else {
            ++i;
        }
    }

    updateBugs(dt);
    bool bugsMoving = false;
    for (const Bug& b : bugs_) bugsMoving = bugsMoving || (b.mode != BugMode::Resting && b.mode != BugMode::Perched);

    // Leaves resting on the ground are static; only falling ones need repainting. Resting
    // bugs only flap now and then, so they need repainting checks but not a fast tick.
    fastAnim_ = any || falling || bugsMoving;
    needRedraw_ = fastAnim_ || !bugs_.empty() || !pendingErase_.empty();
}

bool Garden::nearestFlower(float x, float maxDist, float& outX) const {
    bool found = false;
    for (const Plant& p : plants_) {
        float d = std::fabs(p.x - x);
        if (p.kind == PlantKind::Flower && d < maxDist) { maxDist = d; outX = p.x; found = true; }
    }
    return found;
}

bool Garden::render(Sprite& cv, std::vector<IRect>& dirty, bool full) {
    auto leafRect = [](const FallingLeaf& l) {
        int x = int(std::floor(l.x)), y = int(std::floor(l.y));
        return IRect{ x - 1, y - 1, x + 3, y + 3 };
    };
    auto drawLeaf = [&](const FallingLeaf& l) {
        int x = int(std::floor(l.x)), y = int(std::floor(l.y));
        cv.set(x, y, l.color);
        cv.set(x + 1, y + (std::sin(l.phase) > 0 ? 1 : 0), l.color == P_ORANGE ? P_BARK : P_LEAF_DARK);
    };

    if (full) {
        cv.clear();
        for (Plant& p : plants_) {
            drawPlant(p);
            Blit(cv, tmp_, p.rect.x0, p.rect.y0, false);
            p.drawnActive = p.active;
        }
        for (FallingLeaf& l : leaves_) { l.rect = leafRect(l); l.drawnTilt = std::sin(l.phase) > 0; drawLeaf(l); }
        for (Bug& b : bugs_) {
            b.drawnFrame = bugFrame(b);
            drawBug(b, b.drawnFrame);
            b.rect = IRect{ int(std::lround(b.x)) - 4, int(std::lround(b.y)) - 5, int(std::lround(b.x)) + 5, int(std::lround(b.y)) + 4 };
            Blit(cv, tmp_, b.rect.x0, b.rect.y0, false);
        }
        pendingErase_.clear();
        dirty.push_back(IRect{ 0, 0, cv.w, cv.h });
        return true;
    }
    if (!needRedraw_) return false;

    std::vector<IRect> regions;
    regions.swap(pendingErase_);
    for (const Plant& p : plants_)
        if (p.active || p.drawnActive) regions.push_back(p.rect);
    for (FallingLeaf& l : leaves_) {
        IRect r = leafRect(l);
        bool tilt = std::sin(l.phase) > 0;
        if (r.x0 != l.rect.x0 || r.y0 != l.rect.y0 || l.rect.empty() || tilt != l.drawnTilt)
            regions.push_back(r.unite(l.rect));
        l.rect = r;
        l.drawnTilt = tilt;
    }
    for (Bug& b : bugs_) {
        int frame = bugFrame(b);
        IRect r{ int(std::lround(b.x)) - 4, int(std::lround(b.y)) - 5, int(std::lround(b.x)) + 5, int(std::lround(b.y)) + 4 };
        if (r.x0 != b.rect.x0 || r.y0 != b.rect.y0 || b.rect.empty() || frame != b.drawnFrame)
            regions.push_back(r.unite(b.rect));
        b.rect = r;
        b.drawnFrame = frame;
    }
    for (IRect& r : regions) r = r.clip(cv.w, cv.h);
    regions.erase(std::remove_if(regions.begin(), regions.end(), [](const IRect& r) { return r.empty(); }), regions.end());
    MergeRects(regions);

    for (const IRect& r : regions) ClearRect(cv, r);
    for (Plant& p : plants_) {
        bool drawn = false;
        for (const IRect& r : regions) {
            if (!Overlaps(p.rect, r)) continue;
            if (!drawn) { drawPlant(p); drawn = true; }
            BlitClip(cv, tmp_, p.rect.x0, p.rect.y0, r);
        }
        if (drawn) p.drawnActive = p.active;
    }
    // Everything is clipped to the repainted regions so static pixels elsewhere stay intact.
    auto inRegions = [&](int x, int y) {
        for (const IRect& r : regions)
            if (x >= r.x0 && x < r.x1 && y >= r.y0 && y < r.y1) return true;
        return false;
    };
    for (const FallingLeaf& l : leaves_) {
        int x = int(std::floor(l.x)), y = int(std::floor(l.y));
        if (inRegions(x, y)) cv.set(x, y, l.color);
        int y2 = y + (std::sin(l.phase) > 0 ? 1 : 0);
        if (inRegions(x + 1, y2)) cv.set(x + 1, y2, l.color == P_ORANGE ? P_BARK : P_LEAF_DARK);
    }
    for (const Bug& b : bugs_) {
        bool drawn = false;
        for (const IRect& r : regions) {
            if (!Overlaps(b.rect, r)) continue;
            if (!drawn) { drawBug(b, b.drawnFrame); drawn = true; }
            BlitClip(cv, tmp_, b.rect.x0, b.rect.y0, r);
        }
    }

    dirty.insert(dirty.end(), regions.begin(), regions.end());
    bool any = !bugs_.empty();
    for (const FallingLeaf& l : leaves_) any = any || l.y < ground_ - 1;
    for (const Plant& p : plants_) any = any || p.active || p.drawnActive;
    needRedraw_ = any;
    return !regions.empty();
}

// ---------------------------------------------------------------- bugs

bool Garden::flowerHead(int idx, float& hx, float& hy) const {
    if (idx < 0 || idx >= int(plants_.size()) || plants_[idx].kind != PlantKind::Flower) return false;
    const Plant& p = plants_[idx];
    // Mirrors the first random draws of the flower art in drawPlant().
    Rng r = Seeded(p.seed);
    int variant = int(r.next() % 6);
    float h = variant == 3 ? r.range(10, 15) : r.range(7, 14);
    float a0 = r.range(-0.15f, 0.15f);
    Size sz = SpriteSize(p.kind);
    hx = p.rect.x0 + sz.w / 2.f + std::sin(a0) * h;
    hy = p.rect.y0 + (sz.h - 1) - 0.4f - std::cos(a0) * h - 2.5f;
    return true;
}

void Garden::setCatPerch(bool valid, float x, float y) {
    perchValid_ = valid;
    perchX_ = x;
    perchY_ = y;
}

bool Garden::bugOnCat() const {
    for (const Bug& b : bugs_)
        if (b.mode == BugMode::Perched) return true;
    return false;
}

int Garden::nearestBug(float x, float maxDist, float maxHeight) const {
    int best = -1;
    for (const Bug& b : bugs_) {
        if (b.mode == BugMode::Perched || b.mode == BugMode::Leaving) continue;
        float d = std::fabs(b.x - x);
        if (d < maxDist && ground_ - b.y < maxHeight) { maxDist = d; best = b.id; }
    }
    return best;
}

const Bug* Garden::bug(int id) const {
    for (const Bug& b : bugs_)
        if (b.id == id) return &b;
    return nullptr;
}

void Garden::scareBugs(float x, float y, float radius) {
    for (Bug& b : bugs_) {
        if (b.mode == BugMode::Leaving || b.mode == BugMode::Fleeing) continue;
        float dx = b.x - x, dy = b.y - y;
        if (dx * dx + dy * dy > radius * radius) continue;
        float flee = b.kind == BugKind::Bee ? 80.f : 60.f;
        b.mode = BugMode::Fleeing;
        b.timer = rng_.range(0.8f, 1.5f);
        b.vx = (dx >= 0 ? 1 : -1) * flee * rng_.range(0.5f, 0.9f);
        b.vy = -flee * rng_.range(0.6f, 0.9f);
        b.flower = -1;
        fastAnim_ = needRedraw_ = true;
    }
}

void Garden::spawnBug() {
    if (flowers_.empty()) return;
    Bug b;
    b.id = ++nextBugId_;
    b.kind = rng_.chance(0.65f) ? BugKind::Butterfly : BugKind::Bee;
    bool left = rng_.chance(0.5f);
    b.x = left ? -6.f : w_ + 6.f;
    b.y = ground_ - rng_.range(25, 50);
    b.face = left ? 1 : -1;
    b.visits = 3 + int(rng_.next() % 4);
    b.phase = rng_.range(0, 10);
    static const uint8_t wings[] = { P_GOLD, P_WHITE, P_ORANGE, P_PURPLE, P_YARN, P_PINK };
    b.color = b.kind == BugKind::Bee ? P_GOLD : wings[rng_.next() % 6];
    pickBugTarget(b);
    bugs_.push_back(b);
}

void Garden::pickBugTarget(Bug& b) {
    if (--b.visits <= 0 || flowers_.empty()) {
        b.mode = BugMode::Leaving;
        b.flower = -1;
        b.tx = b.x < w_ / 2.f ? -14.f : w_ + 14.f;
        b.ty = ground_ - rng_.range(35, 55);
        return;
    }
    b.mode = BugMode::Flying;
    if (b.kind == BugKind::Butterfly && perchValid_ && std::fabs(perchX_ - b.x) < 350 && rng_.chance(0.5f)) {
        b.flower = kPerchTarget;
        return;
    }
    // Prefer a nearby flower so visits look like a stroll rather than a commute.
    int pick = flowers_[rng_.next() % flowers_.size()];
    for (int tries = 0; tries < 6; ++tries) {
        int f = flowers_[rng_.next() % flowers_.size()];
        if (f != b.flower && std::fabs(plants_[f].x - b.x) < 220) { pick = f; break; }
    }
    b.flower = pick;
    flowerHead(pick, b.tx, b.ty);
}

void Garden::updateBugs(float dt) {
    if (!(parts_ & GardenFlowers) || flowers_.empty()) {
        for (const Bug& b : bugs_) pendingErase_.push_back(b.rect);
        bugs_.clear();
        return;
    }
    const size_t maxBugs = size_t(std::clamp(1 + w_ / 500, 1, 3));
    if ((bugTimer_ -= dt) <= 0) {
        bugTimer_ = rng_.range(40, 120);
        if (bugs_.size() < maxBugs) spawnBug();
    }

    for (Bug& b : bugs_) {
        b.phase += dt;
        if (b.mode == BugMode::Resting) {
            const Plant& f = plants_[b.flower];
            if (f.active && std::fabs(f.swayV) > 1.5f) { scareBugs(b.x, b.y, 1); continue; } // flower knocked
            if ((b.timer -= dt) <= 0) pickBugTarget(b);
            continue;
        }
        if (b.mode == BugMode::Perched) {
            if (!perchValid_) { scareBugs(b.x, b.y, 1); continue; }
            b.x = perchX_;
            b.y = perchY_;
            if ((b.timer -= dt) <= 0) pickBugTarget(b);
            continue;
        }
        if (b.mode == BugMode::Fleeing) {
            b.vx *= std::exp(-1.5f * dt);
            b.vy *= std::exp(-1.5f * dt);
            if ((b.timer -= dt) <= 0) {
                if (rng_.chance(0.3f)) b.visits = 1;
                pickBugTarget(b);
            }
        } else {
            if (b.flower == kPerchTarget) {
                if (!perchValid_) { pickBugTarget(b); continue; }
                b.tx = perchX_;
                b.ty = perchY_;
            }
            const bool bee = b.kind == BugKind::Bee;
            float dx = b.tx - b.x, dy = b.ty - b.y;
            float d = std::sqrt(dx * dx + dy * dy);
            if (b.mode == BugMode::Flying && d < 1.5f) {
                b.x = b.tx; b.y = b.ty; b.vx = b.vy = 0;
                if (b.flower == kPerchTarget) { b.mode = BugMode::Perched; b.timer = rng_.range(5, 15); }
                else { b.mode = BugMode::Resting; b.timer = bee ? rng_.range(2, 5) : rng_.range(4, 12); }
                continue;
            }
            float speed = (bee ? 42.f : 24.f) * std::min(1.f, d / 12 + 0.25f);
            float wx = bee ? std::cos(b.phase * 13) * 10 : std::sin(b.phase * 3.1f + b.id * 2) * 8;
            float wy = bee ? std::sin(b.phase * 17 + b.id) * 10 : std::sin(b.phase * 7 + b.id) * 18;
            float k = std::min(1.f, dt * 4);
            b.vx += ((d > 0 ? dx / d * speed : 0) + wx * std::min(1.f, d / 6) - b.vx) * k;
            b.vy += ((d > 0 ? dy / d * speed : 0) + wy * std::min(1.f, d / 6) - b.vy) * k;
        }
        b.x += b.vx * dt;
        b.y = std::clamp(b.y + b.vy * dt, 6.f, ground_ - 3.f);
        if (std::fabs(b.vx) > 2) b.face = b.vx > 0 ? 1 : -1;
    }

    for (size_t i = 0; i < bugs_.size();) {
        const Bug& b = bugs_[i];
        bool gone = b.mode == BugMode::Leaving && (b.x < -10 || b.x > w_ + 10);
        if (gone) {
            pendingErase_.push_back(b.rect);
            bugs_.erase(bugs_.begin() + i);
        } else {
            ++i;
        }
    }
}

int Garden::bugFrame(const Bug& b) const {
    const bool still = b.mode == BugMode::Resting || b.mode == BugMode::Perched;
    // A bee's facing is part of its frame so turning around triggers a repaint.
    if (b.kind == BugKind::Bee) return int(b.phase * (still ? 4 : 20)) % 2 + (b.face < 0 ? 2 : 0);
    if (still) return (int(b.phase / 1.3f) % 2) ? 0 : 2; // slow open/close while resting
    static const int flap[] = { 0, 1, 2, 1 };
    return flap[int(b.phase * 12) % 4];
}

void Garden::drawBug(const Bug& b, int frame) {
    Sprite& s = tmp_;
    s.resize(9, 9);
    if (b.kind == BugKind::Butterfly) {
        switch (frame) {
        case 0: // wings open
            s.circle(2.4f, 3.4f, 1.6f, b.color); s.circle(6.6f, 3.4f, 1.6f, b.color);
            s.circle(2.9f, 5.7f, 1.1f, b.color); s.circle(6.1f, 5.7f, 1.1f, b.color);
            s.set(2, 3, P_SCENE_LINE); s.set(6, 3, P_SCENE_LINE);
            break;
        case 1: // half
            s.ellipse(3.0f, 3.8f, 1.0f, 2.0f, 0.3f, b.color); s.ellipse(6.0f, 3.8f, 1.0f, 2.0f, -0.3f, b.color);
            break;
        default: // folded up
            s.ellipse(4.5f, 2.6f, 1.0f, 2.0f, 0, b.color);
            break;
        }
        s.set(4, 3, P_SCENE_LINE); s.set(4, 4, P_SCENE_LINE); s.set(4, 5, P_SCENE_LINE);
        s.set(3, 1, P_SCENE_LINE); s.set(5, 1, P_SCENE_LINE);
    } else {
        const bool wingsDown = frame & 1;
        s.circle(wingsDown ? 3.9f : 3.6f, wingsDown ? 3.3f : 2.6f, 1.1f, P_WHITE);
        s.ellipse(4.3f, 5.0f, 2.0f, 1.4f, 0, P_GOLD);
        s.set(3, 4, P_SCENE_LINE); s.set(3, 5, P_SCENE_LINE);
        s.set(5, 4, P_SCENE_LINE); s.set(5, 5, P_SCENE_LINE);
        s.circle(6.7f, 4.7f, 0.9f, P_SCENE_LINE);
        if (frame & 2) {
            for (int y = 0; y < s.h; ++y)
                for (int x = 0; x < s.w / 2; ++x) {
                    uint8_t t = s.get(x, y);
                    s.set(x, y, s.get(s.w - 1 - x, y));
                    s.set(s.w - 1 - x, y, t);
                }
        }
    }
    s.outline(P_SCENE_LINE);
}

// ---------------------------------------------------------------- plant art
// Local frame: (ox, oy) is the base of the plant on the ground row; -y is up.

void Garden::drawPlant(const Plant& p) {
    Size sz = SpriteSize(p.kind);
    Sprite& s = tmp_;
    s.resize(sz.w, sz.h);
    Rng r = Seeded(p.seed);
    const float ox = sz.w / 2.f, oy = float(sz.h - 1), by = oy - 0.4f;
    const float sw = p.sway;

    switch (p.kind) {
    case PlantKind::Grass: {
        int n = 3 + int(r.next() % 4);
        for (int i = 0; i < n; ++i) {
            float bx = r.range(-4, 4), h = r.range(4, 10), a0 = r.range(-0.45f, 0.45f);
            uint8_t c = r.chance(0.5f) ? P_LEAF : P_LEAF_DARK;
            float x = ox + bx, y = by;
            for (int k = 1; k <= 3; ++k) {
                float a = a0 + sw * k / 3.f * 1.3f;
                float nx = x + std::sin(a) * h / 3, ny = y - std::cos(a) * h / 3;
                s.capsule(x, y, nx, ny, 0.55f, c);
                x = nx; y = ny;
            }
            if (r.chance(0.3f)) s.setf(x, y, P_LEAF_LIGHT);
        }
        break;
    }
    case PlantKind::Flower: {
        int variant = int(r.next() % 6);
        float h = variant == 3 ? r.range(10, 15) : r.range(7, 14), a0 = r.range(-0.15f, 0.15f);
        float a1 = a0 + sw * 0.5f, a2 = a0 + sw;
        float mx = ox + std::sin(a1) * h * 0.5f, my = by - std::cos(a1) * h * 0.5f;
        float tx = mx + std::sin(a2) * h * 0.5f, ty = my - std::cos(a2) * h * 0.5f;
        s.capsule(ox, by, mx, my, 0.55f, P_LEAF_DARK);
        s.capsule(mx, my, tx, ty, 0.55f, P_LEAF_DARK);
        float side = r.chance(0.5f) ? 1.f : -1.f;
        s.ellipse(mx + side * 1.8f, my + 1, 1.9f, 0.9f, side * 0.5f, P_LEAF);
        switch (variant) {
        case 0: // daisy
            for (int k = 0; k < 6; ++k) {
                float a = k * 1.047f + a2;
                s.circle(tx + std::cos(a) * 1.9f, ty + std::sin(a) * 1.9f, 1.15f, P_WHITE);
            }
            s.circle(tx, ty, 1.2f, P_GOLD);
            break;
        case 1: case 2: { // tulip
            uint8_t c = variant == 1 ? P_RED : P_PINK;
            s.ellipse(tx, ty - 1.2f, 1.9f, 2.4f, a2, c);
            s.tri(tx - 1.9f, ty - 2.3f, tx - 0.4f, ty - 2.3f, tx - 1.6f, ty - 4.4f, c);
            s.tri(tx + 0.4f, ty - 2.3f, tx + 1.9f, ty - 2.3f, tx + 1.6f, ty - 4.4f, c);
            break;
        }
        case 3: // lavender
            for (int j = 0; j < 5; ++j) {
                float d = j * 1.3f, wig = (j % 2 ? 0.6f : -0.6f);
                s.circle(tx - std::sin(a2) * d + std::cos(a2) * wig, ty + std::cos(a2) * d + std::sin(a2) * wig, 1.05f, P_PURPLE);
            }
            s.circle(tx + std::sin(a2), ty - std::cos(a2), 0.9f, P_PURPLE);
            break;
        case 4: // sunflower
            for (int k = 0; k < 7; ++k) {
                float a = k * 0.898f + a2;
                s.circle(tx + std::cos(a) * 2.1f, ty + std::sin(a) * 2.1f, 1.2f, P_GOLD);
            }
            s.circle(tx, ty, 1.4f, P_BARK);
            break;
        default: // poppy
            for (int k = 0; k < 4; ++k) {
                float a = k * 1.571f + 0.785f + a2;
                s.circle(tx + std::cos(a) * 1.5f, ty + std::sin(a) * 1.5f, 1.5f, P_RED);
            }
            s.circle(tx, ty, 0.8f, P_SCENE_LINE);
            break;
        }
        break;
    }
    case PlantKind::Fern: {
        int n = 4 + int(r.next() % 3);
        for (int i = 0; i < n; ++i) {
            float a = -1.1f + 2.2f * i / (n - 1) + r.range(-0.15f, 0.15f);
            float len = r.range(7, 11) * (1 - std::fabs(a) * 0.25f);
            float x = ox + r.range(-1, 1), y = by, ang = a;
            for (int k = 0; k < 5; ++k) {
                ang += (a >= 0 ? 1 : -1) * 0.22f + sw * 0.18f;
                float nx = x + std::sin(ang) * len / 5, ny = y - std::cos(ang) * len / 5;
                s.capsule(x, y, nx, ny, 0.6f, P_LEAF);
                if (k > 0 && k < 4) {
                    s.setf(nx + std::cos(ang) * 1.3f, ny + std::sin(ang) * 1.3f, P_LEAF_DARK);
                    s.setf(nx - std::cos(ang) * 1.3f, ny - std::sin(ang) * 1.3f, P_LEAF_DARK);
                }
                x = nx; y = ny;
            }
        }
        break;
    }
    case PlantKind::Bush: {
        struct Blob { float x, y, r; } b[6];
        int n = 4 + int(r.next() % 3);
        for (int i = 0; i < n; ++i) {
            b[i].r = r.range(3.8f, 5.8f);
            b[i].x = ox + r.range(-9, 9);
            b[i].y = by - b[i].r * r.range(0.7f, 1.4f);
            b[i].x += sw * 2.5f * (oy - b[i].y) / 10;
        }
        for (int i = 0; i < n; ++i) s.circle(b[i].x, b[i].y, b[i].r, P_LEAF_DARK);
        for (int i = 0; i < n; ++i) s.circle(b[i].x - 0.8f, b[i].y - 1.2f, b[i].r * 0.62f, P_LEAF);
        for (int i = 0; i < n; ++i) s.circle(b[i].x - 1.6f, b[i].y - 2.0f, b[i].r * 0.25f, P_LEAF_LIGHT);
        if (r.chance(0.45f)) {
            uint8_t berry = r.chance(0.5f) ? P_RED : P_PURPLE;
            for (int k = 0; k < 5; ++k) {
                const Blob& q = b[r.next() % n];
                s.setf(q.x + r.range(-q.r * 0.6f, q.r * 0.6f), q.y + r.range(-q.r * 0.6f, q.r * 0.5f), berry);
            }
        }
        break;
    }
    case PlantKind::Mushroom: {
        bool red = r.chance(0.6f);
        s.capsule(ox, by, ox, oy - 3.5f, 1.1f, P_WHITE);
        s.ellipse(ox, oy - 4.4f, 3.4f, 2.0f, 0, red ? P_RED : P_BARK);
        if (red) {
            s.setf(ox - 1.5f, oy - 5.2f, P_WHITE);
            s.setf(ox + 1.0f, oy - 5.6f, P_WHITE);
            s.setf(ox + 2.2f, oy - 4.4f, P_WHITE);
        }
        break;
    }
    case PlantKind::Tree: {
        const float sx = sw * 6;
        s.capsule(ox, by, ox + 0.4f, oy - 27, 2.6f, P_BARK);
        s.capsule(ox + 1.3f, oy - 1, ox + 1.5f, oy - 25, 0.8f, P_BARK_DARK);
        s.tri(ox - 6, by, ox - 1, by, ox - 1.2f, oy - 4.5f, P_BARK);
        s.tri(ox + 1, by, ox + 6, by, ox + 1.4f, oy - 4.5f, P_BARK);
        s.capsule(ox, oy - 18, ox - 8 + sx * 0.5f, oy - 27, 1.2f, P_BARK);
        s.capsule(ox + 0.3f, oy - 22, ox + 9 + sx * 0.5f, oy - 31, 1.2f, P_BARK);
        struct Blob { float x, y, r; } b[10];
        const float cx = ox + sx, cy = oy - 40;
        for (Blob& q : b) q = { cx + r.range(-17, 17), cy + r.range(-8, 7), r.range(6.5f, 10) };
        for (const Blob& q : b) s.circle(q.x, q.y, q.r, P_LEAF_DARK);
        for (const Blob& q : b) s.circle(q.x - 1.5f, q.y - 2, q.r * 0.72f, P_LEAF);
        for (const Blob& q : b) s.circle(q.x - 3, q.y - 3.5f, q.r * 0.3f, P_LEAF_LIGHT);
        if (p.seed & 2) {
            for (int k = 0; k < 6; ++k) {
                const Blob& q = b[r.next() % 10];
                s.circle(q.x + r.range(-q.r * 0.5f, q.r * 0.5f), q.y + r.range(-q.r * 0.3f, q.r * 0.5f), 1.1f, P_RED);
            }
        }
        break;
    }
    }
    // The bottom row is reserved for the outline so plants sit on the same line as the cat.
    for (int x = 0; x < s.w; ++x) s.set(x, s.h - 1, P_NONE);
    s.outline(P_SCENE_LINE);
}
