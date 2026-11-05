# LookACat 🐈

A tiny pixel-art cat that lives on top of your Windows taskbar. It wanders, sits, grooms,
runs zoomies, naps, plays with toys, and hunts your mouse cursor.

Native C++/Win32. Single small `.exe` with no dependencies and no image assets: the cat is
drawn in code from simple shapes, so every pose can be animated smoothly.

## Build & run

Requires Visual Studio 2022 with the C++ desktop workload.

```powershell
.\build.ps1            # -> bin\LookACat.exe  (add -Debug for a debug build, -Perf to log frame costs to %TEMP%\lookacat-perf.txt)
.\bin\LookACat.exe
```

Or with CMake: `cmake -B build && cmake --build build --config Release`.

## Playing with the cat

| Action | What happens |
| --- | --- |
| Move the cursor near the taskbar | The cat watches it. Sometimes it stalks, wiggles, and pounces on it |
| Flick the cursor fast across the cat | It gets startled, jumps, and may run off |
| Shake the cursor over a sleeping cat | It wakes up grumpy |
| Click the cat | Purrs with hearts. Wakes it if it's asleep |
| Drag the cat | Picks it up by the scruff. Let go and it drops (or gets thrown) |
| Click / drag a toy | Bounces it / throws it with the cursor's velocity |
| Right-click the cat or the tray icon | Menu: toss toys, put toys away, nap/wake, activity, kittens, garden, color, size, start with Windows, exit |

**Garden** has three checkboxes: *Grass* (grass, ferns, bushes), *Flowers* (daisies, tulips, poppies,
lavender, sunflowers, mushrooms) and *Tree* (an apple tree near one end of the taskbar). Toggling one
never rearranges the others. Plants rustle when the cat or a toy moves through
them, gusts of wind occasionally sweep across, and the tree drops leaves when bumped. The cat likes to sniff
flowers and nap under the tree. With *Flowers* on, butterflies and bees drop by every minute or two to visit
flowers. The cat stalks and leaps at them (they always get away, and bees occasionally zap its nose), and
butterflies sometimes land on a sitting or sleeping cat's head. *Replant* picks a new random layout. The garden is drawn in its own fully
click-through window, so it never blocks clicks to whatever is behind it.

The cat's day runs in long **moods** rather than moment-to-moment whims. It **lounges** (sits, grooms, loafs,
dozes; about 2–5 min), goes for a **stroll** along the taskbar sniffing flowers (1–3 min), **plays** with toys, bugs
and the cursor until it tires (about 1–2 min), and **naps** for a long while (about 3–8 min). Once its energy runs low
it always heads for a nap; after waking it usually lounges for a bit first. Clicking a sleeping cat wakes it into a lounge,
and tossing a toy starts a play session. Changes are eased in too: she washes to cool down after playing
and stretches or looks around before setting off, picks up speed and slows to a stop rather than starting and
stopping dead, slows and turns round instead of flipping on the spot, and wakes up slowly (sitting up for a yawn, then a long stretch).

**Activity** scales all of this. Measured with the cat left alone over three hours:
Calm (the default) ≈ 4 state changes/min, asleep about a third of the time; Lazy is slower still, and Normal and Playful
shorten the moods and pick play more often. It also sets how often the cat hunts the cursor or chases bugs.

The cat has **energy** and **boredom**. Activity drains energy; when it runs low the cat yawns
and curls up to sleep until it's rested. Boredom builds up while idle and makes it go play
with any toys lying around. Every few minutes it also says something: its mouth opens and a little
"meow", "mew" or "mrrr" speech bubble floats up (no sound). It sometimes trills when petted and mews when dropped.

**Kittens** (None / One / Two, default two) are smaller copies with bigger heads: one in mom's coat,
one a shade lighter, each with its own pace and stride. They trail behind mom and scamper (and skip) to catch up, wrestle and tumble over each other, pounce on
mom's tail while she sits, join in with toys and butterflies, and curl up against her when she naps.
They love to roam: often one wanders off on its own (or both go together, one leading), ambling from spot
to spot, sniffing flowers, lingering or catnapping at the last stop, before trotting back. While mom sits
still they keep a loose leash and hang about nearby rather than huddling right next to her.
Their sessions are long too: a wrestle or toy game lasts about half a minute to a minute and a half, with
breathers between pounces, then a cooldown; wanders last a few minutes; and a rested kitten will sometimes
slip away to explore while mom naps. You can pet and carry them just like mom. How often they play follows the Activity setting.

Color, size, activity, and garden settings are saved under `HKCU\Software\LookACat`. "Start with Windows" adds a value to
`HKCU\...\CurrentVersion\Run`.

## How it stays lightweight

- **Layered window strip** sits on the top edge of the taskbar (found via `ABM_GETTASKBARPOS`).
  It's per-pixel alpha, so clicks fall through everywhere except the cat and its toys. It's
  `WS_EX_NOACTIVATE`, so it never steals focus. It lives at **desktop level**: just above the wallpaper
  and desktop icons and below every normal window, so open windows (and shell popups) always cover it.
  Any attempt to raise it is redirected back down, and it re-seats itself if Explorer rebuilds the desktop.
- **Low-res palette canvas**: the scene is drawn at "pixel-art resolution" (one byte per pixel)
  and only **dirty, changed** rectangles are upscaled into the DIB and pushed with
  `UpdateLayeredWindowIndirect(prcDirty)`.
- **Adaptive tick**: ~33 fps while active, ~11 fps while sleeping, 1 Hz while a fullscreen app or
  presentation is running (the cat hides then).
- **Mouse reactions** come from polling `GetCursorPos` once per frame. No global hooks.
- Measured on a 4K display with two kittens and the full garden: about 0.5–2% of one CPU core while
  things are moving (less when everyone's napping), ~8 MB private memory.
- Per-monitor DPI aware. Re-lays itself out on display, DPI, or taskbar changes and on Explorer restarts.

## Code layout

| File | Contents |
| --- | --- |
| `src/main.cpp` | Win32 host: window, taskbar placement, dirty-rect presentation, input, tray menu, settings |
| `src/pet.h/.cpp` | Simulation: cat and kitten state machines & needs, parametric poses (blended between states, scaled for kittens), toys physics, particles |
| `src/garden.h/.cpp` | Scenery: seeded plant layout and art, spring-based swaying, wind gusts, falling leaves, incremental clipped redraw |
| `src/render.h/.cpp` | Palette sprite rasterizer (circles, rotated ellipses, capsules, triangles, outlines) and color schemes |
| `tools/posesheet.cpp` | Dev aid: renders every pose plus a garden preview to a BMP (`tools\build-sheet.ps1`) |
| `tools/simtest.cpp` | Headless soak test of the behavior AI and garden (incremental vs. full redraw) with invariant checks (`tools\build-simtest.ps1`) |

Adding a behavior usually means: add a `CatState`, write a `PoseXxx()` function, and hook it into
`World::updateCat` / `targetPose` / `eyes`.
