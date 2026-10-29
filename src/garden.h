#pragma once
#include "render.h"
#include <vector>

// Which parts of the garden to show. Grass covers all greenery (grass, ferns, bushes);
// Flowers covers the colorful plants (flowers, mushrooms).
enum GardenParts : unsigned { GardenGrass = 1, GardenFlowers = 2, GardenTree = 4, GardenAll = 7 };

enum class PlantKind : uint8_t { Tree, Bush, Fern, Mushroom, Flower, Grass };

struct Plant {
    PlantKind kind = PlantKind::Grass;
    uint8_t part = 0; // GardenParts bit this plant belongs to
    float x = 0;
    uint32_t seed = 1;
    float sway = 0, swayV = 0;
    bool active = false, drawnActive = false;
    IRect rect; // fixed sprite placement on the garden canvas
};

struct FallingLeaf {
    float x, y, vx, phase, life;
    uint8_t color;
    bool drawnTilt;
    IRect rect;
};

enum class BugKind : uint8_t { Butterfly, Bee };
enum class BugMode : uint8_t { Flying, Resting, Perched, Fleeing, Leaving };
constexpr int kPerchTarget = -2;

// Butterflies and bees that visit the flowers (and sometimes perch on the cat).
struct Bug {
    int id = 0;
    BugKind kind = BugKind::Butterfly;
    BugMode mode = BugMode::Flying;
    float x = 0, y = 0, vx = 0, vy = 0, tx = 0, ty = 0;
    int flower = -1;     // plant index being visited; kPerchTarget when heading for the cat
    int visits = 3;      // flowers left to visit before leaving
    float timer = 0, phase = 0;
    uint8_t color = P_GOLD;
    int face = 1;
    int drawnFrame = -1;
    IRect rect;
};

// Scenery along the taskbar. Mostly static: only plants that are swaying (brushed by the
// cat, a toy, or a wind gust) and falling leaves are redrawn, clipped to their own rects.
class Garden {
public:
    // The layout depends only on width and seed; parts just filter it, so toggling a part
    // never reshuffles the others.
    void generate(int width, int groundY, unsigned parts, uint32_t seed);
    unsigned parts() const { return parts_; }

    void push(float x, float halfWidth, float vx, float dt); // brushing past plants
    void impulse(float x, float radius, float strength);     // landings, bounces
    void update(float dt);

    // Draws into canvas (full = repaint everything). Appends changed regions to dirty.
    // Returns false if nothing needed repainting.
    bool render(Sprite& canvas, std::vector<IRect>& dirty, bool full);
    // True while something moves fast enough to need the full frame rate.
    bool animating() const { return fastAnim_; }

    bool hasTree() const { return treeIdx_ >= 0; }
    float treeX() const { return hasTree() ? plants_[treeIdx_].x : 0; }
    bool nearestFlower(float x, float maxDist, float& outX) const;
    const std::vector<Plant>& plants() const { return plants_; }

    // Bugs.
    void setCatPerch(bool valid, float x, float y);
    bool bugOnCat() const;
    // Nearest bug the cat could chase: within maxDist horizontally and maxHeight above ground.
    int nearestBug(float x, float maxDist, float maxHeight) const;
    const Bug* bug(int id) const;
    void scareBugs(float x, float y, float radius);
    const std::vector<Bug>& bugs() const { return bugs_; }

private:
    void kick(Plant& p, float dv);
    void drawPlant(const Plant& p);
    void drawBug(const Bug& b, int frame);
    void dropLeaves(int count);
    void updateBugs(float dt);
    void spawnBug();
    void pickBugTarget(Bug& b);
    bool flowerHead(int idx, float& x, float& y) const;
    int bugFrame(const Bug& b) const;

    std::vector<Plant> plants_;
    std::vector<FallingLeaf> leaves_;
    std::vector<Bug> bugs_;
    std::vector<int> flowers_; // indices of flower plants
    std::vector<IRect> pendingErase_;
    unsigned parts_ = 0;
    int w_ = 0, ground_ = 63;
    int treeIdx_ = -1;
    bool needRedraw_ = false, fastAnim_ = false;
    float gustTimer_ = 60, gustX_ = 0, gustDir_ = 0;
    float bugTimer_ = 20;
    int nextBugId_ = 0;
    bool perchValid_ = false;
    float perchX_ = 0, perchY_ = 0;
    Rng rng_;
    Sprite tmp_;
};
