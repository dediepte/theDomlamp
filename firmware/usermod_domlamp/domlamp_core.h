// Domlamp core: everything that can be decided without hardware.
// Plain C++ (no Arduino, no WLED, no heap), so the same file compiles into the usermod and into the
// host test (firmware/test/test_core.cpp).
//
// The lighting plan comes from GET /api/light (generator: web/src/lightplan.js). Version 2 of the plan: version 1
// had Dutch field names (firmware up to 0.2.0-dev read that one) and is refused here.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace domlamp {

const uint32_t PLAN_VERSION = 2;

constexpr int ZONE_COUNT = 7;                 // foot first: voet .. dak
constexpr int PIXEL_COUNT = 44;               // the mk2 strip: 22 up one face of the mast, 22 down the other
constexpr int MAX_ENTRIES = 24;               // the sample holds 8 changes for 36 h
constexpr int SCENE_NAME_LEN = 20;            // including the terminating zero
constexpr uint32_t PLAN_HORIZON_S = 36UL * 3600UL;  // the server lists every change in the next 36 h
constexpr uint32_t FRESH_ENTRY_S = 90;        // an entry reached less than this ago gets its own transition
constexpr uint32_t QUICK_FADE_MS = 2000;      // every other change of target (boot, re-enable, fallback)
constexpr uint32_t MIN_VALID_UNIX = 1700000000UL;   // anything earlier is not a set clock

extern const char *const ZONE_NAMES[ZONE_COUNT];

enum class Transition : uint8_t { Fade = 0, CandleOn = 1, CandleOff = 2 };

struct Zone {
  uint8_t r, g, b, w, level;                  // level = the zone's brightness ("strength")
};

// What the lamp shows. Always per zone; a scene the server has set by hand also comes per pixel ("looks"
// in the plan, see parsePlan). A lamp whose strip is not PIXEL_COUNT long shows the zones.
struct Scene {
  char name[SCENE_NAME_LEN];
  Zone zones[ZONE_COUNT];
  bool has_pixels;
  Zone pixels[PIXEL_COUNT];                   // along the strip, the first pixel first; level as for a zone
};

struct Entry {
  uint32_t at;                                // "at", Unix seconds
  Transition transition;                      // "transition"
  uint16_t duration_s;                        // "duration_s"
  Scene scene;
};

struct Plan {
  bool valid;
  bool truncated;                             // more than MAX_ENTRIES changes were sent
  uint32_t time;                              // "time": the server's clock when it wrote the plan
  uint32_t until;                             // the plan says nothing about the time from here on
  uint32_t since;                             // "nu.sinds"
  uint16_t next_s;                            // "next_s"
  uint8_t count;
  Scene now;                                  // "now"
  Entry entries[MAX_ENTRIES];                 // "plan", ascending in time
};

// ---- parsing -------------------------------------------------------------------------------------------

enum class ParseError : uint8_t {
  Ok = 0,
  Syntax,           // not JSON, or cut off
  Version,          // "version" missing or not PLAN_VERSION
  NoTime,           // "time" missing or not a set clock
  ZoneNames,        // "zones" present but not the seven names this firmware knows, in this order
  NoCurrent,        // "nu.zones" missing
  BadZones,         // a zones array that is not 7 x [r,g,b,w,strength] with values 0..255
  BadEntry,         // a plan entry without "at" or "zones", or entries not ascending in time
};

const char *parseErrorText(ParseError e);

// Parses the JSON body into `out`. On any error `out.valid` is false.
// "looks" (optional): {"<scene name>": "<PIXEL_COUNT x rrggbbwwll in hex>"}: every scene of that name in
// "now" and "plan" gets these pixels. A look that is not exactly that long, or not hex, is left out: the
// scene keeps its zones. Firmware before 0.1.5 skips the member.
ParseError parsePlan(const char *json, size_t len, Plan &out);
constexpr size_t LOOK_HEX_LEN = PIXEL_COUNT * 5 * 2;

// ---- following the plan --------------------------------------------------------------------------------

// Index of the entry in force at `now`: -1 = the "now" scene, otherwise entries[index].
int activeIndex(const Plan &plan, uint32_t now);
const Scene &sceneAt(const Plan &plan, int index);
// True when the plan has nothing to say about `now` any more.
bool planExpired(const Plan &plan, uint32_t now);
// The next change after `now`, or nullptr.
const Entry *nextEntry(const Plan &plan, uint32_t now);

// The same light: the same zones, and the same pixels where the scenes have them.
bool sameLight(const Scene &a, const Scene &b);

// ---- fallback schedule ---------------------------------------------------------------------------------

// "HH:MM" -> minutes after midnight, or -1.
int parseClockTime(const char *text);
// On between on_min and off_min (local time, minutes after midnight); the window may cross midnight.
// Equal times mean always on.
bool fallbackIsOn(int on_min, int off_min, int minute_of_day);
// Warm white on the W channel only, the same in every zone; level 0 = off.
Scene fallbackScene(bool on, uint8_t level);

// ---- deciding what to show -----------------------------------------------------------------------------

enum class Source : uint8_t { None = 0, Plan, Fallback };

struct Inputs {
  uint32_t now;            // Unix seconds, 0 = the lamp has no clock
  int minute_of_day;       // local time, -1 = unknown
  int fallback_on_min;
  int fallback_off_min;
  uint8_t fallback_level;
};

struct Change {
  Scene target;
  Source source;
  Transition transition;
  uint32_t duration_ms;
};

// Keeps track of the target last handed out and reports when it changes.
class Director {
 public:
  // `plan` may be nullptr or invalid. Returns true and fills `out` when the lamp has to move.
  bool update(const Plan *plan, const Inputs &in, Change &out);
  // Forget the last target: the next update() reports a change even when nothing changed
  // (after "follow" is switched on again, after boot presets, after segments were created).
  void reset() { has_shown_ = false; }
  Source source() const { return source_; }
  const char *sceneName() const { return shown_.name; }

 private:
  Scene shown_ = {};
  bool has_shown_ = false;
  Source source_ = Source::None;
};

// ---- transitions ---------------------------------------------------------------------------------------

struct ZoneStep {
  uint32_t delay_ms;       // after the start of the transition
  uint32_t duration_ms;    // of this zone's own fade
};

// Fade: every zone at once over the whole duration.
// CandleOn: one zone after another from the top down, CandleOff: from the foot up; each zone fades for
// duration / 7 and starts when the one before it is done (as candle() in web/src/lights.js).
void schedule(Transition transition, uint32_t duration_ms, ZoneStep out[ZONE_COUNT]);
// 0..1: how far a zone is at t_ms after the start.
float progress(const ZoneStep &step, uint32_t t_ms);

// ---- transitions over the heights -----------------------------------------------------------------------

// The lamp as a row of heights: the pixels of all zones on one face of the mast, foot first. A transition
// moves over these heights instead of zone by zone: filmed on a lamp on 30 November 2026, zone by zone
// stood still for five seconds at a time, because four of the seven zones hold a single pixel and give
// little light (firmware/calibrate/README.md, chapters 7 and 8; tried out in web/lab.html).
constexpr float HEIGHT_OVERLAP = 0.3f;     // of the whole time, the fade of one height: its neighbours move with it

// 0..1: how far height h (0 = the lowest of `heights`) is at t_ms after the start.
// Fade: every height at once. CandleOn: from the top down, CandleOff: from the foot up.
float heightProgress(Transition transition, uint32_t duration_ms, int h, int heights, uint32_t t_ms);

// What a pixel shows before WLED's gamma (0..255): a colour value dimmed by its zone's level in such a way
// that the light is in proportion to the level. WLED does the same when it blends a segment (the inverse
// of its gamma on the opacity); gamma is WLED's setting for colours.
uint8_t shownValue(uint8_t colour, uint8_t level, float gamma = 2.2f);

// Between two shown values at x (0..1). A straight line before gamma is an even change for the eye.
uint8_t blendShown(uint8_t from, uint8_t to, float x);

// ---- polling -------------------------------------------------------------------------------------------

// Seconds until the next poll: the base interval, doubled for every failure in a row, at most 15 minutes.
uint32_t pollDelay(uint32_t base_s, uint8_t failures);

struct Url {
  bool tls;
  uint16_t port;
  char host[64];
  char path[128];
};
// Accepts http:// and https://, an optional port and path.
bool parseUrl(const char *text, Url &out);

enum class HttpState : uint8_t { Incomplete, Complete, Bad };
struct HttpResponse {
  int status;
  char *body;              // inside the buffer handed in, zero-terminated when Complete
  size_t body_len;
};
// Looks at what has been received so far. `eof` = the server closed the connection. When the response is
// complete a chunked body is joined in place. Needs one spare byte after `len` for the terminating zero.
HttpState parseHttpResponse(char *buf, size_t len, bool eof, HttpResponse &out);

// ---- link ---------------------------------------------------------------------------------------------

// One line of the link stream (web/deploy/link/link.py): "Z" and 70 hex digits, 7 zones x
// [r, g, b, w, strength], foot first. A trailing \r is allowed. Anything else is not a frame.
constexpr size_t LINK_LINE_LEN = 1 + ZONE_COUNT * 5 * 2;
bool parseLinkLine(const char *line, size_t len, Zone out[ZONE_COUNT]);
// The same per pixel (0.1.5): "P", the 7 zones as above and then the PIXEL_COUNT pixels along the strip, each
// [r, g, b, w, strength] in hex. The browser sends a "Z" line right behind it for older lamps: their line
// buffer is too short for this one, so they skip it.
constexpr size_t LINK_PIXEL_LINE_LEN = 1 + (ZONE_COUNT + PIXEL_COUNT) * 5 * 2;
bool parseLinkPixels(const char *line, size_t len, Zone zones[ZONE_COUNT], Zone pixels[PIXEL_COUNT]);
// An effect per zone (0.1.6): "E" and per zone, foot first, 12 bytes in hex: WLED's effect number, its speed,
// its intensity, the strength of the zone, and two colours [r, g, b, w]. The lamp plays the effect itself, so
// it moves at the lamp's own pace, not at that of the network.
struct Effect {
  uint8_t fx, speed, intensity, level;
  uint8_t first[4], second[4];
};
constexpr size_t LINK_EFFECT_LINE_LEN = 1 + ZONE_COUNT * 12 * 2;
bool parseLinkEffects(const char *line, size_t len, Effect out[ZONE_COUNT]);
// How long the next frame is held (0.2): "T" and 8 hex digits, seconds. More than a day counts as a day;
// 0 means the usual twelve seconds.
constexpr size_t LINK_HOLD_LINE_LEN = 1 + 8;
constexpr size_t LINK_PLAN_LINE_LEN = 1 + 8;   // "L" + 8 hex digits
constexpr uint32_t LINK_HOLD_MAX_S = 86400;
// "L" + 8 hex digits: the mark of the plan the server holds now. A lamp that hears another mark than the last
// one fetches its plan; so it need not ask every minute whether anything changed (14 Dec 2026).
bool parseLinkPlan(const char *line, size_t len, uint32_t &mark);
bool parseLinkHold(const char *line, size_t len, uint32_t &seconds);
// A notification (0.2): "N", its duration in seconds (one byte, 1..120) and one effect as in an "E" line,
// shown on every zone before the lamp returns to what it did.
constexpr size_t LINK_NOTIFY_LINE_LEN = 1 + (1 + 12) * 2;
constexpr uint8_t NOTIFY_MAX_S = 120;
bool parseLinkNotify(const char *line, size_t len, uint8_t &seconds, Effect &effect);
// A link code: 8 characters from A-Z and 2-9 without I, O, 0 and 1 (as the order numbers of the site).
constexpr int LINK_CODE_LEN = 8;
bool validLinkCode(const char *text);

// Where default segment j of a strip of `total` pixels starts and stops (stop exclusive). The strip runs up
// one face of the mast and down the other; a zone gets pixels by the height of its room: the three light
// boxes and the foot and roof one pixel a face, the three tall rooms six (the mk2 layout: 44 pixels, 22 a
// face). A strip of another length is divided in the same proportion; one too short for that, evenly.
// j counts along the strip: with two sides 0..13 (zones up, then zones down), with one side 0..6.
void defaultSegment(unsigned total, bool two_sided, unsigned j, unsigned &start, unsigned &stop);

// The LED map that lays the two sides of the mast together: the strip runs up one face and down the other,
// so pixels h and total - 1 - h sit at the same height. Logical pixel 2h is the one on the way up, 2h + 1
// the one on the way down. -> the pixel on the strip for a logical pixel.
unsigned mergedPixel(unsigned logical, unsigned total);

// A list of zone numbers as a person writes it ("3", "3,5", "3 5"; zone 1 is the foot) as a bit mask:
// bit 0 = zone 1. Anything that is not a digit from 1 to ZONE_COUNT separates and is ignored.
uint8_t parseZoneList(const char *text);

// ---- settings on the lamp (0.2) --------------------------------------------------------------------------

// What the lamp does by itself, without a server: waking, going to sleep, and what it lets in. Set over the
// link ("S" and SETTINGS_HEX_LEN hex digits, kamer-protocol.md) and kept in the usermod's config as that
// same text.
constexpr uint8_t SETTING_WAKE = 1, SETTING_SLEEP = 2, SETTING_LIVE = 4, SETTING_NOTIFY = 8;
constexpr size_t SETTINGS_BYTES = 85;
constexpr size_t SETTINGS_HEX_LEN = SETTINGS_BYTES * 2;
constexpr size_t LINK_SETTINGS_LINE_LEN = 1 + SETTINGS_HEX_LEN;

struct Settings {
  uint16_t version;                           // only a higher number is taken; 0 = back to the defaults
  uint8_t flags;                              // SETTING_...
  uint8_t strength;                           // 1..255, in light: scales what the lamp draws itself
  uint8_t wake_hour, wake_minute;             // local time: the moment the wake look is fully on
  uint8_t wake_days;                          // bit 0 = Monday .. bit 6 = Sunday
  uint8_t wake_lead_min;                      // 0..60: the rise before that moment
  uint8_t wake_hold_min;                      // 0..240: the look stays this long after it
  Zone wake_look[ZONE_COUNT];
  uint8_t sleep_hour, sleep_minute;           // the moment the dimming starts
  uint8_t sleep_days;                         // the day it starts on
  uint8_t sleep_duration_min;                 // 0..60: from what the lamp shows to the night look
  uint8_t sleep_until_hour, sleep_until_minute;   // the night look stays until then (the next day when not later)
  Zone night_look[ZONE_COUNT];
};

// As a lamp without these settings behaves: nothing scheduled, live input and notifications let in, full strength.
Settings defaultSettings();
// SETTINGS_HEX_LEN hex digits -> settings; false (and `out` untouched) when it is not that, or a field is
// out of range.
bool settingsFromHex(const char *hex, size_t len, Settings &out);
// Writes SETTINGS_HEX_LEN hex digits and a terminating zero.
void settingsToHex(const Settings &s, char out[SETTINGS_HEX_LEN + 1]);
bool parseLinkSettings(const char *line, size_t len, Settings &out);
// The rule for settings that arrive: a higher version is taken, version 0 puts the defaults back, anything
// else is left. True when `current` changed.
bool takeSettings(const Settings &incoming, Settings &current);

enum class Routine : uint8_t { None = 0, Wake, Sleep };
struct RoutineState {
  Routine what;
  float progress;        // 0..1 through the rise (wake) or the dimming (sleep)
  bool holding;          // past it: the wake look or the night look stands
  uint32_t left_s;       // of the rise or the dimming
};
// What the schedule asks at a local time. weekday: 0 = Monday. A wake counts on the day of its wake moment,
// also when its rise starts before midnight; a sleep on the day it starts, also when it runs past midnight.
// Waking wins from sleeping.
RoutineState routineAt(const Settings &s, int weekday, int minute_of_day, int second);

// A level scaled by the strength of the settings; something that was on stays on.
uint8_t scaleLevel(uint8_t level, uint8_t strength);

// ---- persistence ---------------------------------------------------------------------------------------

constexpr size_t PACKED_SCENE = SCENE_NAME_LEN + ZONE_COUNT * 5 + 1 + PIXEL_COUNT * 5;
constexpr size_t PACKED_PLAN_MAX = 16 + 24 + PACKED_SCENE + MAX_ENTRIES * (8 + PACKED_SCENE);
// Fixed byte layout with a magic number and a CRC, independent of struct padding. Returns the size, 0 if
// `cap` is too small.
size_t packPlan(const Plan &plan, uint8_t *buf, size_t cap);
bool unpackPlan(const uint8_t *buf, size_t len, Plan &out);
uint32_t crc32(const uint8_t *data, size_t len);

}  // namespace domlamp
