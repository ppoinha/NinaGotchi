# NinaGotchi graphics architecture

This document describes the sprite renderer added on top of the original
NinaGotchi gameplay.  Gameplay, audio and mood logic stay in `src/main.cpp`;
everything visual lives behind the small interfaces in `src/graphics/`.

## Hardware assumptions

| Item        | Value                                              |
| ----------- | -------------------------------------------------- |
| Board       | ESP32-2432S028R "Cheap Yellow Display"             |
| Panel       | 240x320 ILI9341, used rotated to 320x240           |
| Touch       | XPT2046 on a separate SPI bus                      |
| PSRAM       | **assumed absent**                                 |
| Display bus | HSPI, up to 55 MHz (`-DUSE_HSPI_PORT=1`)           |
| Touch bus   | VSPI                                               |

The display is driven by `TFT_eSPI`; touch by `XPT2046_Touchscreen`.  Sprites and
the animated playfield are rendered by `TFT_eSprite` instances and pushed once
per frame.

## Why strips instead of one framebuffer

The playfield is 259x240 pixels (everything right of the 60 px sidebar).  One
16-bit framebuffer would be:

```
259 * 240 * 2 = 124,320 bytes
```

That is larger than the ESP32's typical largest contiguous heap block
(~110 KB), so a single allocation is unreliable.  The renderer therefore splits
the playfield into N stacked strips of `259 x (240 / N)`.

```
N = 2:  259 * 120 * 2 = 62,160 bytes each  -> 124,320 bytes total
N = 4:  259 *  60 * 2 = 31,080 bytes each  -> 124,320 bytes total
```

`PetRenderer::begin()` tries N = 2 first and increases N (3, 4, ... up to 8)
until every strip allocates.  Total buffer memory is always 124,320 bytes, but
smaller blocks survive a fragmented heap.  On a real CYD, two 62 KB strips
failed even with 244 KB free because no second >=62 KB block remained; the
ladder picked four 31 KB strips instead.

Each strip is drawn independently and pushed atomically.  Seams can fall across
the pet, but every strip is updated from the same scene graph each frame, so
there is no visible tear.

The decoded pet frame is cached separately as 8-bit palette indices:

```
176 * 216 * 1 = 38,016 bytes   + 256 * 2 palette bytes
```

An RGB565 cache would be 76 KB, which does **not** fit alongside the strips.  The
source sprites are 8-bit indexed PNGs, so keeping the index byte per pixel is
lossless.

Budget at runtime (no PSRAM):

| Allocation                     | Bytes   |
| ------------------------------ | ------- |
| Playfield strips (total)      | 124,320 |
| Decoded expression cache      |  38,528 |
| PNG file buffer               |       0 |
| Heap needed by the rest of the app | remainder |

PNG data is **streamed** from LittleFS through PNGdec's file callbacks, so
decoding needs no file buffer at all.  This matters on real hardware: once the
strips and the 38 KB cache are in place, a 16 KB `malloc` can still fail, and
that exact failure left the pet invisible.

`PetRenderer::begin()` logs `heap8`, `max8`, strip/cache/asset status at boot,
and `loop()` logs frame time and heap every 30 s.  `heap8`/`max8` use
`MALLOC_CAP_8BIT`, i.e. memory `malloc` can actually use.  (Arduino's
`ESP.getFreeHeap()` / `getMaxAllocHeap()` use `MALLOC_CAP_INTERNAL`, which counts
IRAM; IRAM is not byte-addressable for `malloc`, so those values overstate usable
heap by tens of KB.)  If an allocation fails the renderer degrades instead of
crashing:

1. cache unavailable -> a procedural fallback pet is drawn;
2. strips unavailable -> background and pet are drawn straight to the panel;
3. sprites missing -> the fallback pet is drawn and the serial log explains how
   to build and upload `data/`.

## Sprite pipeline

Source art is `assets/moods/sticker_01.png` ... `sticker_16.png` (219x270 RGB on
flat white).  `tools/prep_pet_sprites.py` converts them:

1. flood-fill the paper-white background from the image border (keeps interior
   eye highlights and the pale belly);
2. remove enclosed paper-white islands in the lower quarter (the gap between the
   legs that the feet seal off);
3. crop to the art, scale to fit `176x216` with a 2 px bottom margin, centre;
4. harden the alpha after downscaling, then paste onto a magenta canvas;
5. save as an adaptive-palette PNG (128 colours, no dithering - dithering would
   scatter the magenta key).

`blink.png` is the sleepy pose with only the largest connected blob kept, so the
closed-eye frame has no detached "Zzz" glyphs.

```
python tools/prep_pet_sprites.py     # rebuild data/pet/*.png
pio run -e esp32dev -t uploadfs      # flash LittleFS
```

Files are ~15-16 KB each, 266 KB total, comfortably inside the 1.4 MB LittleFS
partition created by `board_build.filesystem = littlefs`.

The output names are the `PetExpression` values in
`src/graphics/PetExpressions.h`.  Adding a pose means adding a `POSES` entry in
the tool and a matching enumerator/name in the header.

## Decode and compositing

`PetRenderer::drawPet()` only decodes when the requested expression differs from
the cached one:

```
LittleFS.open("/pet/<name>.png")
  -> png.open(path, pngOpen, pngClose, pngRead, pngSeek, pngDraw)
  -> png.decode(nullptr, 0)
  -> png.close()
```

`pngDraw()` verifies the frame is 8-bit indexed and copies `pDraw->pPixels`
(palette indices) straight into the cache.  On the first row it converts the
PNG's RGB triplets into a 256-entry RGB565 lookup table.  The blitter then does:

```cpp
const uint16_t p = palette[index];
if (p == key) continue;
row[x] = (p << 8) | (p >> 8);
```

The byte swap is needed because `TFT_eSprite` stores pixels byte-swapped while
the palette table is native RGB565.  Pixels equal to the magenta key (`0xF81F`,
looked up from the decoded frame's corner) are skipped.  This hand compositing
avoids the unreliable `TFT_eSprite` transparent `pushSprite` overload.

If the strips are unavailable the renderer expands the indexed cache one row at
a time and pushes it directly to the panel (slower, but only a fallback).

The contact shadow (three blended ellipses) is painted into the lower strip
before the pet, using the current scene's ground colour, so the character reads
as standing on the ground rather than floating.

## Scenes

`src/graphics/Background.cpp` contains the 24 original scenes, ported to
playfield-local coordinates.  `scene::draw()` receives an `ox`/`oy` translation
and draws only the rows owned by the target strip, which is why the same scene
function can paint either strip or the panel fallback.

Improvements over the original procedural version:

- one blended scanline per row instead of 3 px colour bands (no posterisation);
- sun/moon glows and shaded clouds;
- smoother hills, trees, rain/snow/star particles;
- each layer keeps its own drift rate for parallax.

## Animation

`AnimationManager` is deliberately independent of gameplay:

- `motion(now, kind)` returns a small `dx/dy` for idle breathing, sleeping,
  happy bounce, shaking and chewing;
- `expression(now, base, allowBlink)` returns `Blink` for ~120 ms at random
  4.5-8 s intervals, unless a one-shot reaction owns the face.

`src/main.cpp` decides the base expression from gameplay state:

| State            | Expression          | Motion  |
| ---------------- | ------------------- | ------- |
| Idle mood        | `moodExpression()`  | Idle    |
| Sleeping         | `Sleepy`            | Sleep   |
| Petting          | `Love`              | Happy   |
| Feeding          | `Excited`/`Kiss`/`Happy` | Eat |
| Shaken           | `Dizzy`             | Shake   |
| Hungry           | `Sad`               | Idle    |
| Learning mode    | `Thinking`          | Idle    |

The 20-slot mood table intentionally maps the first five slots to the old face
renderer's special cases (happy / serious / sad / surprised / glitchy) because the
mood-3 sound cue (`onorain.mp3`) is part of the original personality.

## Arcade mini-games

The fifth sidebar button (little car icon, labelled `GAMES`) opens an arcade
menu with eight cards in two columns.  The shell (`src/Arcade.cpp`) and all
eight games use the same `PetRenderer` interface as the pet; there is no second
renderer.  Cards are 120x42 with a 24 px icon, a size-2 title and a size-1
subtitle showing the persistent high score (or a short tagline before the first
play).  The small **HI** pill at the top-left of the menu opens a `HI SCORES`
table listing all eight bests; tapping anywhere returns to the cards.

High scores are owned by `src/HighScores.cpp`, not by the individual games.
`begin()` loads the values from the `Preferences` NVS namespace once, and every
draw reads the RAM cache, so rendering never touches flash.  `submit()` updates
the cache and marks the game dirty; `flush()` writes the dirty keys, and
`tick(now)` flushes after four seconds without another submission.  Game-over
paths also flush immediately, and the MENU pill flushes on the way back to the
cards.  Match Three is endless, so its score is persisted by `tick()` and the
MENU flush.  The default partition table has room for the NVS keys.

- `clearScene()` fills the existing strips (or the panel in direct mode), so a
  game frame never allocates a framebuffer.
- Every game draws its own background and HUD with `fillRect`, `fillTriangle`,
  `fillEllipse`, `fillSmoothCircle` and `fillRoundRect`.
- The shared **MENU** pill at the top-right returns to the cards.  The sidebar
  `GAMES` tile returns all the way to the pet (or Learning Mode).
- Input is a small `arcade::Input` struct with playfield coordinates, a held
  flag, and fresh press/release edges.  `src/main.cpp` polls touch every pass,
  so taps shorter than one 50 ms frame are still delivered.

### Race

`src/RaceGame.cpp` is an OutRun-style checkpoint racer.  Sky, hills, curved
road, rumble strips, centre line, roadside trees and traffic are vector-drawn.
Cars are rear views (body, cabin, rear window, tail lights, plate, player rear
wing) scaled by a simple perspective factor, so they cost no sprite memory and
stay crisp at every distance.

- The road bends through random left/right corners.  The road centre shifts
  with screen depth and the same curvature pushes the car toward the outside,
  so the player has to steer into the turn.
- A 36-second countdown starts each run.  Every 1200 m checkpoint adds 22 s;
  if the clock reaches zero before the next checkpoint, the run ends.  Time
  and checkpoint progress are on the HUD.
- Traffic collisions scrub half the car's speed and puff smoke from the tyres,
  but no longer end the run.  Leaving the asphalt also bleeds speed.
- The score is distance travelled in metres, so the arcade menu's `HI` value
  is the furthest run.  A fresh tap after time-up retries.

### Breakout

`src/BreakoutGame.cpp` is a 7-column brick breaker.

- The paddle steers with the same left/right touch zones as the racer and the
  shooter, sliding at 235 px/s.  The bounce angle depends on where the ball
  lands, so the player can aim.
- The ball moves in small substeps (at most 8 ms each) to prevent tunnelling
  through 9 px bricks at the highest speed.
- Level 1 starts with three full rows.  Later levels add rows, holes, a pyramid
  pattern, then shifting gaps, while ball speed rises from 170 to 260 px/s.
- Clearing a wall awards a bonus and advances automatically after a short
  overlay.  Three lives, score/HI, and tap-to-retry after game over.

### Whack-a-Mole

`src/MoleGame.cpp` uses a 3x3 grid of holes.

- Moles rise, hold, and retract on a time curve; tap hits are tested against a
  rectangle around the visible mole, not just the hole.
- Spawn interval and hold time tighten as the 45-second round progresses.
- Normal moles are worth 10, gold moles (about 1 in 7) are worth 30.
- Hits show a starburst, crossed eyes and a floating score; the game-over card
  shows the score and persistent high score.

### Shooter

`src/ShooterGame.cpp` is a Galaga-style auto-firing space shooter.

- The ship slides left/right while the player holds either half of the
  playfield; firing is automatic (one tracer every 240 ms, four on screen at
  once), so the whole game is positioning.  The hull banks into the turn.
- Three alien types share the waves: purple aliens (10), teal darters that weave
  wider (15) and rare gold scouts that dive faster (25).  They enter at the top,
  wobble on a sine path and descend faster as the round ages; the spawn interval
  tightens from 900 ms to 420 ms.
- The backdrop is layered: five gradient bands, two soft nebulae, a ringed
  planet, a distant moon and a 24-star parallax field that twinkles.  Hits burst
  into an expanding eight-spoke ring with a shrinking core and falling debris.
- Contact with an alien costs a life, spawns a shield-pip blink and starts a
  short invulnerability; aliens that fly past the bottom are harmless.  Three
  lives, then a tap-to-retry card with the score, wave and persistent high score.
- Every ship, tracer, star and spark is a PetRenderer primitive, so the art
  still costs no extra heap.

### Simon Says

`src/SimonGame.cpp` is a four-pad sequence memory game.

- A 2x2 grid of 104x86 pads uses the classic red/green/blue/yellow set.  The
  sequence is shown one pad at a time (330 ms on, 150 ms off) with a glow, then
  the player repeats it by tapping.
- The whole coloured square is the hit target (including the glow border), and
  input has no time limit: the game waits for the player and only ends when a
  pad other than the expected one is tapped.  A 120 ms guard after the last
  flash ignores a tap that was already on its way.
- A correct tap lights the pad for 140 ms.  Completing a round scores the round
  number, pauses briefly, appends one pad and replays the longer sequence.
- Pads are drawn from a shuffled bag holding two of each colour, so the sequence
  is balanced and varied, and an immediate repeat is avoided while another
  colour is available.
- The sequence lives in a fixed 32-byte array, so the game adds no heap and the
  score is simply the number of completed rounds.

### Pinball

`src/PinballGame.cpp` is a compact touch pinball table.

- Two flippers pivot at the outer edges and point inward, leaving the drain gap
  in the middle.  Holding the left or right half of the playfield eases the
  matching flipper up; releasing lets it fall back.
- The side funnels and a solid floor outside the flipper tips seal the table, so
  there are no outlanes: the only way out is the centre drain between the tips.
- A spring at the bottom launches each ball with a random horizontal angle and
  power, so no two serves start the same way.
- Five bumpers reflect the ball with a 0.9 restitution and a small impulse,
  scoring 100 points each with a 90 ms cooldown.
- The ball uses gravity plus 1/120 s substeps (capped at ten per frame) so it
  cannot tunnel through a flipper or wall at the 430 px/s speed cap.  A slow-ball
  nudge frees it if it settles on a tip.
- Three balls, score/HI on the HUD, and a tap-to-retry card after the drain.

### Match Three

`src/Match3Game.cpp` is an 8x8 candy-style match-three puzzle.

- Tap a gem, then a neighbouring gem, to swap them.  The swap is rejected with a
  short red border unless it makes a line of three or more.
- Matched gems flash white for 160 ms, disappear, and the board compacts and
  refills from the top.  Cascades score with a rising combo multiplier.
- The opening board is generated without any pre-existing match, and a full
  `hasMove()` scan reshuffles it if no swap is available.  The game is endless;
  the persistent high score is the best score reached.

### Tower Stacker

`src/TowerGame.cpp` is a one-tap block stacker.

- A block slides left/right above the tower, speeding up from 118 to 330 px/s as
  the stack grows.  Tapping drops it onto the block below.
- The overlap becomes the new width, so an off-centre drop trims the overhang and
  narrows the tower.  A near-perfect drop keeps the full width and flashes
  `PERFECT`; after two perfect drops in a row the next sliding block is 3 px
  wider, which gives the player a little room to rebuild.
- About one block in seven is gold.  Landing it adds 5 bonus height on top of the
  block count, and the block draws with a bright sparkle so it is distinct from
  the yellow palette colour.  The HUD shows the accumulated `+n` bonus.
- The scene climbs through four environments — night, sunset, neon and dawn —
  switching every ten blocks.  Each environment supplies its own four-band sky,
  moon or glowing sun, star colours and six-colour block palette.  Blocks keep
  the palette of the environment they were placed in, while the newest block
  uses the upcoming one.
- The camera scrolls once the tower passes the middle of the screen, keeping the
  newest block around y=96.  A drop with less than 4 px of overlap ends the run.
- Height plus gold bonus is the score; the game-over card shows the height, any
  accumulated gold bonus, the persistent high score and retry.  The 64-block cap
  also ends the run.

Because the games reuse the two display strips and the pet frame cache, the
memory budget above does not change.  They obey the same 50 ms frame pacer and
print the same `[loop]` diagnostics.  Entering the arcade stops any pet MP3; the
DF1201S task keeps running normally.

## Frame pacing

`loop()` polls touch every pass, then renders at most once per `FRAME_MS` (50 ms,
i.e. 20 FPS preferred target).  Background motion is driven by `millis()`, so it
is independent of the achieved frame rate.  There are no long `delay()` calls in
the interaction loop; the audio driver keeps running in its own FreeRTOS task.

Serial output every 5 s:

```
[loop] 20.0 fps  frame=34ms  heap8=... max8=...
```

Every 30 s the renderer also prints allocation/asset status.

## Performance knobs

If a particular board is slower than expected:

1. raise `FRAME_MS` to 66 (15 FPS fallback);
2. shorten the overlay/particle counts in `src/main.cpp`;
3. simplify expensive scenes (the rainbow and smooth arcs are the heaviest);
4. keep the two-strip layout - do **not** replace it with a full framebuffer.

Blink and expression changes cost one PNG decode (~15 KB each) on the frame they
occur (a blink costs two: one into the blink frame, one back to the base pose).
That is intentional: keeping every frame decoded would require several hundred
kilobytes and would not fit without PSRAM.  Blink is scheduled every 4.5-8 s to
keep those hitches rare.

## Verification checklist

- [x] `pio run -e esp32dev` builds (Arduino-ESP32 2.0.14 / TFT_eSPI 2.5.43).
- [x] `pio run -e esp32dev -t buildfs` produces a 1.4 MB LittleFS image.
- [ ] On hardware: confirm `[render] strips=ok (...) cache=ok assets=ok`.
- [ ] On hardware: measure `[loop]` FPS and `frame` time; target >= 15 FPS.
- [ ] On hardware: touch while petting/feeding/shaking and while sleeping.
- [ ] On hardware: open GAMES, play all eight cards, return with MENU, then
      press GAMES again to get back to the pet.
- [ ] On hardware: race steering/curves, checkpoint bonus, traffic slowdown and
      time-up retry; Breakout's left/right paddle steering and level advance;
      Whack-a-Mole taps all register at the expected spots; Shooter steering,
      banking, auto-fire, collision lives and retry.
- [ ] On hardware: Simon sequence display and pad taps; Pinball flippers,
      bumpers and drain; Match 3 swaps, cascades and reshuffle; Tower drop,
      overhang trim and game over.
- [ ] On hardware: unplug LittleFS (empty FS) and confirm the fallback pet.
