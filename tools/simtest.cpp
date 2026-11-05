// Headless soak test: runs the simulation for hours of simulated time with scripted
// mouse input and checks invariants. Build/run: tools\build-simtest.ps1
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>
#include "../src/pet.h"

static const char* Name(CatState s) {
    static const char* n[] = { "Idle", "Sit", "Walk", "Run", "Chase", "Groom", "Yawn", "Sleep", "Wake", "Stretch",
                               "Crouch", "Pounce", "Hop", "Startled", "Fall", "Land", "Bat", "Happy", "Held", "Sniff", "Roll" };
    return n[int(s)];
}

int main(int argc, char** argv) {
    World w;
    const int width = 1280;
    w.reset(width, 24, 1234);
    w.setKittens(2);
    w.garden().generate(width, World::kStripH - 1, GardenAll, 7);
    w.activity = argc > 1 ? float(std::atof(argv[1])) : 0.55f;
    Sprite canvas, gardenCanvas, fullCanvas;
    canvas.resize(width, World::kStripH);
    gardenCanvas.resize(width, World::kStripH);
    fullCanvas.resize(width, World::kStripH);
    std::vector<IRect> rects;
    w.garden().render(gardenCanvas, rects, true);
    int gardenMismatches = 0, gardenFrames = 0;
    Rng rng;
    std::map<CatState, double> timeIn;
    std::map<CatState, int> entries;
    CatState prev = w.cat().state;
    int failures = 0, playFrames = 0, huntFrames = 0, maxStuck = 0, stuck = 0;
    CatState stuckState = CatState::Idle;
    float stuckAt = 0;
    float mx = -500, my = -500;
    const float dt = 1.0f / 33;
    const int steps = int(4 * 3600 / dt);

    for (int i = 0; i < steps; ++i) {
        float t = i * dt;
        int phase = int(t / 20) % 8; // change scripted behavior every 20s
        switch (phase) {
        case 0: case 1: mx = -500; my = -500; break;                                     // mouse elsewhere
        case 2: mx = w.cat().x + 90 * std::sin(t * 0.7f); my = World::kStripH + 5; break; // dangle over taskbar
        case 3: mx = w.cat().x + 8 * std::sin(t * 40); my = w.cat().y - 10; break;        // shake near cat
        default: if (int(t) % 7 == 0) { mx = rng.range(0, width); my = rng.range(-50, 90); } break;
        }
        w.feedMouse(true, mx, my, dt);

        if (i % 2000 == 100) w.addToy(rng.chance(0.5f) ? ToyKind::Yarn : ToyKind::Mouse);
        if (i % 9000 == 500) w.clearToys();
        if (i % 3000 == 700) w.onCatClicked();
        if (i % 5000 == 900) w.napNow();
        if (i % 4000 == 1500) { w.beginDragCat(); }
        if (i % 4000 == 1560) { mx += 50; my = 5; w.feedMouse(true, mx, my, dt); w.endDrag(); }
        if (i % 3500 == 2000 && w.hasToys()) w.beginDragToy(0);
        if (i % 3500 == 2030) { w.feedMouse(true, mx + 30, my - 20, dt); w.endDrag(); }
        if (i % 3000 == 1700) w.onCatClicked(1 + (i / 3000) % 2);
        if (i % 4000 == 2500) w.beginDragCat(1 + (i / 4000) % 2);
        if (i % 4000 == 2560) { mx -= 40; my = 10; w.feedMouse(true, mx, my, dt); w.endDrag(); }
        if (i % 20000 == 3000) w.setKittens((i / 20000) % 2 ? 2 : 1); // alternate between one and two kittens

        w.update(dt);
        const Cat& c = w.cat();
        bool ok = std::isfinite(c.x) && std::isfinite(c.y) && c.x >= 13.9f && c.x <= width - 13.9f &&
                  c.y <= w.groundY() + 0.01f && c.energy >= 0 && c.energy <= 100;
        for (const Cat& k : w.kittens())
            ok = ok && std::isfinite(k.x) && std::isfinite(k.y) && k.x >= 13.9f && k.x <= width - 13.9f &&
                 k.y <= w.groundY() + 0.01f && k.energy >= 0 && k.energy <= 100;
        for (const Toy& toy : w.toys())
            ok = ok && std::isfinite(toy.x) && std::isfinite(toy.y) && toy.y <= w.groundY() - toy.r + 0.01f;
        if (!ok && failures++ < 10) std::printf("invariant failed t=%.1f state=%s x=%.1f y=%.1f\n", t, Name(c.state), c.x, c.y);

        timeIn[c.state] += dt;
        if (c.state != prev) { entries[c.state]++; prev = c.state; stuck = 0; }
        else if (c.state != CatState::Sleep && ++stuck > maxStuck) { maxStuck = stuck; stuckState = c.state; stuckAt = t; }
        if (c.goal == Goal::Play) ++playFrames;
        if (c.goal == Goal::Hunt) ++huntFrames;

        if (i % 10 == 0) {
            canvas.clear();
            rects.clear();
            w.render(canvas, rects);
            w.hitCat(int(c.x), int(c.y) - 8);
        }

        // The garden redraws incrementally; it must always match a from-scratch render.
        rects.clear();
        w.garden().render(gardenCanvas, rects, false);
        if (i % 50 == 0 && w.garden().animating()) {
            Garden copy = w.garden();
            rects.clear();
            copy.render(fullCanvas, rects, true);
            ++gardenFrames;
            if (fullCanvas.px != gardenCanvas.px && gardenMismatches++ < 5) {
                std::printf("garden incremental render mismatch at t=%.1f\n", t);
                for (int y = 0; y < fullCanvas.h; ++y)
                    for (int x = 0; x < fullCanvas.w; ++x)
                        if (fullCanvas.get(x, y) != gardenCanvas.get(x, y)) {
                            std::printf("  first diff at (%d,%d): full=%d incremental=%d\n", x, y, fullCanvas.get(x, y), gardenCanvas.get(x, y));
                            for (const Bug& b : w.garden().bugs())
                                std::printf("  bug %d kind=%d mode=%d at (%.1f,%.1f) rect=(%d,%d,%d,%d) frame=%d\n", b.id, int(b.kind),
                                            int(b.mode), b.x, b.y, b.rect.x0, b.rect.y0, b.rect.x1, b.rect.y1, b.drawnFrame);
                            y = fullCanvas.h;
                            break;
                        }
            }
        }
    }
    std::printf("%-9s %8s %6s\n", "state", "seconds", "count");
    for (auto& [s, sec] : timeIn) std::printf("%-9s %8.0f %6d\n", Name(s), sec, entries[s]);
    std::printf("play %.0fs, hunt %.0fs, longest non-sleep state %.0fs (%s ending t=%.0f), failures %d\n",
                playFrames * dt, huntFrames * dt, maxStuck * dt, Name(stuckState), stuckAt, failures);
    std::printf("garden: %d animated frames compared, %d mismatches\n", gardenFrames, gardenMismatches);
    std::printf("activity %.2f\n", w.activity);
    int sniffs = 0, naps = 0, tree_naps = 0, bugChases = 0, perches = 0, zaps = 0, maxBugs = 0, meows = 0;
    int kModes[7] = {}, exploreLeads = 0, exploreTagAlongs = 0, cuddles = 0, kittenMaxStuck = 0, rolls = 0;
    double speedGap = 0, farthestWander = 0, jerkRate = 1; int trotFrames = 0, kittenAwakeFrames = 0, kittenFarFrames = 0, familyAwakeFrames = 0, huddledFrames = 0;
    int faceChecks = 0, faceOk = 0;
    int phaseCount[4] = {}; double phaseSeconds[4] = {}; int momSleeps = 0; double momSleepSeconds = 0;
    int kitStateChanges = 0; double kitAwakeSeconds = 0;
    std::map<CatState, int> kitEntries;
    float oneSidedTime = 0;
    {
        // Pace when left completely alone: no cursor, toys or clicks.
        World q;
        q.reset(width, 24, 99);
        q.setKittens(2);
        q.garden().generate(width, World::kStripH - 1, GardenAll, 11);
        q.activity = w.activity;
        q.feedMouse(false, 0, 0, dt);
        int changes = 0, awakeFrames = 0;
        CatState last = q.cat().state;
        Goal lastGoal = Goal::None;
        bool lastPerched = false;
        float lastMeow = 0;
        KMode lastMode[2] = { KMode::Follow, KMode::Follow };
        CatState lastKState[2] = { CatState::Sit, CatState::Sit };
        int kStuck[2] = {};
        // Smoothness: how often a cat's ground speed jumps sharply from one frame to the next.
        float prevX[3] = {}, prevV[3] = {};
        bool prevOk[3] = {};
        long smoothFrames = 0, jerks = 0;
        for (int i = 0; i < int(3 * 3600 / dt); ++i) {
            const Phase phaseBefore = q.phase();
            const bool momWasAsleep = q.cat().state == CatState::Sleep;
            q.update(dt);
            for (int j = 0; j < 3; ++j) {
                const Cat& cc = j == 0 ? q.cat() : q.kittens()[j - 1];
                bool okNow = cc.y >= q.groundY() - 0.5f;
                switch (cc.state) {
                case CatState::Crouch: case CatState::Pounce: case CatState::Hop: case CatState::Startled: case CatState::Fall:
                case CatState::Land: case CatState::Bat: case CatState::Held: case CatState::Roll: okNow = false; break;
                default: break;
                }
                const float v = std::fabs(cc.x - prevX[j]) / dt;
                if (okNow && prevOk[j]) {
                    ++smoothFrames;
                    if (std::fabs(v - prevV[j]) > 30) ++jerks;
                }
                prevX[j] = cc.x; prevV[j] = v; prevOk[j] = okNow;
            }
            phaseSeconds[int(q.phase())] += dt;
            if (q.phase() != phaseBefore || i == 0) phaseCount[int(q.phase())]++;
            if (q.cat().state == CatState::Sleep) { momSleepSeconds += dt; if (!momWasAsleep) ++momSleeps; }
            for (const Cat& kit : q.kittens()) if (kit.state != CatState::Sleep && kit.state != CatState::Yawn) kitAwakeSeconds += dt;
            if (i == int(3600 / dt)) q.addToy(ToyKind::Yarn); // an hour in, leave a toy lying around
            {
                const Cat& a = q.kittens()[0];
                const Cat& b = q.kittens()[1];
                if (a.kmode == KMode::Follow && b.kmode == KMode::Follow && a.curSpeed > 0 && b.curSpeed > 0) {
                    speedGap += std::fabs(a.curSpeed - b.curSpeed) / std::max(a.curSpeed, b.curSpeed);
                    ++trotFrames;
                }
            }
            {
                const Cat& a = q.kittens()[0];
                const Cat& b = q.kittens()[1];
                auto awake = [](const Cat& c) { return c.state != CatState::Sleep && c.state != CatState::Yawn; };
                if (awake(a) && awake(b) && !q.sleeping()) {
                    ++familyAwakeFrames;
                    if (std::fabs(a.x - q.cat().x) < 40 && std::fabs(b.x - q.cat().x) < 40) ++huddledFrames;
                }
            }
            {
                // Mom should face the kittens once they've all settled to one side of her.
                const Cat& m = q.cat();
                bool settled = m.goal == Goal::None &&
                               (m.state == CatState::Sit || m.state == CatState::Idle || m.state == CatState::Groom);
                int side = 0;
                for (const Cat& kit : q.kittens()) {
                    const bool resting = kit.state == CatState::Sit || kit.state == CatState::Idle || kit.state == CatState::Groom ||
                                         kit.state == CatState::Sleep || kit.state == CatState::Yawn;
                    const int sd = kit.x > m.x + 6 ? 1 : (kit.x < m.x - 6 ? -1 : 0);
                    if (!resting || sd == 0 || (side != 0 && sd != side)) { settled = false; break; }
                    side = sd;
                }
                if (settled) {
                    oneSidedTime += dt;
                    if (oneSidedTime > 2.5f) { ++faceChecks; if (m.facing == side) ++faceOk; }
                } else {
                    oneSidedTime = 0;
                }
            }
            for (int k = 0; k < 2; ++k) {
                const Cat& kit = q.kittens()[k];
                if (kit.kmode != lastMode[k]) {
                    kModes[int(kit.kmode)]++;
                    if (kit.kmode == KMode::Explore) ++(kit.lead >= 0 ? exploreTagAlongs : exploreLeads);
                    lastMode[k] = kit.kmode;
                }
                if (kit.state != CatState::Sleep && kit.state != CatState::Yawn) {
                    ++kittenAwakeFrames;
                    if (std::fabs(kit.x - q.cat().x) > 80) ++kittenFarFrames;
                }
                if (kit.kmode == KMode::Explore) farthestWander = std::max(farthestWander, double(std::fabs(kit.x - q.cat().x)));
                if (kit.state != lastKState[k]) {
                    ++kitStateChanges;
                    kitEntries[kit.state]++;
                    if (kit.state == CatState::Roll) ++rolls;
                    if (kit.state == CatState::Sleep && q.sleeping() && std::fabs(kit.x - q.cat().x) < 24) ++cuddles;
                    lastKState[k] = kit.state;
                    kStuck[k] = 0;
                } else if (kit.state != CatState::Sleep) {
                    kittenMaxStuck = std::max(kittenMaxStuck, ++kStuck[k]);
                }
            }
            if (q.cat().meowTimer > lastMeow + 0.01f) ++meows;
            lastMeow = q.cat().meowTimer;
            if (q.cat().goal == Goal::Bug && lastGoal != Goal::Bug) ++bugChases;
            lastGoal = q.cat().goal;
            bool perched = q.garden().bugOnCat();
            if (perched && !lastPerched) ++perches;
            lastPerched = perched;
            maxBugs = std::max(maxBugs, int(q.garden().bugs().size()));
            if (q.cat().state != last) {
                if (q.cat().state == CatState::Startled && last == CatState::Land) ++zaps;
                last = q.cat().state;
                ++changes;
                if (last == CatState::Sniff) ++sniffs;
                if (last == CatState::Sleep) {
                    ++naps;
                    if (std::fabs(q.cat().x - q.garden().treeX()) < 20) ++tree_naps;
                }
            }
            if (!q.sleeping()) ++awakeFrames;
        }
        std::printf("alone: %.1f state changes/min while awake, asleep %.0f%% of the time\n",
                    changes / (awakeFrames * dt / 60), 100.0 - 100.0 * awakeFrames / (3 * 3600 / dt));
        std::printf("alone: %d flower sniffs, %d naps (%d under the tree)\n", sniffs, naps, tree_naps);
        std::printf("alone: %d bug chases, %d bee zaps, %d butterfly perches on the cat, up to %d bugs at once\n",
                    bugChases, zaps, perches, maxBugs);
        std::printf("alone: %d meows in 3 hours\n", meows);
        std::printf("kittens: %d wrestles, %d tail pounces, %d toy plays, %d bug chases, %d naps curled up with mom; "
                    "longest awake state %.0fs\n", kModes[int(KMode::Wrestle)], kModes[int(KMode::TailPounce)],
                    kModes[int(KMode::Toy)], kModes[int(KMode::Bug)], cuddles, kittenMaxStuck * dt);
        std::printf("kittens: %d wanders alone, %d as a pair, up to %.0f px from mom; awake kittens are >80 px from mom %.0f%% of the time\n",
                    exploreLeads - exploreTagAlongs, exploreTagAlongs, farthestWander, kittenAwakeFrames ? 100.0 * kittenFarFrames / kittenAwakeFrames : 0.0);
        std::printf("kittens: all three huddled within 40 px %.0f%% of their awake time\n", familyAwakeFrames ? 100.0 * huddledFrames / familyAwakeFrames : 0.0);
        std::printf("mom: faced her settled kittens in %.1f%% of %.0f s checked\n", faceChecks ? 100.0 * faceOk / faceChecks : 0.0, faceChecks * dt);
        static const char* kPhaseNames[] = { "lounge", "stroll", "play", "nap" };
        std::printf("mom phases:");
        for (int p = 0; p < 4; ++p)
            std::printf(" %s %d x avg %.1f min;", kPhaseNames[p], phaseCount[p], phaseCount[p] ? phaseSeconds[p] / phaseCount[p] / 60 : 0.0);
        std::printf(" naps avg %.1f min\n", momSleeps ? momSleepSeconds / momSleeps / 60 : 0.0);
        std::printf("kittens: %.1f state changes/min while awake (entries:", kitAwakeSeconds > 0 ? kitStateChanges / (kitAwakeSeconds / 60) : 0.0);
        for (auto& [st, n] : kitEntries) std::printf(" %s %d", Name(st), n);
        std::printf(")\n");
        std::printf("kittens: %d rolls; while both trot after mom their speeds differ by %.0f%% on average\n", rolls,
                    trotFrames ? 100 * speedGap / trotFrames : 0.0);
        jerkRate = smoothFrames ? double(jerks) / smoothFrames : 1.0;
        std::printf("smoothness: %ld sudden speed changes (>30 px/s in one frame) in %ld grounded frames (%.3f%%)\n",
                    jerks, smoothFrames, 100 * jerkRate);
    }
    bool pass = failures == 0 && timeIn[CatState::Sleep] > 0 && playFrames > 0 && huntFrames > 0 && maxStuck * dt < 240 &&
                gardenFrames > 0 && gardenMismatches == 0 && sniffs > 0 && tree_naps > 0 && bugChases > 0 && perches > 0 &&
                meows > 0 && kModes[int(KMode::Wrestle)] > 0 && kModes[int(KMode::TailPounce)] > 0 &&
                kModes[int(KMode::Toy)] > 0 && cuddles > 0 && kittenMaxStuck * dt < 240 && rolls > 0 && trotFrames > 0 && speedGap / trotFrames > 0.05 &&
                exploreLeads - exploreTagAlongs > 0 && exploreTagAlongs > 0 && farthestWander > 100 &&
                // Kittens should roam rather than stay glued to mom.
                familyAwakeFrames > 0 && huddledFrames < 0.25 * familyAwakeFrames && kittenFarFrames > 0.2 * kittenAwakeFrames &&
                faceChecks > 0 && faceOk > 0.95 * faceChecks &&
                // Movement should speed up, slow down and turn smoothly rather than start and stop dead.
                jerkRate < 0.0003;
    {
        // Turning garden parts off must only remove plants, never move the remaining ones.
        Garden all, grass, noFlowers;
        all.generate(width, World::kStripH - 1, GardenAll, 42);
        grass.generate(width, World::kStripH - 1, GardenGrass, 42);
        noFlowers.generate(width, World::kStripH - 1, GardenGrass | GardenTree, 42);
        auto same = [&](const Garden& g, unsigned parts) {
            std::vector<const Plant*> want;
            for (const Plant& p : all.plants()) if (p.part & parts) want.push_back(&p);
            if (want.size() != g.plants().size()) return false;
            for (size_t i = 0; i < want.size(); ++i)
                if (want[i]->x != g.plants()[i].x || want[i]->seed != g.plants()[i].seed) return false;
            return true;
        };
        float fx;
        bool partsOk = same(grass, GardenGrass) && same(noFlowers, GardenGrass | GardenTree) &&
                       !grass.hasTree() && !grass.nearestFlower(0, 1e9f, fx) &&
                       noFlowers.hasTree() && !noFlowers.nearestFlower(0, 1e9f, fx) && all.nearestFlower(0, 1e9f, fx);
        std::printf("garden parts filtering: %s (all %zu, grass %zu, grass+tree %zu)\n", partsOk ? "ok" : "BROKEN",
                    all.plants().size(), grass.plants().size(), noFlowers.plants().size());
        pass = pass && partsOk;
    }
    std::printf(pass ? "PASS\n" : "FAIL\n");
    return pass ? 0 : 1;
}
