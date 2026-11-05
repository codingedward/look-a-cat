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
    Crouch, Pounce, Hop, Startled, Fall, Land, Bat, Happy, Held, Sniff, Roll
};
enum class Goal { None, Hunt, Play, Bug };
enum class AfterWalk : uint8_t { None, Nap, Sniff };
enum class Eyes { Open, Closed, Happy, Wide };
// What a kitten is up to between moment-to-moment states.
enum class KMode : uint8_t { Follow, Wrestle, TailPounce, Toy, Bug, Nap, Explore };
// Mom's longer-running mood, lasting minutes: picks which moment-to-moment states make sense.
enum class Phase : uint8_t { Lounge, Stroll, Play, Nap };

struct Leg { float tx, ty, fx, fy; };
// All-float so poses can be blended component-wise.
struct Pose {
    float bx, by, brx, bry, bang;
    float hx, hy;
    Leg legs[4]; // near front, far front, near rear, far rear
    float hauX, hauY, hauR;
    float tailX, tailY, tailAng, tailCurl, tailSway, tailR;
    float legsVis, tailFront, mouth, tongue, earsBack;
    float roll; // whole-body rotation in radians about the body center (tumbling)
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
    float moveSpeed = 0; // ground speed that builds up and dies away (curSpeed is this frame's, 0 when not walking)
    bool moved = false;
    int drawFacing = 1;  // the way the sprite faces; lags facing while it turns round
    float turnT = 1;     // turn-round progress, 1 when not turning
    float energy = 85, boredom = 30;
    float targetX = 0, pounceTarget = 0;
    int toy = -1;
    float playTime = 0, playLimit = 15;
    int huntCount = 0;
    float lookX = 0, lookY = 0, lookTX = 0, lookTY = 0, lookTimer = 0;
    float blinkTimer = 3, blinkLeft = 0;
    float fxTimer = 0, startleCd = 0, huntCd = 3, grumpy = 0, disturb = 0, sleepMin = 0;
    float faceTimer = 0, faceDelay = 1; // mom turning to face her settled kittens
    Phase mood = Phase::Lounge; // mom's current phase
    float phaseTime = 0, phaseLen = 120;
    int strollDir = 1;
    bool sawMomNap = false, napOut = false; // kittens: decided whether to stay up while mom naps
    bool batHit = false, happyAfterWake = false;
    Pose pose{}, from{};
    float blendT = 1, blendDur = 0.12f;

    // Kittens only.
    bool kitten = false, lightCoat = false;
    KMode kmode = KMode::Follow;
    float playCd = 10, modeTime = 0, modeLimit = 10;
    // Personality so siblings don't move in lockstep.
    float speedMul = 1, gait = 1, wobble = 0, lagDist = 14, dashDist = 45, leash = 100;
    float rollAngle = 0, rollTurns = 1;
    int rollDir = 1;
    // Exploring: a run of waypoints, either leading or tagging along behind the sibling (lead >= 0).
    int lead = -1, waypoints = 0;
    float exploreX = 0;
    bool exploreSniff = false, exploreDone = false;

    // Last rendered sprite and where it went (for hit testing).
    Sprite sprite;
    int sprDX = 0, sprDY = 0;
    bool sprFlip = false;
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

    // Which cat is under (x, y): -1 none, 0 mom, 1.. kitten index + 1.
    int hitCat(int x, int y) const;
    int hitToy(int x, int y) const;
    void onCatClicked(int who = 0);
    void pokeToy(int i);
    void beginDragCat(int who = 0);
    void beginDragToy(int i);
    void endDrag();
    void addToy(ToyKind kind);
    void clearToys();
    bool hasToys() const { return !toys_.empty(); }
    void napNow();
    void wakeUp();
    bool sleeping() const;
    bool busy() const;
    Phase phase() const { return cat_.mood; }
    void setKittens(int count);
    int kittenCount() const { return int(kittens_.size()); }
    const Cat& cat() const { return cat_; }
    const std::vector<Cat>& kittens() const { return kittens_; }
    const std::vector<Toy>& toys() const { return toys_; }
    float groundY() const { return groundY_; }
    Garden& garden() { return garden_; }

    CatColor color = CatColor::Ginger;
    // Behavior pace multiplier: <1 rests longer and acts less often, >1 is livelier.
    float activity = 0.55f;

private:
    // Shared by mom and kittens.
    void setState(Cat& c, CatState s, float dur, float blend = -1); // blend < 0: pick one to suit the change
    bool moveToward(Cat& c, float tx, float speed, float dt);
    void coast(Cat& c, float dt);
    bool airborne(Cat& c, float dt);
    void kickToys(Cat& c);
    Pose targetPose(const Cat& c) const;
    Eyes eyes(const Cat& c) const;
    void meow(Cat& c, int word); // 0 "meow", 1 "mew", 2 "mrrr"
    float headX(const Cat& c) const;
    float headY(const Cat& c) const;
    void blendPose(Cat& c, float dt);
    void renderCat(Cat& c, Sprite& cv, std::vector<IRect>& rects);

    // Mom.
    void setState(CatState s, float dur, float blend = -1) { setState(cat_, s, dur, blend); }
    bool moveToward(float tx, float speed, float dt) { return moveToward(cat_, tx, speed, dt); }
    bool airborne(float dt) { return airborne(cat_, dt); }
    void meow(int word) { meow(cat_, word); }
    float headX() const { return headX(cat_); }
    float headY() const { return headY(cat_); }
    void updateCat(float dt);
    void updateToys(float dt);
    void updateParticles(float dt);
    void chooseNext();
    float restDur(float lo, float hi);
    // Long, relaxed durations: calmer activity settings stretch them out.
    float longDur(float lo, float hi);
    void startPhase(Phase p);
    Phase nextPhase();
    void beginNap();
    void walkToSniff(float flowerX);
    void startPlay();
    void endGoal();
    void startle();
    void land();
    void afterLand();

    // Kittens.
    void updateKitten(Cat& k, int idx, float dt);
    void kittenThink(Cat& k, int idx, float dt);
    void kittenDecide(Cat& k);
    void kittenPounce(Cat& k, float targetX, float vy);
    void kittenRoll(Cat& k, int dir, float vx, int turns);
    void pickWaypoint(Cat& k);
    void startExplore(Cat& k, int idx, bool withSibling);

    void spawn(PKind k, float x, float y, int facing = 0);
    float clampX(float x) const;

    int w_ = 640;
    float groundY_ = kStripH - 1;
    float taskbarH_ = 16;
    float time_ = 0;
    MouseInfo mouse_;
    Cat cat_;
    std::vector<Cat> kittens_;
    std::vector<Toy> toys_;
    std::vector<Particle> particles_;
    Garden garden_;
    Rng rng_;
    enum class Drag { None, Cat, Toy } drag_ = Drag::None;
    int dragToy_ = -1, dragCat_ = 0;

    Sprite tmp_;
};

// Renders a sitting cat into a 32x32 premultiplied BGRA buffer (for the tray icon).
void RenderCatIcon(CatColor color, uint32_t* out32x32);

// Dev aid: draws every pose side by side (plus toys) into a palette sprite.
void RenderPoseSheet(CatColor color, Sprite& out);
