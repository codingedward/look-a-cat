#pragma once
#include "render.h"
#include "garden.h"
#include <vector>

enum class ToyKind { Yarn, Mouse };
struct Toy {
    ToyKind kind = ToyKind::Yarn;
    float x = 0, y = 0, vx = 0, vy = 0, angle = 0, r = 4;
    int face = 1;
    bool held = false;
};

enum class PKind { Heart, Z, Exclaim, Dust, Word };
struct Particle { PKind kind; float x, y, vx, vy, life, maxLife; uint8_t word = 0; };

enum class CatState {
    Idle, Sit, Walk, Run, Chase, Groom, Yawn, Sleep, Wake, Stretch,
    Crouch, Pounce, Hop, Startled, Fall, Land, Bat, Happy, Held, Sniff
};
enum class Goal { None, Hunt, Play, Bug };
enum class AfterWalk : uint8_t { None, Nap, Sniff };
enum class Eyes { Open, Closed, Happy, Wide };

struct Leg { float tx, ty, fx, fy; };
// All-float so poses can be blended component-wise.
struct Pose {
    float bx, by, brx, bry, bang;
    float hx, hy;
    Leg legs[4]; // near front, far front, near rear, far rear
    float hauX, hauY, hauR;
    float tailX, tailY, tailAng, tailCurl, tailSway, tailR;
    float legsVis, tailFront, mouth, tongue, earsBack;
};

struct Cat {
    float x = 100, y = 0, vx = 0, vy = 0;
    int facing = 1;
    CatState state = CatState::Idle, landedFrom = CatState::Idle;
    Goal goal = Goal::None;
    AfterWalk afterWalk = AfterWalk::None;
    float sniffX = 0;
    int bugId = -1;
    bool stung = false;
    float meowTimer = 0, meowCd = 20;
    float st = 0, dur = 2;
    float phase = 0, curSpeed = 0;
    float energy = 85, boredom = 30;
    float targetX = 0, pounceTarget = 0;
    int toy = -1;
    float playTime = 0, playLimit = 15;
    int huntCount = 0;
    float lookX = 0, lookY = 0, lookTX = 0, lookTY = 0, lookTimer = 0;
    float blinkTimer = 3, blinkLeft = 0;
    float fxTimer = 0, startleCd = 0, huntCd = 3, grumpy = 0, disturb = 0, sleepMin = 0;
    bool batHit = false, happyAfterWake = false;
    Pose pose{}, from{};
    float blendT = 1, blendDur = 0.12f;
};

struct MouseInfo { bool valid = false; float x = -1000, y = -1000, vx = 0, vy = 0, speed = 0, stillTime = 0; };

class World {
public:
    static constexpr int kStripH = 64; // logical pixels of headroom above the taskbar

    void reset(int width, float taskbarH, uint32_t seed);
    void resize(int width, float taskbarH);
    void feedMouse(bool valid, float x, float y, float dt);
    void update(float dt);
    void render(Sprite& canvas, std::vector<IRect>& rects);

    bool hitCat(int x, int y) const;
    int hitToy(int x, int y) const;
    void onCatClicked();
    void pokeToy(int i);
    void beginDragCat();
    void beginDragToy(int i);
    void endDrag();
    void addToy(ToyKind kind);
    void clearToys();
    bool hasToys() const { return !toys_.empty(); }
    void napNow();
    void wakeUp();
    bool sleeping() const;
    bool busy() const;
    const Cat& cat() const { return cat_; }
    const std::vector<Toy>& toys() const { return toys_; }
    float groundY() const { return groundY_; }
    Garden& garden() { return garden_; }

    CatColor color = CatColor::Ginger;
    // Behavior pace multiplier: <1 rests longer and acts less often, >1 is livelier.
    float activity = 0.55f;

private:
    void setState(CatState s, float dur, float blend = 0.12f);
    void updateCat(float dt);
    void updateToys(float dt);
    void updateParticles(float dt);
    void chooseNext();
    float restDur(float lo, float hi);
    void startPlay();
    void endGoal();
    void startle();
    void land();
    void afterLand();
    bool moveToward(float tx, float speed, float dt);
    bool airborne(float dt);
    void kickToys();
    Pose targetPose() const;
    Eyes eyes() const;
    void spawn(PKind k, float x, float y);
    void meow(int word); // 0 "meow", 1 "mew", 2 "mrrr"
    float headX() const;
    float headY() const;
    float clampX(float x) const;

    int w_ = 640;
    float groundY_ = kStripH - 1;
    float taskbarH_ = 16;
    float time_ = 0;
    MouseInfo mouse_;
    Cat cat_;
    std::vector<Toy> toys_;
    std::vector<Particle> particles_;
    Garden garden_;
    Rng rng_;
    enum class Drag { None, Cat, Toy } drag_ = Drag::None;
    int dragToy_ = -1;

    Sprite catSprite_, tmp_;
    int catDX_ = 0, catDY_ = 0;
    bool catFlip_ = false;
};

// Renders a sitting cat into a 32x32 premultiplied BGRA buffer (for the tray icon).
void RenderCatIcon(CatColor color, uint32_t* out32x32);

// Dev aid: draws every pose side by side (plus toys) into a palette sprite.
void RenderPoseSheet(CatColor color, Sprite& out);
