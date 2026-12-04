/*
 * Decimal Time — a French Revolutionary time watch face for Pebble.
 *
 *   1 day            = 10 decimal hours
 *   1 decimal hour   = 100 decimal minutes  (= 2 h 24 min)
 *   1 decimal minute = 100 decimal seconds  (= 86.4 s)
 *   1 decimal second = 0.864 s
 *
 * Midnight is 0:00:00, noon is 5:00:00, 18:00 is 7:50:00.
 * Decimal time is derived from local wall-clock time, so it follows your
 * time zone and jumps with DST exactly like the normal clock does.
 *
 * Styles:
 *   analog  - a ten-hour dial, 10 at the top, round or (on rectangular
 *             watches) square. The hour hand turns once a day, the minute
 *             hand once per decimal hour, the second hand once per decimal
 *             minute.
 *   digital - date, H:MM(:SS), the ordinary time, and sunrise and sunset in
 *             decimal time, with the day's progress around the edge of the
 *             screen in ten sections, one per decimal hour: a frame on
 *             rectangular watches, a ring on round ones.
 *
 * Everything is configurable from the phone (gear icon in the Pebble app):
 * style, seconds / normal time / date / sunrise and sunset (never, on wrist
 * flick, always), accent color, whether the digital display shows hour 0 as
 * 0 or 10, the dial shape on rectangular watches, whether the dial's date and
 * normal time show through the hands or are hidden by them, and on Pebble
 * Time 2 and Round 2 the font family for all text. On the dial, sunrise and
 * sunset is a day band along its edge from sunrise to sunset.
 *
 * Platforms: aplite, basalt, chalk, diorite, emery (Time 2), flint (2 Duo),
 * gabbro (Round 2).
 *
 * ---------------------------------------------------------------------------
 * HOW TO READ THIS FILE (for first-time C programmers)
 * ---------------------------------------------------------------------------
 * How a Pebble app runs:
 *   main() calls init(), then app_event_loop(), then deinit().
 *   init() creates the window and tells the system which of our functions to
 *   call when something happens (a "callback"): a timer fires, the minute
 *   changes, the wrist is flicked, the phone sends new settings.
 *   app_event_loop() sleeps until one of those events arrives, calls our
 *   callback, and goes back to sleep. It only returns when the user leaves
 *   the watch face. Sleeping is what saves battery, so the less often we
 *   wake up and redraw, the longer the battery lasts.
 *
 *   We never draw "directly". We call layer_mark_dirty() to say "this layer
 *   is out of date"; the system then calls canvas_update_proc(), which
 *   redraws the whole face from scratch using the current time and settings.
 *
 * Map of this file, top to bottom. In C a function must be declared before
 * it is used, so the small building blocks come first and main() comes last;
 * reading from the bottom up follows the program from the outside in.
 *   Small helpers        iabs, imin, imax, div_round, format_time
 *   Settings             what the user chose; saved on the watch
 *   Colors
 *   Time math            normal time -> decimal time -> angle on the dial
 *   Sunrise and sunset   sent by the phone, for the day band and the digital face
 *   Visibility           never / on wrist flick / always
 *   Fonts                which built-in font for what, and its measurements
 *   State                the window, the layer and the timer
 *   Drawing helpers      text, and the digital face's progress frame or ring
 *   Analog dial          ticks, numerals, where the date fits
 *   Day band             the light band from sunrise to sunset
 *   Sun row              sunrise and sunset on the digital face
 *   Hands crossing the date and normal time (the "knockout")
 *   Drawing a frame      draw_analog, draw_digital, canvas_update_proc
 *   Timing               when to wake up and redraw
 *   Messages             settings and sun times from the phone
 *   App lifecycle        init, deinit, main
 *
 * C features you will see:
 *   #include <pebble.h>   pulls in the declarations of the Pebble SDK.
 *   #define NAME value    a constant (or small macro); the compiler pastes
 *                         `value` wherever NAME appears.
 *   #if / #else / #endif  compile-time choices. Code for other watch models
 *                         is not even compiled into this model's app.
 *   static                on a function or global variable: private to this
 *                         file. Static globals live as long as the app runs
 *                         and start out as zero. On a variable inside a
 *                         function: it keeps its value from one call to the
 *                         next, like a global only that function can see
 *                         (see dial_text_width).
 *   const                 read-only: set once, never changed. The compiler
 *                         then stops us if we change it by mistake.
 *   uint8_t, int32_t      integers with an exact size (8-bit unsigned,
 *                         32-bit signed). Memory on a watch is small, so the
 *                         size is chosen on purpose. An integer that grows
 *                         past its size silently wraps around ("overflow"),
 *                         so the comments say why each sum stays in range.
 *   123u                  the `u` makes the number unsigned, so the math
 *                         stays in unsigned 32-bit integers.
 *   (int32_t)x            a cast: x converted to another type.
 *   a ? b : c             "if a then b, else c" inside an expression.
 *   a += b, a |= b        short for a = a + b and a = a | b.
 *   & | ~ << >>           bit operations, for pixels and colors packed into
 *                         bytes; see px_get().
 *   typedef struct {...}  a named bundle of fields, like a record.
 *   T *p                  p is a pointer: the address of a T, not a copy.
 *                         p->field reads a field through the pointer, &x
 *                         takes the address of x, *p is the thing p points to.
 *   (Type) { .a = 1 }     builds a struct value with named fields on the spot.
 *   int a[10]             an array: ten ints in a row, a[0] to a[9]. C does
 *                         not check the index, so the code must make sure it
 *                         stays in range. As a function parameter an array
 *                         is passed as a pointer to the caller's array, not
 *                         copied, so the function can fill it in.
 *   char buf[8]           a fixed-size text buffer. Text in C ends with a
 *                         hidden '\0' byte, so it holds 7 characters at most.
 *                         We always pass sizeof(buf) (its size in bytes) to
 *                         snprintf/strftime so they can never write past the
 *                         end (a classic C security bug, the "buffer
 *                         overflow").
 *   malloc() / free()     borrow memory while the app runs, and give it back;
 *                         see draw_knockout_text(). Everything else here is
 *                         either a global or lives on the stack: the memory
 *                         a function's local variables use, freed
 *                         automatically when the function returns.
 *
 * No floating point: the watch CPU has no hardware for it, so everything is
 * whole-number (integer) math. Integer division drops the fraction:
 * 7 / 2 == 3, and -7 / 2 == -3.
 */

#include <pebble.h>

// ---------------------------------------------------------------------------
// Small helpers
// ---------------------------------------------------------------------------
// `inline` lets the compiler paste a small function's body where it is
// called, and keeps it from warning about one that some watch models never
// call.

static inline int iabs(int v) {
  return v < 0 ? -v : v;
}

static inline int imin(int a, int b) {
  return a < b ? a : b;
}

static inline int imax(int a, int b) {
  return a > b ? a : b;
}

// n / d rounded to the nearest whole number, for d > 0 and either sign of n.
// (Plain n / d just drops the fraction.)
static int div_round(int n, int d) {
  return n >= 0 ? (n + d / 2) / d : -((-n + d / 2) / d);
}

// strftime() writes a date or time as text in a format such as "%a %d"
// ("Wed 31"), in the watch's language. If the text doesn't fit in buf it
// returns 0, and buf may be left without its closing '\0': drawing it would
// then read past the end of buf. In that case buf becomes empty text, so
// nothing is drawn. (Day and month names are longer in some languages.)
static void format_time(char *buf, size_t size, const char *format, const struct tm *t) {
  if (strftime(buf, size, format, t) == 0) {
    buf[0] = '\0';
  }
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------
// The numbers below must match the values the settings page sends
// (src/pkjs/config.js).

#define STYLE_DIGITAL 0
#define STYLE_ANALOG  1

#define SHOW_NEVER    0
#define SHOW_ON_FLICK 1  // visible for 50 decimal seconds after a wrist flick
#define SHOW_ALWAYS   2

#define ACCENT_WHITE  0  // no longer offered by the settings page; still accepted
#define ACCENT_GRAY   1
#define ACCENT_RED    2
#define ACCENT_BLUE   3
#define ACCENT_CUSTOM 4

#define FLICK_DURATION_S 43  // ~50 decimal seconds (43.2 s)

#define FONT_DEFAULT 0  // LECO time and numerals, Gothic date and normal time
#define FONT_GOTHIC  1
#define FONT_ROBOTO  2

#define DIAL_ROUND  0
#define DIAL_SQUARE 1  // rectangular watches only
// The square dial where there is one; round watches only have the round dial.
// Keep in step with the Dial and Face defaults in src/pkjs/config.js.
#define DIAL_DEFAULT PBL_IF_ROUND_ELSE(DIAL_ROUND, DIAL_SQUARE)

// Where a hand crosses the date or normal time on the dial:
#define OVERLAP_NONE     0  // the hand covers the text
#define OVERLAP_KNOCKOUT 1  // the text shows through: its letters are cut out of the hand

// Pebble Time 2 and Round 2 have the screen space for a choice of fonts (and
// the LECO 60 font). Other watches keep the default fonts.
#if defined(PBL_PLATFORM_EMERY) || defined(PBL_PLATFORM_GABBRO)
#define LARGE_SCREEN 1
#define FONT_COUNT   3
#else
#define LARGE_SCREEN 0
#define FONT_COUNT   1
#endif

// Settings are saved on the watch's flash under this key. If the layout of
// the Settings struct ever changes, bump SETTINGS_VERSION: old saved data is
// then ignored instead of being misread. New fields go at the end, so data
// saved by an older version is a prefix of this struct (see settings_load).
#define SETTINGS_KEY     1
#define SETTINGS_VERSION 6
#define SETTINGS_V3_SIZE 8   // version 3 had the first eight fields below
#define SETTINGS_V4_SIZE 10  // version 4 the first ten
#define SETTINGS_V5_SIZE 11  // version 5 the first eleven

// Every field is one byte (uint8_t), so the struct is exactly 12 bytes with
// no hidden padding, and can be saved and loaded as a single block of bytes.
typedef struct {
  uint8_t version;
  uint8_t style;          // STYLE_*
  uint8_t seconds;        // SHOW_*
  uint8_t normal_time;    // SHOW_*
  uint8_t date;           // SHOW_*
  uint8_t accent;         // ACCENT_*
  uint8_t accent_custom;  // GColor8 .argb (one byte per color)
  uint8_t hour_zero_ten;  // digital only: show hour 0 as "10"
  // Added in version 4:
  uint8_t font;           // FONT_*
  uint8_t dial;           // DIAL_*
  // Added in version 5:
  uint8_t overlap;        // OVERLAP_*
  // Added in version 6:
  uint8_t day_band;       // SHOW_*: sunrise and sunset (see sun_visible)
} Settings;

static Settings s_settings;

static void settings_defaults(Settings *s) {
  *s = (Settings) {
    .version = SETTINGS_VERSION,
    .style = STYLE_ANALOG,
    .seconds = SHOW_ON_FLICK,
    .normal_time = SHOW_ON_FLICK,
    .date = SHOW_ALWAYS,
    .accent = ACCENT_RED,
    .accent_custom = GColorVividCeruleanARGB8,
    .hour_zero_ten = 0,
    .font = FONT_DEFAULT,
    .dial = DIAL_DEFAULT,
    .overlap = OVERLAP_KNOCKOUT,
    .day_band = SHOW_NEVER,
  };
}

// Start from the defaults and only use what is stored if it is complete and
// written by a version we know. persist_read_data() returns the number of
// bytes it read, or a negative error code if nothing is stored, so one size
// check covers "missing", "too short" and "wrong size".
static void settings_load(void) {
  settings_defaults(&s_settings);
  Settings stored;
  int n = persist_read_data(SETTINGS_KEY, &stored, sizeof(stored));
  if (n == (int)sizeof(stored) && stored.version == SETTINGS_VERSION) {
    s_settings = stored;
  } else if ((n == SETTINGS_V3_SIZE && stored.version == 3) || (n == SETTINGS_V4_SIZE && stored.version == 4) ||
             (n == SETTINGS_V5_SIZE && stored.version == 5)) {
    // Saved by an older version: keep the settings it had. The ones added
    // since (font and dial in version 4, overlap in 5, day band in 6) keep
    // their defaults, as on the settings page, which never saved them either.
    memcpy(&s_settings, &stored, n);  // copy the first n bytes
    s_settings.version = SETTINGS_VERSION;
  }
  // Saved data could be damaged. font must be checked: it is used as an
  // array index, and reading past the end of an array is a memory bug.
  // Every other setting is only compared with ==, where an odd value just
  // means "none of these"; the newer ones are put back to their defaults
  // anyway, so the face looks as the settings page says.
  if (s_settings.font >= FONT_COUNT) {
    s_settings.font = FONT_DEFAULT;  // would index past FAMILIES
  }
  if (s_settings.dial > DIAL_SQUARE) {
    s_settings.dial = DIAL_DEFAULT;
  }
  if (s_settings.overlap > OVERLAP_KNOCKOUT) {
    s_settings.overlap = OVERLAP_KNOCKOUT;
  }
  if (s_settings.day_band > SHOW_ALWAYS) {
    s_settings.day_band = SHOW_NEVER;
  }
}

static void settings_save(void) {
  persist_write_data(SETTINGS_KEY, &s_settings, sizeof(s_settings));
}

// ---------------------------------------------------------------------------
// Colors
// ---------------------------------------------------------------------------
// Presets picked from the 64-color Pebble palette to sit close to the
// Pebble Time 2 strap colors (white, gray, red, blue).
// PBL_IF_COLOR_ELSE(a, b) is `a` on color watches and `b` on black & white.

#define COLOR_BG    GColorBlack
#define COLOR_MAIN  GColorWhite
#define COLOR_SUB   PBL_IF_COLOR_ELSE(GColorLightGray, GColorWhite)
#define COLOR_TRACK PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack)
#define COLOR_TICK  PBL_IF_COLOR_ELSE(GColorDarkGray, GColorWhite)

static GColor accent_color(void) {
#if defined(PBL_COLOR)
  switch (s_settings.accent) {
    case ACCENT_WHITE: return GColorWhite;
    case ACCENT_RED:   return GColorRed;
    case ACCENT_BLUE:  return GColorBlueMoon;
    case ACCENT_CUSTOM: {
      GColor c = (GColor) { .argb = s_settings.accent_custom };
      // Black would vanish on the black background.
      return gcolor_equal(c, GColorBlack) ? GColorWhite : c;
    }
    case ACCENT_GRAY:
    default:           return GColorLightGray;
  }
#else
  return GColorWhite;
#endif
}

// ---------------------------------------------------------------------------
// Time math
// ---------------------------------------------------------------------------
// A day has 86,400,000 ms and 100,000 decimal seconds, so one decimal second
// is exactly 864 ms. Working in whole milliseconds keeps every step exact.

#define MS_PER_DEC_SECOND 864u     // 86,400,000 ms / 100,000
#define MS_PER_DEC_MINUTE 86400u   // 100 decimal seconds

typedef struct {
  uint32_t ds;  // decimal seconds since local midnight, 0 .. 99,999
  int h;        // 0 .. 9
  int m;        // 0 .. 99
  int s;        // 0 .. 99
} DecimalTime;

// Seconds since midnight of a broken-down time (struct tm: hour, minute,
// weekday, ... as separate fields), 0 .. 86,399. tm_sec can be 60 during a
// leap second; 23:59:60 counts as 23:59:59 so the result stays in the day.
static uint32_t secs_of_day(const struct tm *t) {
  const uint32_t secs = (uint32_t)t->tm_hour * 3600u + (uint32_t)t->tm_min * 60u + (uint32_t)t->tm_sec;
  return secs < 86400u ? secs : 86399u;
}

// Milliseconds since local midnight, 0 .. 86,399,999. If out_tm is not
// NULL, the broken-down local time is copied into *out_tm as well.
static uint32_t local_ms_of_day(struct tm *out_tm) {
  time_t t;
  uint16_t ms;
  time_ms(&t, &ms);  // SDK 3+: t is UTC seconds, ms is the 0..999 remainder
  // localtime() applies the watch's time zone. It returns a pointer to one
  // shared struct that the next call overwrites, so we copy it out. On Pebble
  // it never returns NULL.
  const struct tm *lt = localtime(&t);
  if (out_tm) {
    *out_tm = *lt;
  }
  return secs_of_day(lt) * 1000u + ms;
}

// Split "decimal seconds since midnight" into H:MM:SS with / (divide) and
// % (remainder): 54,321 -> h 5, m 43, s 21.
static DecimalTime to_decimal(uint32_t ms_of_day) {
  DecimalTime d;
  d.ds = ms_of_day / MS_PER_DEC_SECOND;
  d.h = (int)(d.ds / 10000u);
  d.m = (int)((d.ds / 100u) % 100u);
  d.s = (int)(d.ds % 100u);
  return d;
}

// Angles on the dial are fixed-point: TRIG_MAX_ANGLE (65,536) is a full
// turn, 0 is straight up, and they go clockwise. This is where the hour hand
// points at ds decimal seconds since midnight: ds / 100,000 of a turn. The
// fraction 65,536 / 100,000 reduces to 4096 / 6250, which keeps ds * 4096
// (at most ~410 million) inside 32 bits.
static int32_t ds_angle(uint32_t ds) {
  return (int32_t)(ds * 4096u / 6250u);
}

// ---------------------------------------------------------------------------
// Sunrise and sunset (the day band and the digital face's sun row)
// ---------------------------------------------------------------------------
// Unless the Sunrise and sunset setting is Never, the phone sends today's
// sunrise and sunset for the first location in the Weather section of the
// Pebble app (see src/pkjs/index.js), as Unix times: seconds since 1970 in
// UTC. They are saved, so they show as soon as the face starts, and stay
// about right for a day or two without the phone: the sun's times move only
// a few minutes a day.

#define SUN_KEY 2  // saved under this key, next to the settings

typedef struct {
  int32_t rise;  // Unix time; 0 until the phone has sent one
  int32_t set;
} SunTimes;

static SunTimes s_sun;

static void sun_load(void) {
  if (persist_read_data(SUN_KEY, &s_sun, sizeof(s_sun)) != (int)sizeof(s_sun)) {
    s_sun = (SunTimes) { 0, 0 };
  }
}

static bool sun_known(void) {
  return s_sun.rise > 0 && s_sun.set > 0;
}

// Where Unix time t falls in the day on the watch's clock, in decimal seconds
// since midnight (0 .. 99,999): where the hour hand points at that moment.
// The conversion uses the watch's time zone, as the hands do.
// 86,400 s = 100,000 decimal seconds, and 100,000 / 86,400 reduces to 125 / 108.
static uint32_t sun_ds(int32_t unix_time) {
  const time_t t = unix_time;
  return secs_of_day(localtime(&t)) * 125u / 108u;  // at most ~10.8 million before dividing
}

// ---------------------------------------------------------------------------
// Visibility (never / on wrist flick / always)
// ---------------------------------------------------------------------------

static time_t s_flick_until;  // wall-clock second when the flick window ends

// The second test matters when the watch's clock is set back while the
// window is open: without it the window would stay open, and the face keep
// redrawing every decimal second, until the clock caught up again.
static bool flick_active(void) {
  const time_t now = time(NULL);
  return now < s_flick_until && s_flick_until - now <= FLICK_DURATION_S;
}

static bool is_visible(uint8_t mode) {
  return mode == SHOW_ALWAYS || (mode == SHOW_ON_FLICK && flick_active());
}

// Sunrise and sunset: the times on the digital face follow the setting like
// the date does. On the dial, the settings page only offers Off and Day band
// (Always), so there anything but Never shows the band, also "On wrist flick"
// chosen for the digital face.
static bool sun_visible(void) {
  return s_settings.style == STYLE_ANALOG ? s_settings.day_band != SHOW_NEVER : is_visible(s_settings.day_band);
}

static bool uses_flick(void) {
  return s_settings.seconds == SHOW_ON_FLICK || s_settings.normal_time == SHOW_ON_FLICK ||
         s_settings.date == SHOW_ON_FLICK ||
         (s_settings.style == STYLE_DIGITAL && s_settings.day_band == SHOW_ON_FLICK);
}

// ---------------------------------------------------------------------------
// Fonts
// ---------------------------------------------------------------------------
// Only the system fonts built into the watch are used, so the app ships no
// font files. A font family sets all text: the decimal time, the date, the
// normal time and the dial numerals. The default keeps the original look:
// LECO for the time and numerals, and Gothic for the date and normal time,
// because LECO has digits only.

// The LECO 60 font exists in Pebble Time 2 and Round 2 firmware only. A font
// key is just the resource name as text, so an older SDK header that lacks it
// can be filled in.
#if LARGE_SCREEN && !defined(FONT_KEY_LECO_60_NUMBERS_AM_PM)
#define FONT_KEY_LECO_60_NUMBERS_AM_PM "RESOURCE_ID_LECO_60_NUMBERS_AM_PM"
#endif

// Metrics measured from the system .pbf files (PebbleOS resources):
//   ink_top  where the digits' ink starts below the top of the text box
//   line_h   font height, which is also the height of the text box
//   digit_w  advance of the widest digit
//   colon_w  advance of ':'
// The width of the date depends on the watch's language, so it is measured
// on the watch instead (dial_text_width).
typedef struct {
  const char *key;
  int8_t ink_top;
  uint8_t line_h;
  uint8_t digit_w;
  uint8_t colon_w;
} FontMetrics;

static const FontMetrics F_GOTHIC_18      = { FONT_KEY_GOTHIC_18,              7, 18,  7,  3 };
static const FontMetrics F_GOTHIC_24_BOLD = { FONT_KEY_GOTHIC_24_BOLD,        10, 24, 10,  4 };
static const FontMetrics F_LECO_20_BOLD   = { FONT_KEY_LECO_20_BOLD_NUMBERS,   6, 20, 13,  6 };
static const FontMetrics F_LECO_28_LIGHT  = { FONT_KEY_LECO_28_LIGHT_NUMBERS,  8, 28, 18,  8 };
static const FontMetrics F_LECO_32_BOLD   = { FONT_KEY_LECO_32_BOLD_NUMBERS,  10, 32, 20,  9 };
static const FontMetrics F_LECO_36_BOLD   = { FONT_KEY_LECO_36_BOLD_NUMBERS,  11, 36, 23, 10 };
static const FontMetrics F_LECO_38_BOLD   = { FONT_KEY_LECO_38_BOLD_NUMBERS,  11, 38, 24, 11 };
static const FontMetrics F_LECO_42        = { FONT_KEY_LECO_42_NUMBERS,       13, 42, 26, 12 };
#if LARGE_SCREEN
static const FontMetrics F_LECO_60        = { FONT_KEY_LECO_60_NUMBERS_AM_PM, 18, 60, 37, 16 };
static const FontMetrics F_GOTHIC_24      = { FONT_KEY_GOTHIC_24,             10, 24,  9,  4 };
static const FontMetrics F_GOTHIC_28_BOLD = { FONT_KEY_GOTHIC_28_BOLD,        10, 28, 11,  5 };
static const FontMetrics F_ROBOTO_21      = { FONT_KEY_ROBOTO_CONDENSED_21,    6, 21, 10,  5 };
static const FontMetrics F_ROBOTO_49      = { FONT_KEY_ROBOTO_BOLD_SUBSET_49, 14, 49, 28, 14 };
// Measured in the emulator (text layout advances, ink from a screenshot).
static const FontMetrics F_BITHAM_42_BOLD = { FONT_KEY_BITHAM_42_BOLD,        12, 42, 29, 10 };
#endif

// Sizes for the decimal time on the digital display, largest first, ending
// in NULL: pick_time_font() takes the first that fits.
static const FontMetrics *const TIME_LECO[] = {
#if LARGE_SCREEN
  &F_LECO_60,
#endif
  &F_LECO_42, &F_LECO_38_BOLD, &F_LECO_36_BOLD, &F_LECO_32_BOLD, &F_LECO_28_LIGHT, &F_LECO_20_BOLD, NULL,
};
#if LARGE_SCREEN
// Gothic stops at 28 px, so the Gothic family's time uses Bitham 42 Bold,
// the largest sans-serif system font (digits only), where it fits.
static const FontMetrics *const TIME_GOTHIC[] = { &F_BITHAM_42_BOLD, &F_GOTHIC_28_BOLD, NULL };
static const FontMetrics *const TIME_ROBOTO[] = { &F_ROBOTO_49, &F_ROBOTO_21, NULL };
#endif

// Where each dial numeral goes. The dial places a numeral by its ink, not its
// text box, and the SDK can't tell where a glyph's ink is, so it was measured
// in the emulator by tools/numeral_metrics.py:
//   ink_x, ink_y  the center of the label's ink in its left-aligned text box,
//                 in half pixels
//   reach         from the inner end of the label's hour mark to that ink
//                 center, so the outline of every numeral keeps the same
//                 distance to its mark: 4 px on large dials, 3 px on small
// Labels in DIAL_LABELS order: 10, 1, 2 .. 9. Each always sits at the same
// angle, which is what makes one table right for every dial.
typedef struct {
  const FontMetrics *font;
  int8_t ink_x[10];
  int8_t ink_y[10];
  uint8_t reach[10];
} DialNumerals;

// BEGIN numeral placement (generated by tools/numeral_metrics.py; do not edit)
static const DialNumerals N_LECO_20 = {
  &F_LECO_20_BOLD,
  { 23, 11, 12, 12, 12, 12, 12, 12, 12, 12 },  // ink_x
  { 26, 26, 26, 26, 26, 26, 26, 26, 26, 26 },  // ink_y
  { 12, 10, 10, 10, 13, 12, 13,  7, 10, 13 },  // reach
};
static const DialNumerals N_LECO_28 = {
  &F_LECO_28_LIGHT,
  { 33, 16, 18, 18, 18, 18, 18, 16, 18, 18 },  // ink_x
  { 36, 36, 36, 36, 36, 36, 36, 36, 36, 36 },  // ink_y
  { 16, 12, 14, 14, 18, 16, 18,  8, 14, 18 },  // reach
};
#if LARGE_SCREEN
static const DialNumerals N_GOTHIC_24 = {
  &F_GOTHIC_24_BOLD,
  { 22, 12, 10, 10, 11, 10, 10, 10, 10, 10 },  // ink_x
  { 34, 34, 34, 34, 34, 34, 34, 34, 34, 34 },  // ink_y
  { 12, 10,  9,  9, 11, 12, 11,  8,  9, 11 },  // reach
};
static const DialNumerals N_GOTHIC_28 = {
  &F_GOTHIC_28_BOLD,
  { 23, 11, 11, 11, 12, 11, 11, 11, 11, 11 },  // ink_x
  { 38, 38, 38, 38, 38, 38, 38, 38, 38, 38 },  // ink_y
  { 15, 13, 11, 11, 14, 15, 14, 10, 11, 14 },  // reach
};
static const DialNumerals N_ROBOTO_21_S = {
  &F_ROBOTO_21,
  { 21,  9, 11, 10, 11, 11, 10, 10, 10, 10 },  // ink_x
  { 27, 27, 27, 27, 27, 27, 27, 27, 27, 27 },  // ink_y
  { 12, 12,  9,  9, 12, 12, 11,  8,  8, 12 },  // reach
};
static const DialNumerals N_ROBOTO_21_L = {
  &F_ROBOTO_21,
  { 21,  9, 11, 10, 11, 11, 10, 10, 10, 10 },  // ink_x
  { 27, 27, 27, 27, 27, 27, 27, 27, 27, 27 },  // ink_y
  { 14, 13, 10, 11, 13, 14, 12,  9, 10, 13 },  // reach
};
#endif
// END numeral placement

// The fonts of one family. [0] is for small dials and screens (and for the
// dial while a Timeline Quick View shrinks it), [1] for large ones.
typedef struct {
  const FontMetrics *const *time;  // decimal time on the digital display
  const DialNumerals *numerals[2]; // dial numerals
  const FontMetrics *text[2];      // date and normal time
} FontFamily;

// Indexed by FONT_*; the values must match the Font options in config.js.
static const FontFamily FAMILIES[FONT_COUNT] = {
  // FONT_DEFAULT
  { TIME_LECO,   { &N_LECO_20,     &N_LECO_28     }, { &F_GOTHIC_18, &F_GOTHIC_24_BOLD } },
#if LARGE_SCREEN
  // FONT_GOTHIC: bold time and numerals; regular date and normal time, so the time stands out.
  { TIME_GOTHIC, { &N_GOTHIC_24,   &N_GOTHIC_28   }, { &F_GOTHIC_18, &F_GOTHIC_24 } },
  // FONT_ROBOTO: Roboto Bold has digits only, so everything but the time is Roboto Condensed.
  { TIME_ROBOTO, { &N_ROBOTO_21_S, &N_ROBOTO_21_L }, { &F_ROBOTO_21, &F_ROBOTO_21 } },
#endif
};

static const FontFamily *font_family(void) {
  return &FAMILIES[s_settings.font];  // settings_load/inbox_received keep it < FONT_COUNT
}

// Height of the digits' ink.
static int font_ink(const FontMetrics *f) {
  return f->line_h - f->ink_top;
}

// Width of "H:MM" / "H:MM:SS" with 1 or 2 hour digits.
static int big_text_width(const FontMetrics *f, int hour_digits, bool with_seconds) {
  int digits = hour_digits + 2 + (with_seconds ? 2 : 0);
  int colons = with_seconds ? 2 : 1;
  return digits * f->digit_w + colons * f->colon_w;
}

// The largest of the family's time sizes that fits; the smallest if none does.
static const FontMetrics *pick_time_font(const FontFamily *fam, int max_width, int hour_digits,
                                         bool with_seconds) {
  const FontMetrics *const *size = fam->time;
  while (size[1] && big_text_width(*size, hour_digits, with_seconds) > max_width) {
    size++;
  }
  return *size;
}

// ---------------------------------------------------------------------------
// State
// ---------------------------------------------------------------------------
// These are created in init()/window_load() and destroyed in
// window_unload()/deinit(). The callbacks below only run in between, so the
// pointers are always valid when they are used.

static Window *s_window;
static Layer *s_canvas;
static AppTimer *s_timer;     // NULL when no timer is pending
static bool s_tap_subscribed;

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------
// GRect(x, y, w, h) is a rectangle; GPoint(x, y) a point. y grows downward.
// GContext *ctx is the drawing context the system hands to the update proc:
// we set colors on it, then draw shapes and text with it.

// Draw text so that its ink (not its padded text box) starts at ink_y.
static void draw_small(GContext *ctx, const char *text, const FontMetrics *f, int x, int w, int ink_y) {
  graphics_draw_text(ctx, text, fonts_get_system_font(f->key),
                     GRect(x, ink_y - f->ink_top, w, f->line_h + 4),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
}

// Fixed-width cells per character so digits don't jiggle as they change.
static void draw_big(GContext *ctx, const char *text, const FontMetrics *f, int center_x, int ink_y) {
  // A C string is a run of chars ending in '\0'; `*c` is false at the end.
  int total = 0;
  for (const char *c = text; *c; c++) {
    total += (*c == ':') ? f->colon_w : f->digit_w;
  }
  GFont font = fonts_get_system_font(f->key);
  int x = center_x - total / 2;
  char glyph[2] = { 0, 0 };  // one character + the terminating '\0'
  for (const char *c = text; *c; c++) {
    int cell = (*c == ':') ? f->colon_w : f->digit_w;
    glyph[0] = *c;
    // Box a little wider than the cell so the glyph never wraps; centered on the cell.
    graphics_draw_text(ctx, glyph, font, GRect(x - 4, ink_y - f->ink_top, cell + 8, f->line_h + 4),
                       GTextOverflowModeFill, GTextAlignmentCenter, NULL);
    x += cell;
  }
}

// The digital display shows the day's progress around the edge of the
// screen, in ten sections, one per decimal hour, clockwise from midnight at
// the top: a frame on rectangular screens, a ring on round ones.

#if !defined(PBL_ROUND)
// Length of a frame of thickness t along the inside of rectangle o, measured
// along its center line.
static int frame_length(GRect o, int t) {
  return 2 * (o.size.w + o.size.h) - 4 * t;
}

// Fill the part of that frame from `from` to `to` along its length,
// clockwise from the top center. The frame is five straight runs: top right,
// right, bottom, left, top left. The runs that end in a corner include its
// square, so every pixel belongs to exactly one run.
static void fill_frame_span(GContext *ctx, GRect o, int t, int from, int to) {
  const int left = o.origin.x, top = o.origin.y;
  const int right = left + o.size.w, bottom = top + o.size.h, cx = left + o.size.w / 2;
  const int len[5] = { right - cx, o.size.h - t, o.size.w - t, o.size.h - 2 * t, cx - left };
  int start = 0;  // where the current run starts along the frame
  for (int i = 0; i < 5; i++) {
    // The part of this run to fill: from a to z, measured from its start.
    const int a = imax(from - start, 0);
    const int z = imin(to - start, len[i]);
    if (z > a) {
      GRect r;
      switch (i) {
        case 0:  r = GRect(cx + a, top, z - a, t); break;              // rightward
        case 1:  r = GRect(right - t, top + t + a, t, z - a); break;   // down
        case 2:  r = GRect(right - t - z, bottom - t, z - a, t); break; // leftward
        case 3:  r = GRect(left, bottom - t - z, t, z - a); break;     // up
        default: r = GRect(left + a, top, z - a, t); break;           // rightward
      }
      graphics_fill_rect(ctx, r, 0, GCornerNone);
    }
    start += len[i];
  }
}

// Rectangular screens: a frame of thickness t just inside the screen edge.
static void draw_day_frame(GContext *ctx, GRect bounds, uint32_t ds, int t, GColor accent) {
  const GRect o = grect_inset(bounds, GEdgeInsets(2));
  const int len = frame_length(o, t);
  const int done = (int)(ds * (uint32_t)len / 100000u);  // at most ~10^8: fits 32 bits
  const int gap = t / 2;                                 // between sections
#if defined(PBL_BW)
  // Black & white has no gray: the rest of the day is a thin line along the
  // middle of the frame instead.
  const GRect mid = grect_inset(o, GEdgeInsets(t / 2));
  const int mid_len = frame_length(mid, 1);
#else
  // An accent as dark as the track would disappear: use a light track then.
  const GColor track = gcolor_equal(accent, COLOR_TRACK) ? GColorLightGray : COLOR_TRACK;
#endif
  for (int i = 0; i < 10; i++) {
    const int from = i * len / 10 + gap / 2;
    const int to = (i + 1) * len / 10 - (gap - gap / 2);
#if defined(PBL_BW)
    graphics_context_set_fill_color(ctx, COLOR_MAIN);
    fill_frame_span(ctx, mid, 1, from * mid_len / len, to * mid_len / len);
#else
    graphics_context_set_fill_color(ctx, track);
    fill_frame_span(ctx, o, t, from, to);
#endif
    if (done > from) {
      graphics_context_set_fill_color(ctx, accent);
      fill_frame_span(ctx, o, t, from, imin(done, to));
    }
  }
}

#else
// Round screens: the same idea as a ring around the edge, midnight at the
// top, filled as far as the hour hand would point (ds_angle).
static void draw_day_ring(GContext *ctx, GRect bounds, uint32_t ds, uint16_t thickness, GColor accent) {
  const GRect r = grect_inset(bounds, GEdgeInsets(2));
  const int32_t end = ds_angle(ds);
  const GColor track = gcolor_equal(accent, COLOR_TRACK) ? GColorLightGray : COLOR_TRACK;

  graphics_context_set_fill_color(ctx, track);
  graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, thickness, 0, TRIG_MAX_ANGLE);
  if (end > 0) {
    graphics_context_set_fill_color(ctx, accent);
    graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, thickness, 0, end);
  }

  // Cut small gaps at each decimal hour by painting background over the ring.
  const int32_t half_gap = DEG_TO_TRIGANGLE(1);
  graphics_context_set_fill_color(ctx, COLOR_BG);
  // The midnight gap straddles angle 0, so it is drawn as two slivers.
  graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, thickness, 0, half_gap);
  graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, thickness, TRIG_MAX_ANGLE - half_gap, TRIG_MAX_ANGLE);
  for (int i = 1; i < 10; i++) {
    int32_t a = (int32_t)i * TRIG_MAX_ANGLE / 10;
    graphics_fill_radial(ctx, r, GOvalScaleModeFitCircle, thickness, a - half_gap, a + half_gap);
  }
}
#endif

// Ordinary time as "22:39" or "10:39"; returns a pointer into buf.
static const char *format_normal_time(char *buf, size_t size, const struct tm *lt) {
  const bool h24 = clock_is_24h_style();  // the watch's 12h / 24h setting
  format_time(buf, size, h24 ? "%H:%M" : "%I:%M", lt);
  // 12-hour "09:41" -> "9:41": skip the first character by returning buf + 1.
  return (!h24 && buf[0] == '0') ? buf + 1 : buf;
}

// What to draw this frame.
typedef struct {
  bool seconds;
  bool normal_time;
  bool date;
  bool sun;  // sunrise and sunset (day band or sun row): shown, and known
  GColor accent;
} Frame;

// The hour as the digital display shows it: 0 or, with "10" chosen for the
// first hour of the day, 10.
static int display_hour(int h) {
  return (s_settings.hour_zero_ten && h == 0) ? 10 : h;
}

// ---------------------------------------------------------------------------
// Analog dial
// ---------------------------------------------------------------------------
//
// Like the clocks of 1793: ten hours around the dial with 10 at the top.
//   hour hand    one turn per day          (100,000 decimal seconds)
//   minute hand  one turn per decimal hour (10,000 decimal seconds, 2 h 24 min)
//   second hand  one turn per decimal minute (100 decimal seconds, 86.4 s)
// The 100 ticks are decimal minutes; every tenth is an hour.

// The point `radius` pixels from c in direction `angle` (0 = straight up,
// clockwise). sin_lookup()/cos_lookup() return -TRIG_MAX_RATIO..TRIG_MAX_RATIO
// for -1..1, so multiply first and divide by TRIG_MAX_RATIO last.
static GPoint polar(GPoint c, int32_t angle, int radius) {
  return GPoint(c.x + (int16_t)(sin_lookup(angle) * radius / TRIG_MAX_RATIO),
                c.y - (int16_t)(cos_lookup(angle) * radius / TRIG_MAX_RATIO));
}

static void draw_hand(GContext *ctx, GPoint c, int32_t angle, int length, int tail, uint8_t width, GColor color) {
  graphics_context_set_stroke_color(ctx, color);
  graphics_context_set_stroke_width(ctx, width);
  graphics_draw_line(ctx, polar(c, angle + TRIG_MAX_ANGLE / 2, tail), polar(c, angle, length));
}

// Hour labels clockwise from the top: ten texts of up to 2 characters + '\0'.
// Constant text, so nothing needs formatting each frame.
static const char DIAL_LABELS[10][3] = { "10", "1", "2", "3", "4", "5", "6", "7", "8", "9" };

// The date on the dial, "Wed 31", in the watch's language (see init).
#define DIAL_DATE_FORMAT "%a %d"

#if !defined(PBL_ROUND)
// Square dial. Along the ray at `angle`, the edge of a square with half-side
// `half` is half / max(|sin|, |cos|) away from the center: `half` straight up,
// half * 1.41 toward a corner. max(|sin|, |cos|) is never below 0.7, so the
// division is safe.
static int square_reach(int32_t angle, int half) {
  const int32_t s = iabs(sin_lookup(angle));
  const int32_t co = iabs(cos_lookup(angle));
  return (int)(half * TRIG_MAX_RATIO / (s > co ? s : co));
}

#endif

// Distance from the dial center to the outer end of the mark at `angle`: the
// dial's edge. On the square dial (the same half-side r) that edge is
// further out toward the corners, and a mark is pulled in by half its width
// so a wide mark's rounded end stays inside the square.
static int mark_outer(int32_t angle, int r, int width) {
#if !defined(PBL_ROUND)
  if (s_settings.dial == DIAL_SQUARE) {
    return square_reach(angle, r) - width / 2;
  }
#endif
  return r;
}

#if !defined(PBL_ROUND)
// Square dial: the numerals form a square ring, like the chapter ring of a
// Cartier Tank or Santos. The 10 and the 5 keep their place; every other
// numeral goes where the line from the center through its hour mark meets
// the ring: 9 and 1 in the row of the 10, 4 and 6 in the row of the 5, and
// 2, 3, 7 and 8 in columns as far from the center as the 10.
// x2, y2: ink centers on the screen, in half pixels. The arrays are the
// caller's (see "int a[10]" at the top), so this moves the numerals in place.
static void square_ring(GPoint c, int x2[10], int y2[10]) {
  const int up = 2 * c.y - y2[0];    // center to the row of the 10
  const int down = y2[5] - 2 * c.y;  // center to the row of the 5
  for (int h = 0; h < 10; h++) {
    const int32_t a = (int32_t)h * TRIG_MAX_ANGLE / 10;
    const int32_t s = sin_lookup(a), co = cos_lookup(a);
    if (iabs(co) > iabs(s)) {  // nearer the top or bottom: a row
      const int dy = co > 0 ? up : down;
      y2[h] = 2 * c.y + (co > 0 ? -dy : dy);
      x2[h] = 2 * c.x + div_round(dy * s, iabs(co));
    } else {                   // nearer a side: a column
      x2[h] = 2 * c.x + (s > 0 ? up : -up);
      y2[h] = 2 * c.y - div_round(up * co, iabs(s));
    }
  }
}
#endif

// Width in pixels of text drawn in font, on one line.
static int text_width(const char *text, GFont font) {
  return graphics_text_layout_get_content_size(text, font, GRect(0, 0, 400, 100),
                                               GTextOverflowModeFill, GTextAlignmentLeft).w;
}

#if LARGE_SCREEN

// The widest text that goes above or below the dial center in font f: the
// date (DIAL_DATE_FORMAT, as "Wed 31") in the watch's language, or the
// normal time. Day names differ in length between languages, so this is
// measured: the widest day name with the widest day of the month, and the
// normal time in the widest digit. That takes about 50 text layouts, so it is
// done once per font; the language only changes when the face restarts. The
// dial uses at most two text fonts at a time (normal size and the size for a
// Timeline Quick View), so two are remembered.
static int dial_text_width(const FontMetrics *f) {
  // The remembered fonts and widths. `static`: they keep their values from
  // one call to the next (and start out as NULL and 0).
  static const FontMetrics *s_font[2];
  static int s_width[2];
  static int s_next;  // which entry to replace next
  for (int i = 0; i < 2; i++) {
    if (s_font[i] == f) {
      return s_width[i];
    }
  }

  GFont font = fonts_get_system_font(f->key);
  char text[24];
  // A made-up date: strftime only reads the fields the format asks for.
  struct tm t = { .tm_mday = 1 };
  int widest = -1, wday = 0, mday = 1, digit = 0;
  for (int i = 0; i < 7; i++) {
    t.tm_wday = i;
    format_time(text, sizeof(text), "%a", &t);
    const int w = text_width(text, font);
    if (w > widest) { widest = w; wday = i; }
  }
  widest = -1;
  for (int i = 1; i <= 31; i++) {
    t.tm_mday = i;
    format_time(text, sizeof(text), "%d", &t);
    const int w = text_width(text, font);
    if (w > widest) { widest = w; mday = i; }
  }
  t.tm_wday = wday;
  t.tm_mday = mday;
  format_time(text, sizeof(text), DIAL_DATE_FORMAT, &t);
  const int date_w = text_width(text, font);

  widest = -1;
  for (int i = 0; i < 10; i++) {
    const char one[2] = { (char)('0' + i), '\0' };
    const int w = text_width(one, font);
    if (w > widest) { widest = w; digit = i; }
  }
  const char d = (char)('0' + digit);
  const char normal[6] = { d, d, ':', d, d, '\0' };
  const int normal_w = text_width(normal, font);

  const int width = imax(date_w, normal_w);
  s_font[s_next] = f;
  s_width[s_next] = width;
  s_next = 1 - s_next;  // 0 -> 1 -> 0 ...: replace the older entry next time
  return width;
}

// Distance from the dial center to the middle of the date (above) and of the
// normal time (below): 2/5 of the radius, or nearer the center where needed
// to stay 4 px clear of every numeral (letters such as W and d reach above
// the digits), but not over the center cap of radius cap. 0 if no distance
// works; the text is then left out.
// x2, y2 hold the numerals' ink centers on the screen in half pixels, c the
// dial center. The text box, as wide as the widest date or normal time, is
// tested against all ten numerals. On both dials the numerals below mirror
// those above with labels no wider, so this covers the normal time too.
static int dial_text_offset(int r, GPoint c, const int x2[10], const int y2[10], const FontMetrics *nf,
                            const FontMetrics *tf, int cap) {
  const int half_w = dial_text_width(tf) / 2 + 4;
  const int half_h = font_ink(tf) / 2 + 4;
  const int n_half_h = font_ink(nf) / 2;
  for (int off = r * 2 / 5; off >= cap + half_h; off--) {
    bool clear = true;
    for (int h = 0; h < 10 && clear; h++) {
      const int n_half_w = (int)strlen(DIAL_LABELS[h]) * nf->digit_w / 2;
      if (iabs(x2[h] / 2 - c.x) < half_w + n_half_w && iabs(y2[h] / 2 - c.y + off) < half_h + n_half_h) {
        clear = false;
      }
    }
    if (clear) {
      return off;
    }
  }
  return 0;
}
#endif

// ---------------------------------------------------------------------------
// Day band
// ---------------------------------------------------------------------------
// The edge of the dial is light between sunrise and sunset: the part the hour
// hand sweeps while the sun is up. The ticks on the band turn dark; the
// numerals, text and hands stay as they are. The colors are from the
// 64-color palette; black & white watches get a white band with black ticks.

#define COLOR_DAY          PBL_IF_COLOR_ELSE(GColorPastelYellow, GColorWhite)
#define COLOR_DAY_TICK     PBL_IF_COLOR_ELSE(GColorLightGray, GColorBlack)  // minute ticks on the band
#define COLOR_DAY_TICK_SUB GColorBlack                                       // every fifth one

// The day on the dial, in decimal seconds: from `rise`, `span` long clockwise.
typedef struct {
  bool on;
  uint32_t rise;
  uint32_t span;
} DayBand;

static DayBand day_band(bool on) {
  DayBand day = { .on = false };
  if (on) {
    day.rise = sun_ds(s_sun.rise);
    // % 100,000: a sunset "before" the sunrise means a day across midnight.
    day.span = (sun_ds(s_sun.set) + 100000u - day.rise) % 100000u;
    day.on = day.span > 0;
  }
  return day;
}

// Whether the place on the dial for decimal seconds ds lies on the band.
static bool on_day_band(const DayBand *day, uint32_t ds) {
  return day->on && (ds + 100000u - day->rise) % 100000u < day->span;
}

// An hour mark on the band keeps the accent color, unless the accent is
// about as light as the band (white or a yellow) and would vanish on it.
static GColor day_hour_mark(GColor accent) {
#if defined(PBL_COLOR)
  return (accent.r == 3 && accent.g == 3) ? GColorBlack : accent;
#else
  return GColorBlack;  // the accent is white here
#endif
}

#if !defined(PBL_ROUND)
// The point at `angle` on the square of half-side `half` around c.
static GPoint square_point(GPoint c, int32_t angle, int half) {
  return polar(c, angle, square_reach(angle, half));
}

// Square dial: the band is the part of the square ring between half-sides
// inner and outer from angle a0 clockwise to a0 + span. It is filled as one
// polygon: along the outer square, through the corners on the way, and back
// along the inner one: at most 6 points on each square.
static void fill_day_square(GContext *ctx, GPoint c, int outer, int inner, int32_t a0, int32_t span) {
  // The corners clockwise from the top right, at 1/8, 3/8, 5/8 and 7/8 of a turn.
  static const int8_t CORNER[4][2] = { { 1, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 } };
  const int32_t eighth = TRIG_MAX_ANGLE / 8;
  // The first corner after a0 (4 is corner 0, a turn on) and how far past a0
  // it is; each next corner is a quarter turn further.
  const int first = (int)((a0 / eighth + 1) / 2);
  const int32_t first_at = (2 * first + 1) * eighth - a0;
  int corners = 0;
  while (corners < 4 && first_at + corners * (TRIG_MAX_ANGLE / 4) < span) {
    corners++;
  }
  const int32_t a1 = (a0 + span) % TRIG_MAX_ANGLE;

  // The polygon's corners in drawing order. `points[n++] = p` stores p at
  // index n, then adds 1 to n. 1 + 4 + 2 + 4 + 1 = 12 points at most, so
  // the array is never written past its end.
  GPoint points[12];
  int n = 0;
  points[n++] = square_point(c, a0, outer);
  for (int i = 0; i < corners; i++) {
    const int k = (first + i) % 4;
    points[n++] = GPoint(c.x + CORNER[k][0] * outer, c.y + CORNER[k][1] * outer);
  }
  points[n++] = square_point(c, a1, outer);
  points[n++] = square_point(c, a1, inner);
  for (int i = corners - 1; i >= 0; i--) {
    const int k = (first + i) % 4;
    points[n++] = GPoint(c.x + CORNER[k][0] * inner, c.y + CORNER[k][1] * inner);
  }
  points[n++] = square_point(c, a0, inner);

  // A GPath is a polygon the SDK can fill. It only points at our points
  // array, so it can live on the stack too, instead of being created with
  // gpath_create() (which allocates memory) and destroyed every frame.
  GPath path = { .num_points = (uint32_t)n, .points = points, .rotation = 0, .offset = GPointZero };
  gpath_draw_filled(ctx, &path);
}
#endif

// Round dial: the same band as part of a ring. graphics_fill_radial goes
// clockwise from its start angle to its end angle within one turn, so a band
// across midnight is filled in two parts.
static void fill_day_round(GContext *ctx, GPoint c, int outer, int inner, int32_t a0, int32_t span) {
  const GRect rect = GRect(c.x - outer, c.y - outer, 2 * outer, 2 * outer);
  const uint16_t thickness = (uint16_t)(outer - inner);
  const int32_t a1 = a0 + span;  // may be past a full turn
  graphics_fill_radial(ctx, rect, GOvalScaleModeFitCircle, thickness, a0, imin(a1, TRIG_MAX_ANGLE));
  if (a1 > TRIG_MAX_ANGLE) {
    graphics_fill_radial(ctx, rect, GOvalScaleModeFitCircle, thickness, 0, a1 - TRIG_MAX_ANGLE);
  }
}

// The band, from `outer` (the dial's edge) in to `inner`, both measured from
// the dial center c.
static void fill_day_band(GContext *ctx, const DayBand *day, GPoint c, int outer, int inner) {
  const int32_t a0 = ds_angle(day->rise);
  const int32_t span = ds_angle(day->span);
  graphics_context_set_fill_color(ctx, COLOR_DAY);
#if !defined(PBL_ROUND)
  if (s_settings.dial == DIAL_SQUARE) {
    fill_day_square(ctx, c, outer, inner, a0, span);
    return;
  }
#endif
  fill_day_round(ctx, c, outer, inner, a0, span);
}

// ---------------------------------------------------------------------------
// Sun row: sunrise and sunset on the digital face
// ---------------------------------------------------------------------------
// A row under the normal time: sunrise on the left and sunset on the right,
// each an icon and the time in decimal time. The watch has no sunrise or
// sunset icons an app can draw (the timeline's are for pins only), and its
// fonts have a sun (the emoji U+2600) but no arrows, so the icon is drawn
// here: half a sun with rays on the horizon, in the day band's yellow, and
// an arrow under it in the accent color, up for sunrise and down for sunset.

// An icon's measurements, in pixels.
typedef struct {
  uint8_t w;                // width, and the length of the horizon
  uint8_t sun_r;            // radius of the sun
  uint8_t ray_in, ray_out;  // where the rays start and end, from the sun's center
  uint8_t arrow_w, arrow_h;
} SunIcon;

// [0] next to Gothic 18 on the smaller watches, [1] next to the 21–24 px
// fonts of Time 2 and Round 2.
static const SunIcon SUN_ICONS[2] = {
  { 15, 3, 5, 7, 7, 4 },
  { 21, 5, 7, 10, 9, 5 },
};

// From the tops of the rays to the tip of the arrow, which is 2 px under
// the horizon.
static int sun_icon_h(const SunIcon *ic) {
  return ic->ray_out + 2 + ic->arrow_h;
}

// The icon with its left edge at x and the tops of its rays at y.
static void draw_sun_icon(GContext *ctx, const SunIcon *ic, int x, int y, bool rise, GColor accent) {
  const int horizon = y + ic->ray_out;
  const GPoint c = GPoint(x + ic->w / 2, horizon);  // the sun's center, on the horizon

  // A whole sun, with its lower half painted over again.
  graphics_context_set_fill_color(ctx, COLOR_DAY);
  graphics_fill_circle(ctx, c, ic->sun_r);
  graphics_context_set_fill_color(ctx, COLOR_BG);
  graphics_fill_rect(ctx, GRect(x, horizon, ic->w, ic->sun_r + 1), 0, GCornerNone);

  // Five rays fanning over the top, 38 degrees apart.
  graphics_context_set_stroke_color(ctx, COLOR_DAY);
  graphics_context_set_stroke_width(ctx, 1);
  for (int k = -2; k <= 2; k++) {
    const int32_t a = DEG_TO_TRIGANGLE(38 * k);
    graphics_draw_line(ctx, polar(c, a, ic->ray_in), polar(c, a, ic->ray_out));
  }
  graphics_context_set_stroke_color(ctx, COLOR_SUB);
  graphics_draw_line(ctx, GPoint(x, horizon), GPoint(x + ic->w - 1, horizon));

  // The arrow: a triangle under the horizon, its tip up or down. Like the
  // square day band, its GPath only points at the points on the stack.
  const int left = c.x - ic->arrow_w / 2, right = left + ic->arrow_w - 1;
  const int top = horizon + 2, bottom = top + ic->arrow_h - 1;
  const int base_y = rise ? bottom : top;
  GPoint points[3] = { GPoint(left, base_y), GPoint(right, base_y), GPoint(c.x, rise ? top : bottom) };
  GPath path = { .num_points = 3, .points = points, .rotation = 0, .offset = GPointZero };
  graphics_context_set_fill_color(ctx, accent);
  gpath_draw_filled(ctx, &path);
}

// Height of the sun row with text in font f: the icon reaches below the digits.
static int sun_row_h(const SunIcon *ic, const FontMetrics *f) {
  return imax(font_ink(f), sun_icon_h(ic));
}

// The row centered on cx, with the tops of the icons and of the digits' ink
// at y: sunrise, a space of `between` px, sunset.
static void draw_sun_row(GContext *ctx, const SunIcon *ic, const FontMetrics *f, int cx, int y, int between,
                         GColor accent) {
  GFont font = fonts_get_system_font(f->key);
  const int32_t times[2] = { s_sun.rise, s_sun.set };
  char text[2][8];  // longest is "10:99" = 5 characters + '\0'
  int text_w[2];
  int total = between;
  for (int i = 0; i < 2; i++) {
    const uint32_t ds = sun_ds(times[i]);
    snprintf(text[i], sizeof(text[i]), "%d:%02d", display_hour((int)(ds / 10000u)), (int)((ds / 100u) % 100u));
    text_w[i] = text_width(text[i], font);
    total += ic->w + 4 + text_w[i];
  }
  int x = cx - total / 2;
  graphics_context_set_text_color(ctx, COLOR_SUB);
  for (int i = 0; i < 2; i++) {
    draw_sun_icon(ctx, ic, x, y, i == 0, accent);
    x += ic->w + 4;
    // A few pixels to spare, so the text never wraps.
    graphics_draw_text(ctx, text[i], font, GRect(x, y - f->ink_top, text_w[i] + 4, f->line_h + 4),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
    x += text_w[i] + between;
  }
}

// ---------------------------------------------------------------------------
// Hands crossing the date and normal time
// ---------------------------------------------------------------------------
// The hands sweep over the date (above the center) and the normal time
// (below it). The Overlap setting chooses what that looks like:
//
//   OVERLAP_NONE      the hands are drawn over the text and hide it.
//   OVERLAP_KNOCKOUT  the text shows "through" the hands: where a hand
//                     crosses a letter, that bit of the letter is cut out of
//                     the hand in the background color. Everywhere else hand
//                     and text keep their own colors, like a difference
//                     blend: two light things overlapping turn dark.
//
// The SDK can't draw like that, so the knockout works on the pixels of the
// frame buffer (the screen image being drawn) directly.

// A line of text above or below the dial center.
typedef struct {
  const char *text;  // NULL: not shown
  int ink_y;         // where its ink starts, as for draw_small
} DialLine;

// Pixels of the captured frame buffer. On color watches a pixel is a byte, a
// GColor8 (2 bits each of alpha, red, green and blue). On black & white
// watches it is a bit, 1 for white, with the leftmost pixel in the lowest bit.
// row points at the first byte of one row of pixels.
//
// The bit operations, for pixel x of a black & white row:
//   x >> 3           x / 8: the byte that holds the pixel (8 pixels a byte)
//   x & 7            x % 8: which bit of that byte
//   1 << (x & 7)     a byte with only that bit set (a "mask")
//   b >> n & 1       bit n of b, as 0 or 1
//   b |= mask        set that bit to 1;  b &= ~mask  clear it to 0
//                    (~ flips every bit of the mask)
static uint8_t px_get(const uint8_t *row, int x, bool bw) {
  return bw ? (row[x >> 3] >> (x & 7)) & 1 : row[x];
}

static void px_set(uint8_t *row, int x, bool bw, uint8_t v) {
  if (!bw) {
    row[x] = v;
  } else if (v) {
    row[x >> 3] |= (uint8_t)(1 << (x & 7));
  } else {
    row[x >> 3] &= (uint8_t)~(1 << (x & 7));
  }
}

// One 2-bit channel of text faded toward the background by cov thirds.
static uint8_t fade(uint8_t text, uint8_t bg, int cov) {
  return (uint8_t)((text * (3 - cov) + bg * cov + 1) / 3);
}

// A letter pixel t with hand pixel h over it. How much of the pixel the hand
// covers (cov, 0 none .. 3 all) is how far h is from the background: in
// between on the smoothed edges of a hand. That much of t turns background.
static uint8_t knock(uint8_t t, uint8_t h, bool bw) {
  if (bw) {
    return h ? 0 : 1;  // a letter pixel is white; under a hand it turns black
  }
  // .r, .g and .b are the 2-bit channels (0..3) of the color byte.
  const GColor8 tc = { .argb = t }, hc = { .argb = h }, bg = COLOR_BG;
  const int cov = imax(iabs(hc.r - bg.r), imax(iabs(hc.g - bg.g), iabs(hc.b - bg.b)));
  // Pack the faded channels back into one byte: alpha 3 (opaque, 0xC0 is
  // binary 11000000), then red, green and blue, two bits each.
  return (uint8_t)(0xC0 | fade(tc.r, bg.r, cov) << 4 | fade(tc.g, bg.g, cov) << 2 | fade(tc.b, bg.b, cov));
}

// draw_small, knocked out of the hands that are already drawn under it:
//   1. Save the pixels of a box just around the text (hands and background)
//      and clear the box.
//   2. Draw the text on that clean background.
//   3. Put the saved pixels back: as they were outside the letters, faded to
//      the background inside them as far as a hand covered them.
// The box is only as wide as the text, so it never reaches the numerals.
// Frame buffer and layer coordinates are the same here: the canvas fills the
// window and a watch face's window is never moved.
//
// Memory safety: `saved` holds one byte per pixel of the box, row after row,
// so pixel (px, y) is saved[(y - box top) * box width + (px - box left)].
// Both loops only visit pixels that are inside the box and inside the
// screen (y0..y1, x0..x1), so that index always stays inside `saved`.
static void draw_knockout_text(GContext *ctx, const char *text, const FontMetrics *f, int x, int w, int ink_y,
                               GColor color) {
  const int tw = text_width(text, fonts_get_system_font(f->key));
  const GRect box = GRect(x + w / 2 - tw / 2 - 2, ink_y - f->ink_top, tw + 4, f->line_h + 4);
  graphics_context_set_text_color(ctx, color);

  // Direct access to the screen image. While we hold it, the SDK can't draw,
  // so it is released again before draw_small().
  GBitmap *fb = graphics_capture_frame_buffer(ctx);
  // malloc() borrows memory from the heap; it returns NULL if there isn't
  // enough. Every successful malloc() needs a free() once the memory is no
  // longer used, or it stays taken until the app exits (a "leak").
  uint8_t *saved = fb ? malloc(box.size.w * box.size.h) : NULL;
  if (!saved) {  // can't knock out: just draw the text over the hands
    if (fb) {
      graphics_release_frame_buffer(ctx, fb);
    }
    draw_small(ctx, text, f, x, w, ink_y);
    return;
  }
  const bool bw = gbitmap_get_format(fb) == GBitmapFormat1Bit;
  const uint8_t bg = bw ? 0 : COLOR_BG.argb;
  // The rows of the box that are on the screen.
  const int y0 = imax(box.origin.y, 0);
  const int y1 = imin(box.origin.y + box.size.h, gbitmap_get_bounds(fb).size.h);  // y1 itself not included

  for (int y = y0; y < y1; y++) {
    // A row's first and last pixel (min_x, max_x): the whole width on
    // rectangular screens, less on round ones.
    const GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
    const int x0 = imax(box.origin.x, row.min_x);
    const int x1 = imin(box.origin.x + box.size.w - 1, row.max_x);
    uint8_t *s = saved + (y - box.origin.y) * box.size.w;  // this row of the box
    for (int px = x0; px <= x1; px++) {
      s[px - box.origin.x] = px_get(row.data, px, bw);
      px_set(row.data, px, bw, bg);
    }
  }
  graphics_release_frame_buffer(ctx, fb);

  draw_small(ctx, text, f, x, w, ink_y);

  // Capturing again cannot really fail (it just did); if it did anyway, the
  // text stays drawn on its cleared box.
  fb = graphics_capture_frame_buffer(ctx);
  if (fb) {
    for (int y = y0; y < y1; y++) {
      const GBitmapDataRowInfo row = gbitmap_get_data_row_info(fb, y);
      const int x0 = imax(box.origin.x, row.min_x);
      const int x1 = imin(box.origin.x + box.size.w - 1, row.max_x);
      const uint8_t *s = saved + (y - box.origin.y) * box.size.w;
      for (int px = x0; px <= x1; px++) {
        const uint8_t t = px_get(row.data, px, bw);     // text, or background
        const uint8_t h = s[px - box.origin.x];         // hand, or background
        px_set(row.data, px, bw, t == bg ? h : (h == bg ? t : knock(t, h, bw)));
      }
    }
    graphics_release_frame_buffer(ctx, fb);
  }
  free(saved);  // the matching free() for the malloc() above
}

// The date and normal time, knocked out of the hands or plain. x and w: the
// box the text is centered in, as for draw_small.
static void draw_dial_lines(GContext *ctx, const DialLine lines[2], const FontMetrics *f, int x, int w,
                            bool knockout) {
  for (int i = 0; i < 2; i++) {
    if (!lines[i].text) {
      continue;
    }
    if (knockout) {
      draw_knockout_text(ctx, lines[i].text, f, x, w, lines[i].ink_y, COLOR_SUB);
    } else {
      graphics_context_set_text_color(ctx, COLOR_SUB);
      draw_small(ctx, lines[i].text, f, x, w, lines[i].ink_y);
    }
  }
}

// ---------------------------------------------------------------------------
// Drawing a frame
// ---------------------------------------------------------------------------
// Each redraw paints the whole face, back to front: what is drawn later
// covers what was drawn before.

// The analog face, in the visible area b: day band, ticks, numerals, date
// and normal time, hands, center cap.
static void draw_analog(GContext *ctx, GRect b, DecimalTime d, const struct tm *lt, Frame f) {
  // Fit the dial into the visible area (it shrinks for a Timeline Quick View).
  const int size = imin(b.size.w, b.size.h);
  const int r = size / 2 - 2;
  const GPoint c = GPoint(b.origin.x + b.size.w / 2, b.origin.y + b.size.h / 2);
  const bool xl = r >= 95;  // Time 2 and Round 2 sized dials

  // Ticks: 100 decimal minutes, longer every 5, an hour mark (accent) every
  // 10. On the square dial they reach out to the square's edge; the hands
  // keep their round-dial lengths.
  const int hour_len = r / 9;
  const uint8_t hour_w = xl ? 4 : 3;

  // The day band goes under the ticks, from the dial's edge (2 px past the
  // ticks) inward over the minute ticks and all but the inner 3 px of the
  // hour marks.
  const DayBand day = day_band(f.sun);
  if (day.on) {
    fill_day_band(ctx, &day, c, r + 2, mark_outer(0, r, hour_w) - hour_len + 3);
  }

  for (int i = 0; i < 100; i++) {
    int32_t a = (int32_t)i * TRIG_MAX_ANGLE / 100;
    // Tick i is where the hour hand points i hundredths into the day, at
    // i * 1000 decimal seconds: on the band if the sun is up then.
    const bool on_band = on_day_band(&day, (uint32_t)i * 1000u);
    int len;
    uint8_t width;
    GColor color;
    if (i % 10 == 0) {
      len = hour_len; width = hour_w; color = on_band ? day_hour_mark(f.accent) : f.accent;
    } else if (i % 5 == 0) {
      len = r / 16; width = xl ? 2 : 1; color = on_band ? COLOR_DAY_TICK_SUB : COLOR_SUB;
    } else {
      len = xl ? 4 : 2; width = 1; color = on_band ? COLOR_DAY_TICK : COLOR_TICK;
    }
    graphics_context_set_stroke_color(ctx, color);
    graphics_context_set_stroke_width(ctx, width);
    const int outer = mark_outer(a, r, width);
    graphics_draw_line(ctx, polar(c, a, outer - len), polar(c, a, outer));
  }

  // Numerals 10, 1 .. 9, each centered on the line from the dial center
  // through its hour mark, `reach` inside the mark's inner end exactly as it
  // was drawn. x2, y2 are their ink centers in half pixels, so positions
  // round to the nearest half pixel.
  const FontFamily *fam = font_family();
  const DialNumerals *dn = fam->numerals[xl];
  const FontMetrics *nf = dn->font;
  int x2[10], y2[10];
  for (int h = 0; h < 10; h++) {
    const int32_t a = (int32_t)h * TRIG_MAX_ANGLE / 10;
    const GPoint in = polar(c, a, mark_outer(a, r, hour_w) - hour_len);
    x2[h] = 2 * in.x - div_round(2 * dn->reach[h] * sin_lookup(a), TRIG_MAX_RATIO);
    y2[h] = 2 * in.y + div_round(2 * dn->reach[h] * cos_lookup(a), TRIG_MAX_RATIO);
  }
#if !defined(PBL_ROUND)
  if (s_settings.dial == DIAL_SQUARE) {
    square_ring(c, x2, y2);
  }
#endif
  GFont numeral_font = fonts_get_system_font(nf->key);
  graphics_context_set_text_color(ctx, COLOR_MAIN);
  for (int h = 0; h < 10; h++) {
    graphics_draw_text(ctx, DIAL_LABELS[h], numeral_font,
                       GRect(div_round(x2[h] - dn->ink_x[h], 2), div_round(y2[h] - dn->ink_y[h], 2),
                             60, nf->line_h + 4),
                       GTextOverflowModeFill, GTextAlignmentLeft, NULL);
  }

  // Date above the center, normal time below, if there is room
  // (not on the smallest dials, e.g. 144 px wide during a Quick View).
  // Laid out here; drawn under the hands or through them below (Overlap).
  const FontMetrics *small = fam->text[xl];
  DialLine lines[2] = { { NULL, 0 }, { NULL, 0 } };
  char date[24], normal[8];
  if (r >= 62) {
    const int small_ink = font_ink(small);
#if LARGE_SCREEN
    // The default layout is unchanged. Other families can be larger, so
    // their text moves inward to clear the numerals, or is left out.
    const int off = fam == &FAMILIES[FONT_DEFAULT] ? r * 2 / 5
                                                   : dial_text_offset(r, c, x2, y2, nf, small, xl ? 7 : 5);
#else
    const int off = r * 2 / 5;
#endif
    if (f.date && off > 0) {
      format_time(date, sizeof(date), DIAL_DATE_FORMAT, lt);
      lines[0] = (DialLine) { date, c.y - off - small_ink / 2 };
    }
    if (f.normal_time && off > 0) {
      lines[1] = (DialLine) { format_normal_time(normal, sizeof(normal), lt), c.y + off - small_ink / 2 };
    }
  }
  const bool knockout = s_settings.overlap == OVERLAP_KNOCKOUT;
  if (!knockout) {
    draw_dial_lines(ctx, lines, small, c.x - r, 2 * r, false);  // under the hands
  }

  // Hands. The minute hand turns once per 10,000 decimal seconds: the same
  // fixed-point trick as ds_angle, 65,536 / 10,000 reduced to 4096 / 625.
  const int32_t hour_angle = ds_angle(d.ds);                               // ds / 100,000 of a turn
  const int32_t minute_angle = (int32_t)((d.ds % 10000u) * 4096u / 625u);  // (ds % 10,000) / 10,000
  draw_hand(ctx, c, hour_angle, r * 50 / 100, 0, xl ? 8 : 6, COLOR_MAIN);
  draw_hand(ctx, c, minute_angle, r - hour_len - 2, 0, xl ? 5 : 4, COLOR_MAIN);
  if (f.seconds) {
    const int32_t second_angle = (int32_t)(d.s * TRIG_MAX_ANGLE / 100);
    draw_hand(ctx, c, second_angle, r - 3, r / 5, xl ? 2 : 1, f.accent);
  }
  if (knockout) {
    draw_dial_lines(ctx, lines, small, c.x - r, 2 * r, true);  // through the hands
  }

  // Center cap; its dot takes the accent color while the second hand shows.
  graphics_context_set_fill_color(ctx, COLOR_MAIN);
  graphics_fill_circle(ctx, c, xl ? 7 : 5);
  graphics_context_set_fill_color(ctx, f.seconds ? f.accent : COLOR_BG);
  graphics_fill_circle(ctx, c, xl ? 3 : 2);
}

// The digital face. full: the whole screen. b: the part not covered by a
// Timeline Quick View.
static void draw_digital(GContext *ctx, GRect full, GRect b, DecimalTime d, const struct tm *lt, Frame f) {
  const bool xl = full.size.w >= 200;
  const FontFamily *fam = font_family();
  const FontMetrics *small = fam->text[xl];
  const int small_ink = font_ink(small);
  const bool ten = s_settings.hour_zero_ten;
  const int hour = display_hour(d.h);

  // The day's progress around the edge; the text keeps clear of it. The
  // frame and ring are drawn on the full screen: a Quick View simply covers
  // their bottom part.
#if defined(PBL_ROUND)
  const int ring = xl ? 10 : 7;
  draw_day_ring(ctx, full, d.ds, ring, f.accent);
  const int time_w = full.size.w - 2 * (ring + 8) - 12;
  const int edge = 4;  // the ring curves away above and below the text
#else
  const int ring = xl ? 8 : 6;
  draw_day_frame(ctx, full, d.ds, ring, f.accent);
  const int edge = 2 + ring + 2;  // the frame's inset and thickness, and 2 px of black
  // The time's character cells may reach that far: the digits' own side
  // spacing leaves a few more pixels of black.
  const int time_w = full.size.w - 2 * edge;
#endif

  // Size for two hour digits all day when "10" is on, so the font stays put.
  const FontMetrics *big = pick_time_font(fam, time_w, ten ? 2 : 1, f.seconds);
  const int big_ink = font_ink(big);
  const int gap = xl ? 12 : 8;

  // Stack: date / decimal time / normal time / sun row, centered vertically,
  // with twice the gap above the sun row so it reads as a row of its own.
  // First add up the height of what will be shown, then draw top to bottom.
  const SunIcon *icon = &SUN_ICONS[xl];
  const int sun_h = sun_row_h(icon, small);
  bool show_date = f.date, show_normal = f.normal_time, show_sun = f.sun;
  int block = big_ink + (show_date ? small_ink + gap : 0) + (show_normal ? gap + small_ink : 0);
  // Not enough room (Quick View): first leave out the sun row, then the date
  // and normal time.
  if (show_sun && block + 2 * gap + sun_h <= b.size.h - 2 * edge) {
    block += 2 * gap + sun_h;
  } else {
    show_sun = false;
  }
  if (block > b.size.h - 2 * edge) {
    show_date = show_normal = false;
    block = big_ink;
  }
  int y = b.origin.y + (b.size.h - block) / 2;
  const int cx = b.origin.x + b.size.w / 2;

  if (show_date) {
    char date[24];
    format_time(date, sizeof(date), "%a %d %b", lt);
    graphics_context_set_text_color(ctx, COLOR_SUB);
    draw_small(ctx, date, small, b.origin.x, b.size.w, y);
    y += small_ink + gap;
  }

  char main_text[12];  // longest is "10:99:99" = 8 characters + '\0'
  if (f.seconds) {
    snprintf(main_text, sizeof(main_text), "%d:%02d:%02d", hour, d.m, d.s);
  } else {
    snprintf(main_text, sizeof(main_text), "%d:%02d", hour, d.m);
  }
  graphics_context_set_text_color(ctx, COLOR_MAIN);
  draw_big(ctx, main_text, big, cx, y);
  y += big_ink;

  if (show_normal) {
    y += gap;
    char normal[8];
    graphics_context_set_text_color(ctx, COLOR_SUB);
    draw_small(ctx, format_normal_time(normal, sizeof(normal), lt), small, b.origin.x, b.size.w, y);
    y += small_ink;
  }

  if (show_sun) {
    draw_sun_row(ctx, icon, small, cx, y + 2 * gap, xl ? 28 : 16, f.accent);
  }
}

// Called by the system whenever s_canvas has been marked dirty. The window
// has already painted its black background (window_set_background_color in
// init), so we only draw the face on top of it.
static void canvas_update_proc(Layer *layer, GContext *ctx) {
  GRect full = layer_get_bounds(layer);
  GRect b = layer_get_unobstructed_bounds(layer);  // shrinks when a Timeline Quick View is shown

  struct tm lt;
  DecimalTime d = to_decimal(local_ms_of_day(&lt));
  Frame f = {
    .seconds = is_visible(s_settings.seconds),
    .normal_time = is_visible(s_settings.normal_time),
    .date = is_visible(s_settings.date),
    .sun = sun_visible() && sun_known(),
    .accent = accent_color(),
  };

  if (s_settings.style == STYLE_DIGITAL) {
    draw_digital(ctx, full, b, d, &lt, f);
  } else {
    draw_analog(ctx, b, d, &lt, f);
  }
}

// ---------------------------------------------------------------------------
// Timing: wake exactly on decimal-second (or decimal-minute) boundaries
// ---------------------------------------------------------------------------
// The system's tick service only knows normal seconds and minutes, so a
// one-shot AppTimer is set to fire right after the next decimal boundary.
// Each time it fires it redraws and sets the next one. Redrawing once per
// decimal minute (instead of every decimal second) is what makes "seconds:
// on flick" cheap on the battery.

static void schedule_next(void);  // declared here, defined below: the two call each other

static void timer_callback(void *data) {
  s_timer = NULL;  // a fired timer is gone; don't reschedule it
  layer_mark_dirty(s_canvas);
  schedule_next();
}

static void schedule_next(void) {
  uint32_t ms = local_ms_of_day(NULL);
  uint32_t period = is_visible(s_settings.seconds) ? MS_PER_DEC_SECOND : MS_PER_DEC_MINUTE;
  uint32_t delay = period - (ms % period) + 5;  // +5 ms so we land just past the boundary

  // Also wake when a wrist-flick window closes, so those items hide on time.
  if (flick_active()) {
    time_t now;
    uint16_t now_ms;
    time_ms(&now, &now_ms);
    // Milliseconds until it closes: at most FLICK_DURATION_S * 1000, as
    // flick_active() checked. Negative if it closed since that check.
    const int32_t left = (int32_t)(s_flick_until - now) * 1000 - now_ms;
    if (left >= 0 && (uint32_t)left + 5 < delay) {
      delay = (uint32_t)left + 5;
    }
  }

  // Move the pending timer if there is one, otherwise create a new one.
  if (s_timer && app_timer_reschedule(s_timer, delay)) {
    return;
  }
  s_timer = app_timer_register(delay, timer_callback, NULL);
}

// Normal minute tick. The decimal timer above already redraws everything
// decimal, so the face only needs redrawing here when the ordinary time is
// on screen. The tick also re-syncs the decimal timer, which is how the face
// catches up after a time-zone change or the clock being set.
static void tick_handler(struct tm *tick_time, TimeUnits units_changed) {
  if (is_visible(s_settings.normal_time)) {
    layer_mark_dirty(s_canvas);
  }
  schedule_next();
}

static void tap_handler(AccelAxisType axis, int32_t direction) {
  s_flick_until = time(NULL) + FLICK_DURATION_S;
  layer_mark_dirty(s_canvas);
  schedule_next();
}

// Only listen for wrist flicks when a setting uses them, so the app is not
// woken up for flicks it would ignore.
static void update_tap_subscription(void) {
  bool want = uses_flick();
  if (want && !s_tap_subscribed) {
    accel_tap_service_subscribe(tap_handler);
  } else if (!want && s_tap_subscribed) {
    accel_tap_service_unsubscribe();
    s_flick_until = 0;
  }
  s_tap_subscribed = want;
}

// Timeline Quick View (a notification peeking up from the bottom) does not
// exist on aplite: its SDK is frozen at an older version and only has
// do-nothing stand-ins for this service, so the code is left out there.
// (A plain platform check: the SDK's PBL_API_EXISTS() macro triggers a
// "use of defined may not be portable" compiler warning.)
#if !defined(PBL_PLATFORM_APLITE)
// Called repeatedly while a Quick View slides in or out, so the layout
// follows the animation.
static void unobstructed_change(AnimationProgress progress, void *context) {
  layer_mark_dirty(s_canvas);
}
#endif

// ---------------------------------------------------------------------------
// Messages from the phone: settings (Clay config page), sunrise and sunset
// ---------------------------------------------------------------------------
// When you press Save on the settings page, the phone sends one message with
// every setting. Unless Sunrise and sunset is Never, it also sends sunrise and
// sunset (src/pkjs/index.js), and when its JavaScript starts it says so
// (JsReady).
// Each value arrives as a Tuple: a key, a type tag, a length in bytes and the
// value itself.
//
// Treat this as untrusted input: any phone-side code that addresses this
// app's UUID can send messages, not just our own settings page. So every
// value is type-checked and range-checked before it is used, and anything
// unexpected is ignored (the old setting stays).

// Read an integer tuple. config.js sends every setting as an integer
// (serializeValueAs: 'integer'; colors are numbers already), so strings and
// byte arrays are rejected, and only the integer sizes the format defines
// (1, 2 or 4 bytes) are read.
static bool tuple_int(const Tuple *t, int32_t *out) {
  if (t->type == TUPLE_INT) {
    switch (t->length) {
      case 1: *out = t->value->int8;  return true;
      case 2: *out = t->value->int16; return true;
      case 4: *out = t->value->int32; return true;
    }
  } else if (t->type == TUPLE_UINT) {
    switch (t->length) {
      case 1: *out = t->value->uint8;  return true;
      case 2: *out = t->value->uint16; return true;
      case 4: *out = (int32_t)t->value->uint32; return true;
    }
  }
  return false;
}

// Copy a setting into *dst only if it is present, an integer, and 0..max.
// Returns whether it did.
static bool read_choice(DictionaryIterator *iter, uint32_t key, uint8_t *dst, int32_t max) {
  Tuple *t = dict_find(iter, key);  // NULL if the message has no such key
  int32_t v;
  if (t && tuple_int(t, &v) && v >= 0 && v <= max) {
    *dst = (uint8_t)v;
    return true;
  }
  return false;
}

// Tell the phone the Sunrise and sunset setting (the message key is still
// named after the day band, which came first): unless it is Never,
// src/pkjs/index.js fetches sunrise and sunset, otherwise it stops. Sent when
// the phone's JavaScript says it has started (JsReady; a message from the
// watch before then can be lost) and when the setting changes.
static void send_day_band(void) {
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) == APP_MSG_OK) {
    dict_write_uint8(out, MESSAGE_KEY_DayBand, s_settings.day_band);
    app_message_outbox_send();
  }
}

// Sunrise and sunset: Unix times, both after 1970. Saved only when they
// change, to spare the flash.
static void read_sun_times(DictionaryIterator *iter) {
  Tuple *rise = dict_find(iter, MESSAGE_KEY_SunRise);
  Tuple *set = dict_find(iter, MESSAGE_KEY_SunSet);
  int32_t rise_t, set_t;
  if (!rise || !set || !tuple_int(rise, &rise_t) || !tuple_int(set, &set_t) || rise_t <= 0 || set_t <= 0) {
    return;
  }
  if (rise_t != s_sun.rise || set_t != s_sun.set) {
    s_sun = (SunTimes) { rise_t, set_t };
    persist_write_data(SUN_KEY, &s_sun, sizeof(s_sun));
    layer_mark_dirty(s_canvas);
  }
}

static void inbox_received(DictionaryIterator *iter, void *context) {
  if (dict_find(iter, MESSAGE_KEY_JsReady)) {
    send_day_band();
  }
  read_sun_times(iter);

  // MESSAGE_KEY_* constants are generated from "messageKeys" in package.json.
  // `settings` records whether the message held any setting at all:
  // `settings |= x` makes it true as soon as one read_choice() returns true.
  const uint8_t day_band = s_settings.day_band;  // to notice a change below
  bool settings = false;
  settings |= read_choice(iter, MESSAGE_KEY_Style, &s_settings.style, STYLE_ANALOG);
  settings |= read_choice(iter, MESSAGE_KEY_HourZero, &s_settings.hour_zero_ten, 1);
  settings |= read_choice(iter, MESSAGE_KEY_Seconds, &s_settings.seconds, SHOW_ALWAYS);
  settings |= read_choice(iter, MESSAGE_KEY_NormalTime, &s_settings.normal_time, SHOW_ALWAYS);
  settings |= read_choice(iter, MESSAGE_KEY_Date, &s_settings.date, SHOW_ALWAYS);
  settings |= read_choice(iter, MESSAGE_KEY_Accent, &s_settings.accent, ACCENT_CUSTOM);
  settings |= read_choice(iter, MESSAGE_KEY_Font, &s_settings.font, FONT_COUNT - 1);
  settings |= read_choice(iter, MESSAGE_KEY_Dial, &s_settings.dial, DIAL_SQUARE);
  settings |= read_choice(iter, MESSAGE_KEY_Overlap, &s_settings.overlap, OVERLAP_KNOCKOUT);
  settings |= read_choice(iter, MESSAGE_KEY_DayBand, &s_settings.day_band, SHOW_ALWAYS);

  // The color picker sends 0xRRGGBB. GColorFromHEX keeps only the bits the
  // 64-color palette can show, so any number gives a valid, opaque color.
  Tuple *t = dict_find(iter, MESSAGE_KEY_AccentCustom);
  int32_t hex;
  if (t && tuple_int(t, &hex)) {
    s_settings.accent_custom = GColorFromHEX(hex).argb;
    settings = true;
  }

  if (!settings) {
    return;  // only JsReady or sunrise and sunset
  }
  settings_save();
  if (s_settings.day_band != day_band) {
    send_day_band();
  }
  update_tap_subscription();
  layer_mark_dirty(s_canvas);
  schedule_next();  // the redraw rate depends on the seconds setting
}

// ---------------------------------------------------------------------------
// App lifecycle
// ---------------------------------------------------------------------------

// The window calls this when it is pushed onto the screen: create its layers.
static void window_load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_canvas, canvas_update_proc);
  layer_add_child(root, s_canvas);
}

// ...and this when it is destroyed: free what window_load created.
static void window_unload(Window *window) {
  layer_destroy(s_canvas);
  s_canvas = NULL;
}

static void init(void) {
  // Day and month names (strftime's %a and %b) in the watch's language
  // instead of always in English. Only LC_TIME: the face has no other text
  // to translate.
  setlocale(LC_TIME, "");

  settings_load();
  sun_load();

  s_window = window_create();
  // The window paints this color behind its layers on every redraw.
  window_set_background_color(s_window, COLOR_BG);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = window_load,
    .unload = window_unload,
  });
  // An app's first window is never animated in, so window_load() runs during
  // this call and s_canvas exists from here on.
  window_stack_push(s_window, true);

  // Register the handler before opening, so no message can arrive unhandled.
  // Buffer sizes in bytes: a full settings message (11 integers) is about
  // 120 bytes, and the watch only ever sends the Sunrise and sunset setting
  // (one small integer), so the outbox can stay tiny.
  app_message_register_inbox_received(inbox_received);
  app_message_open(256, 64);

  tick_timer_service_subscribe(MINUTE_UNIT, tick_handler);
  update_tap_subscription();
#if !defined(PBL_PLATFORM_APLITE)
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers) {
    .change = unobstructed_change,
  }, NULL);
#endif
  schedule_next();
}

// Undo init() in reverse: stop every source of callbacks first, then destroy
// the window they would draw into. (The system would clean up after us on
// exit anyway, but tidy shutdown makes leaks easy to spot.)
static void deinit(void) {
  if (s_timer) {
    app_timer_cancel(s_timer);
    s_timer = NULL;
  }
  tick_timer_service_unsubscribe();
  if (s_tap_subscribed) {
    accel_tap_service_unsubscribe();
  }
#if !defined(PBL_PLATFORM_APLITE)
  unobstructed_area_service_unsubscribe();
#endif
  window_destroy(s_window);
}

int main(void) {
  init();
  app_event_loop();  // returns when the user leaves the watch face
  deinit();
  return 0;
}