# NinaGotchi

Nina is an interactive ESP32 desktop pet for the **CYD (Cheap Yellow Display,
ESP32-2432S028R)**.  She lives in an animated 2D scene, changes expression every
few seconds, purrs when petted, eats cookies, complains when shaken, sleeps when
ignored, and turns into a flashcard buddy in Learning Mode.

The graphics layer was rebuilt around pre-rendered character art: sixteen
original leopard stickers, decoded from LittleFS and composited over one of 24
animated procedural scenes.  No 3D rendering and no PSRAM are required.

![Pet expressions](docs/images/expressions.png)

## Features

- **16 expressions** (happy, excited, wink, cool, love, bored, sad, KO, peace,
  starstruck, kiss, shocked, angry, thinking, dizzy, sleepy) plus a derived
  blink frame.
- **Soft, toy-like presentation**: contact shadow, breathing idle sway, happy
  hops, chewing bob, sleeping breath and shake wobble.
- **24 animated backdrops** (meadow, sunset, night, rain, storm, snow, city,
  beach, desert, fireworks-free rainbow, and more) with parallax drift.
- **Care interactions** preserved from the original project: pet, feed, shake,
  sleep/wake, hungry moods, and the original MP3 cues.
- **Learning Mode**: random letters and numbers with audio, a paper flashcard and
  the pet leaning out of the way.
- **Arcade mini-games**: open the menu from the car tile for eight games in two
  columns — Race (an OutRun-style checkpoint racer), Breakout (left/right paddle
  with advancing levels), Whack-a-Mole (tap the moles before the clock runs out),
  Shooter (a Galaga-style auto-firing space shooter), Simon Says (repeat the
  flashing sequence), Pinball (flippers, bumpers and three balls), Match Three
  (swap gems for cascades) and Tower Stacker (drop blocks, chase gold blocks and
  climb through four skylines).  Each game keeps a persistent high score in NVS,
  shown on its card, on the game-over card and in the **HI** table on the menu.
- **CYD-friendly rendering**: two 259x120 sprite strips instead of a 124 KB
  framebuffer, magenta-keyed sprites in LittleFS, one decoded expression frame
  cached in RAM.
- **Graceful degradation**: if the filesystem or an allocation is unavailable,
  the pet becomes a small procedural fallback instead of a blank screen.

## Hardware

| Item      | Details                                                    |
| --------- | ---------------------------------------------------------- |
| MCU       | ESP32 (CYD module, 4 MB flash, no PSRAM assumed)           |
| Display   | 2.8" 240x320 ILI9341, rotated to 320x240                   |
| Touch     | XPT2046 resistive, separate SPI bus                        |
| Audio     | DF1201S MP3 player on `Serial2` (RX 27, TX 22)             |
| Backlight | GPIO 21                                                    |

Display pins (HSPI): MISO 12, MOSI 13, SCLK 14, CS 15, DC 2, RST -1.

Touch pins (VSPI): IRQ 36, MOSI 32, MISO 39, CLK 25, CS 33.

These live in `User_Setup.h`; `platformio.ini` compiles with
`-DUSER_SETUP_LOADED=1` and `-DUSE_HSPI_PORT=1`.

## Build and flash

[PlatformIO](https://platformio.org/) is the supported build.  The environment is
pinned to `espressif32@6.5.0` (Arduino-ESP32 2.0.14) because TFT_eSPI 2.5.43
uses the pre-IDF5 `HSPI_HOST` macro.

```sh
# firmware + filesystem (sprite PNGs)
pio run -e esp32dev
pio run -e esp32dev -t upload
pio run -e esp32dev -t uploadfs
```

The filesystem step is **required once**, and again whenever `data/pet/*.png`
changes.  It writes a ~270 KB LittleFS image into the 1.4 MB data partition.

The MP3 files in `Sounds/` belong on the DF1201S SD card (root), together with
the letter/number clips.  Audio is optional: if the player is not detected the
pet still runs silently.

## Rebuilding the sprites

`data/pet/*.png` is generated from `assets/moods/sticker_*.png`:

```sh
python -m pip install pillow
python tools/prep_pet_sprites.py
pio run -e esp32dev -t uploadfs
```

The tool removes the flat white background with a border flood fill, trims and
centres each pose on a 176x216 canvas, keys transparency to magenta `0xF81F`,
and writes adaptive-palette PNGs.  `blink.png` is the sleepy pose with the
detached "Zzz" removed.  See [docs/GRAPHICS.md](docs/GRAPHICS.md) for the full
pipeline and memory budget.

## Controls

- **Heart** – pet Nina: heart particles, happy bounce, affection sound.
- **Cookie** – feed her: a cookie flies to her mouth, then a chewing loop.
- **Spiral** – shake her: wobble, sweat drops, floating "Aghhhh !!!".
- **1A / X** – toggle Learning Mode.  A random letter or number appears on a
  flashcard and its sound plays every 3 seconds.
- **GAMES (little car)** – open the arcade menu and pick a card:
  - **Race** – OutRun-style checkpoint run: steer through the curves and dodge
    traffic to reach each checkpoint before the clock runs out.  Bumps scrub
    speed instead of ending the run; tap after time-up to retry.
  - **Breakout** – hold the left or right half of the playfield to slide the
    paddle; clear the wall to advance to the next, harder level.
  - **Whack-a-Mole** – tap the moles as they pop out of the holes; gold moles
    are worth more.  The round lasts 45 seconds.
  - **Shooter** – hold the left or right half of the playfield to slide the ship;
    it fires automatically at the descending aliens.  Three lives, endless waves.
  - **Simon** – watch the four pads flash, then tap them back in the same order.
    The whole pad is tappable and the game waits for you; each successful round
    adds one more pad to the sequence.
  - **Pinball** – hold the left or right half of the playfield to flip that
    paddle.  A spring serves each ball at a random angle, the sides are sealed,
    and bumpers score points; the centre drain costs one of three balls.
  - **Match 3** – tap a gem, then a neighbour, to swap them.  Lines of three or
    more clear and cascade; the board reshuffles when it runs out of moves.
  - **Tower** – tap to drop the sliding block.  The overhang is trimmed away, so
    the tower narrows; a complete miss ends the run.  Gold blocks add bonus
    height, two perfect drops in a row widen the next block again, and the sky
    changes every ten blocks.
  The **MENU** pill returns to the cards, pressing **GAMES** again returns to
  Nina, and the **HI** pill opens a table of all eight high scores.  Scores are
  stored in NVS, so they survive a power cycle.
- **Tap anywhere** – wake her from sleep.

After 5 minutes without touch the pet falls asleep (closed eyes, Zzz).  While
hungry she shows a sad face and a floating "Hungry..."; feeding clears it.

## Project layout

```
src/
  main.cpp                  gameplay, layout, particles, touch
  Arcade.h/.cpp             game menu, shared MENU button, game switching
  ArcadeInput.h             playfield touch struct shared by the games
  HighScores.h/.cpp         NVS-backed per-game high scores with a RAM cache
  RaceGame.h/.cpp           chase-view racing mini-game
  BreakoutGame.h/.cpp       brick breaker with advancing levels
  MoleGame.h/.cpp           whack-a-mole with touch hit tests
  ShooterGame.h/.cpp        auto-firing space shooter
  SimonGame.h/.cpp          Simon Says sequence memory
  PinballGame.h/.cpp        touch pinball with flippers and bumpers
  Match3Game.h/.cpp         match-three gem puzzle
  TowerGame.h/.cpp          block-stacking tower
  audio.cpp/.h              DF1201S wrapper (unchanged behaviour)
  graphics/
    PetRenderer.h/.cpp      strips, PNG decode/cache, keyed blit, overlays
    Background.h/.cpp       24 animated scenes in playfield-local coordinates
    AnimationManager.h/.cpp idle/blink/bounce/chew/sleep/shake motion
    PetExpressions.h        expression enum + filename mapping
data/pet/*.png              LittleFS sprites (generated)
tools/prep_pet_sprites.py   source-art -> device-sprite converter
docs/GRAPHICS.md            renderer architecture and performance notes
```

## Performance

Target is a stable **20 FPS** (50 ms frame budget), with 15 FPS acceptable on a
slow clone.  The loop polls touch every pass and only renders when the frame
slot is due.  There is no long `delay()` in the interaction loop; audio runs on
its own FreeRTOS task.  Serial diagnostics:

```
[render] strips=ok (2x120 rows) cache=ok assets=ok heap8=... max8=...
[loop] 20.0 fps  frame=34ms  heap8=... max8=...
```

If `assets=FAIL`, run `pio run -e esp32dev -t uploadfs`.  The renderer tries
2 strips first and increases the count until all fit; only if none can be
created does it fall back to direct panel drawing (slower but functional).

The arcade games reuse the same strips and frame pacer.  Road and cars, bricks,
paddle and ball, the mole grid, the shooter's ships and bullets, Simon pads,
pinball flippers and bumpers, match-three gems and tower blocks are all
vector-drawn, so they allocate no extra heap and the pet's memory layout is
unchanged while playing.

## License

Open source.  The character art in `assets/moods/` and the derived sprites are
original NinaGotchi artwork.
