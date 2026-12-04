# DeciTime design

This file records the design decisions behind DeciTime: what was decided,
what else was considered, and why. It also keeps ideas that were worked out
but not built, with the numbers behind them, so a later decision can start
from them instead of starting over.

The log starts on 2026-12-04. Choices made before then can be seen in the
code, the README and the git history.

- [How to add a decision](#how-to-add-a-decision)
- [Decision log](#decision-log)
- [Future options](#future-options): ideas worked out but not built
- [Measuring performance](#measuring-performance)

## How to add a decision

- Add an entry at the end of the [Decision log](#decision-log) with the next
  number, in the same change as the code it concerns.
- Never renumber or delete an entry. When a decision changes, add a new entry
  and set the old one's status to "Replaced by N".
- Keep entries short. Longer analysis of an idea that isn't built goes under
  [Future options](#future-options), and the entry links to it.

```markdown
### N. What was decided (YYYY-MM-DD)

**Status:** Decided | Replaced by N

**Context:** what prompted the decision.

**Decision:** what was chosen.

**Alternatives:** what else was considered, and why it wasn't chosen.

**Consequences:** what this means for the code, for people using the face,
or for later work.

**Revisit when:** what would make this worth reconsidering (optional).
```

## Decision log

### 1. Keep drawing the whole dial on every redraw (2026-12-04)

**Status:** Decided

**Context:** A benchmark against the watch's built-in TicToc face showed the
analog dial costs 2.3–3.65 M instructions per redraw on Pebble Time 2,
against TicToc's 0.70 M. About two thirds of that is the ticks, numerals and
day band, which are the same on every redraw.

**Decision:** Keep drawing the whole dial each time.

**Alternatives:** Keep a copy of the finished dial in memory and paste it on
each redraw, cutting the analog dial to about 1.0–1.45 M per redraw. Set aside
because with default settings the saving would not show in battery life,
while it adds code and a new kind of bug (an out-of-date dial). Details in
[Cached dial](#cached-dial).

**Consequences:** With default settings the face redraws less often than
TicToc (42 times an hour against 60) but costs more per redraw: 96–133 M
instructions an hour against TicToc's 42 M. Seconds: Always stays expensive
(15.4 G an hour with everything on).

**Revisit when:**

- many people use Seconds: Always, or flicks turn out to be frequent;
- the dial gets more expensive to draw (more marks, more text);
- tests on a real watch show the drawing taking a visible share of the
  battery.

### 2. Sunrise and sunset on the digital display (2026-12-04)

**Status:** Decided

**Context:** The dial could show the day from sunrise to sunset (the day
band); the digital display had no sunrise or sunset at all. The watch already
received the times from the phone for the band.

**Decision:**

- A row under the normal time: sunrise on the left, sunset on the right, each
  an icon and the time in decimal time (2:23 and 8:91 for 05:22 and 21:24),
  following "First hour of the day" as the main time does.
- The icon is drawn in code: half a sun with rays on the horizon in the day
  band's yellow, and an arrow under it in the accent color, up for sunrise
  and down for sunset. Two sizes: one for Gothic 18 on the smaller watches,
  one for the larger fonts of Time 2 and Round 2.
- The row comes first to go when there isn't room, as in a Timeline Quick
  View; then the date and normal time go as before.
- One setting for both faces, "Sunrise and sunset" (message key `DayBand`),
  with the values of the other complications: 0 never, 1 on wrist flick,
  2 always. The settings page shows it as that menu for the digital display
  and keeps the two pictures, Off (0) and Day band (2), for the dial. The dial
  has no "on wrist flick": it shows the band for any value but 0, so a value
  chosen for the digital display never hides the band the pictures show.
- The phone fetches the times whenever the setting is not Never.

**Alternatives:**

- *The watch's own icons.* The timeline's sunrise and sunset icons can't be
  drawn by an app. The fonts have a color sun emoji (U+2600) but no arrows or
  triangles, and their sunrise emojis (U+1F305, U+1F304) come out garbled, so
  the emoji would still need a drawn arrow. Tried in a mock-up: it saves
  little code, and its orange rays clash with the red accent.
- *Only the next event* (sunset while the sun is up, otherwise sunrise): less
  clutter, but you can't see both times at once.
- *Daylight on the progress frame*, without text. See
  [Daylight on the digital frame](#daylight-on-the-digital-frame).
- *The times in normal time.* The face is about decimal time, and the dial's
  band also places them in decimal time.
- *Keeping the old values* (0 off, 1 on) and adding 2 for on wrist flick, so
  saved settings keep their meaning. Set aside for values that match the
  other complications, as the face has no other users to keep in step yet.
- *A separate setting* for the digital display. One setting is simpler, as
  only one face shows at a time.

**Consequences:** A day band saved as on (1) by an earlier version now reads
as "on wrist flick": the dial still shows the band, and the digital display
shows the times on a wrist flick. Restore defaults on the settings page puts
it right. The message key keeps its old name, `DayBand`.

## Future options

### Daylight on the digital frame

**Status:** not built; considered for decision 2 in the
[Decision log](#decision-log).

The digital display's progress frame (or ring) would show the day the way
the dial's band does: the part of the frame not yet filled is pastel yellow
while the sun is up and dark gray at night, so the yellow shrinks as the
day goes on. A mock-up on Pebble Time 2 read well, alone or with the sun
row. A thin yellow line inside the frame from sunrise to sunset was tried
first and read as a second border.

It shows the rest of the day's light at a glance, but not the times
themselves, and once the sun is up the sunrise is no longer visible: the
filled part hides it. It could become a choice next to the sun row, or a
second value of the same setting.

### Cached dial

**Status:** not built; set aside by decision 1 in the
[Decision log](#decision-log).

#### The idea

Every redraw starts from a black screen and paints the whole face again. On
the analog dial most of that work is the same every time: the 100 ticks, the
10 numerals and the day band only change when a setting, the sunrise and
sunset times or the dial's size change. Only the text and hands move.

A cached dial keeps a copy of the finished dial in memory. Each redraw pastes
that copy onto the screen and then draws only the text and hands on top. The
result is pixel for pixel the same as today.

The digital face would not use it: its time and day progress change on every
redraw, and it is already cheap (0.75 M instructions per redraw).

#### Measured cost of a redraw today

Pebble Time 2 (emery), in instructions per redraw, counted in the emulator
(see [Measuring performance](#measuring-performance)).

| Part of the analog dial | Instructions per redraw | Cached? |
| --- | --- | --- |
| 100 ticks | 1.1 M | yes |
| Day band (when on) | 0.9 M | yes |
| 10 numerals | 0.3 M | yes |
| Hands and center cap | 0.40–0.45 M | no |
| Each show-through text line | 0.15 M | no |
| Text layout and numeral positions | under 0.05 M | no, still needed to place the text |

| Whole redraw | Today | With a cached dial (estimate) |
| --- | --- | --- |
| Analog, default settings | 2.30 M | about 1.0 M |
| Analog, day band on | 3.20 M | about 1.0 M |
| Analog, everything on | 3.65 M | about 1.45 M |

The estimates subtract the cached parts and add 0.05–0.2 M for copying the
dial back onto the screen (45.6 KB on Time 2). That copy cost has not been
measured.

For comparison, TicToc costs 0.70 M per redraw.

#### What it saves per hour and per day

DeciTime redraws once per decimal minute (86.4 s), 42 times an hour, unless
seconds are showing.

| Setting | Today | With a cached dial |
| --- | --- | --- |
| Default, per hour | 96 M (133 M with the day band) | about 42 M, the same as TicToc |
| One wrist flick (about 52 redraws) | 135 M | about 70 M |
| Seconds: Always, everything on, per hour | 15.4 G | about 6 G |

One million instructions keeps the processor awake for roughly 5–25 ms,
depending on the watch's clock speed. In processor time per day:

- **Default settings:** 15–80 seconds today, 5–25 seconds cached. The screen,
  Bluetooth and the rest of the watch use far more energy than that, so the
  saving would not show in battery life.
- **Seconds: Always:** 30 minutes to 2.5 hours today, 12 minutes to 1 hour
  cached. This is where the battery would notice.
- **Wrist flicks:** each saves about 65 M, so 50 flicks a day save about as
  much as a whole default day costs.

The screen is updated exactly as often and with the same pixels, so its share
of the battery does not change.

#### Memory

Each running app gets a fixed block of memory when it starts. The part the
face doesn't use sits empty: the system has its own memory, and another app
only gets this block after the face has closed. Memory draws the same power
full or empty, so using more of it costs no battery and doesn't slow anything
down. The only risk is running out, and every watch keeps ample room:

| Watch | Memory per app | Free now | Cache | Free with cache |
| --- | --- | --- | --- | --- |
| Pebble Classic (aplite) | 24 KB | 14.5 KB | 3.3 KB | 11 KB |
| Pebble 2, 2 Duo (diorite, flint) | 64 KB | 55 KB | 3.3 KB | 52 KB |
| Pebble Time (basalt) | 64 KB | 55 KB | 23.6 KB | 31 KB |
| Pebble Time Round (chalk) | 64 KB | about 55 KB | about 25 KB | about 30 KB |
| Pebble Time 2 (emery) | 128 KB | 118 KB | 44.5 KB | 73 KB |
| Pebble Round 2 (gabbro) | 128 KB | 119 KB | about 52 KB | about 67 KB |

"Free now" was measured in the emulator after the face started (not measured
on chalk). Black-and-white watches store 1 bit per pixel, so their cache is
small. Round watches only need the visible circle.

The face's largest temporary allocation is 1.6 KB, for the show-through text.
On Pebble Time and Time Round the cache would take about half of what is left,
which matters only if something large is added later, such as a background
picture or a custom font.

#### How it would work

1. **Split the drawing.** Move the day band, ticks and numerals out of
   `draw_analog()` into their own function. The numeral positions (`x2`, `y2`)
   are still worked out on every redraw, because the date and normal time are
   placed with them.
2. **Fill the cache.** The SDK can't draw into an image in memory, so draw the
   static parts on screen as usual, then take the screen with
   `graphics_capture_frame_buffer()` and copy it row by row into a byte array
   allocated once with `malloc()`. Release the screen with
   `graphics_release_frame_buffer()` before drawing anything else: drawing
   calls do nothing while the screen is taken. `draw_knockout_text()` already
   does the same steps.
3. **Use the cache.** On later redraws, take the screen, copy the rows back,
   release it, and go on with the text and hands.
4. **Copy rows the portable way.** Use `gbitmap_get_data_row_info()` for each
   row, as the show-through text does. It gives each row's start and its first
   and last pixel, which works for 8-bit color screens, 1-bit black-and-white
   screens, and round screens whose rows have different lengths.
5. **Fall back.** If the allocation fails, draw the dial directly as today.
   The face keeps working, only without the saving.

The window's own black fill becomes redundant once the cache covers the whole
screen. Skipping it is a small extra saving, not needed for a first version.

#### Knowing when the cache is out of date

This is the main risk: a missed case leaves an old dial on screen until the
face restarts, a kind of bug that can't happen today.

The robust way is not to track events but to compare inputs. On every redraw,
fill a small struct with everything the static picture depends on, compare it
with the struct stored next to the cache, and rebuild when anything differs:

- the dial's bounds (they shrink for a Timeline Quick View);
- dial shape, font and accent color;
- whether the day band is on, and the sunrise and sunset as decimal seconds
  of the day. These are computed at draw time, so a time-zone or
  daylight-saving change is caught too.

While a Quick View slides in or out, every frame has a different size, so
each frame rebuilds the cache. That costs only the extra copy, about 0.05–0.2 M
per frame for a dozen frames, so it needs no special case.

#### Downsides

- About 50–80 more lines, mostly copying raw screen rows, in a file meant to
  be readable for a first-time C coder.
- The out-of-date dial risk described above.
- More testing: 7 watches, both dial shapes, Quick View, and every setting
  that changes the dial.
- The first redraw after a change costs slightly more (draw plus copy).
- It uses memory that a later feature might want, mainly on Pebble Time and
  Time Round.

## Measuring performance

How the numbers in this file were taken, to redo them or to check a change
before deciding on it:

- **Count instructions, not time.** Start the emulator through a wrapper
  named in `PEBBLE_QEMU_PATH` that adds `-icount shift=0,sleep=on -rtc
  clock=vm` to QEMU's arguments. On emery, `time_ms()` then advances 1 ms per
  million instructions, so a timing log in `canvas_update_proc()` counts
  instructions. Draw the face 20 times in a row per measurement for enough
  resolution.
  - The emery emulator's `time_ms()` sometimes returns seconds and
    milliseconds that disagree by one second. Measurements under a second are
    correct modulo 1000 ms.
  - On basalt, diorite and aplite the emulator's clock does not follow the
    instruction count, so there it only compares faces with each other.
- **Memory:** log `heap_bytes_used()` and `heap_bytes_free()` after start and
  after a redraw. `pebble build` reports the fixed part per watch as "Total
  footprint in RAM".
- **Same pixels:** render screenshots with `tools/screenshots.py` before and
  after the change and compare the images pixel by pixel. Screenshots of an
  unchanged face can already differ slightly from run to run, so take two
  sets before the change to see what normal variation looks like.
- Use a copy of the project for instrumented builds, and reinstall the real
  face afterward: the copy has the same UUID and replaces it in the emulator.
