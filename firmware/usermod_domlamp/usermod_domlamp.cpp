// Domlamp: a WLED usermod that makes a model of the Dom tower follow the lighting of the real one.
//
// It fetches a small plan (GET /api/light, see web/src/lightplan.js) and drives seven zones of the lamp,
// each zone one or two WLED segments. It only sets the first colour and the opacity of those segments;
// their pixel ranges, the master brightness, on/off, effects and everything else stay WLED's and the user's.
// While the lamp moves from one scene to the next it draws the pixels of those segments itself, height by
// height (handleOverlayDraw); the segments hold the new scene from the start and take over when it is done.
//
// The decisions live in domlamp_core.cpp (plain C++, tested on the host); this file is the WLED side.
#include "wled.h"

#ifndef ARDUINO_ARCH_ESP32
#error "The domlamp usermod needs an ESP32 (it fetches over TLS in a FreeRTOS task)."
#endif

#include "domlamp_core.h"
#include "domlamp_fetch.h"
#include "domlamp_link.h"
#include "domlamp_net.h"
#include <esp_freertos_hooks.h>
#include <esp_timer.h>

// The load gauge: how long the idle task did not get to run (the task watchdog restarts the lamp when that
// passes 10 s; on one core a TLS handshake alone takes seconds) and how long WLED's loop stood still (the light
// then does not move). The longest of each since the start, or since {"Domlamp":{"gauge":0}}.
static volatile int64_t gaugeIdleAtUs = 0;       // when the idle task last ran
static volatile uint32_t gaugeIdleMaxMs = 0;
// The clock as the loop last read it, for readers outside the loop (the info page runs in the web task): Toki's
// own reading is not safe for two callers at once, and a second reader made the clock jump 2^32 ms (14 Dec 2026).
static volatile uint32_t clockOfLoop = 0;
static volatile uint32_t gaugeIdleRuns = 0;      // how often the idle task ran
static volatile uint32_t gaugeLongCount = 0;     // waits of half a second and more, and the last eight of them
static volatile uint32_t gaugeLongAtMs[8] = {}, gaugeLongMs[8] = {};
static bool gaugeIdleHook() {
  const int64_t now = esp_timer_get_time();
  const int64_t last = gaugeIdleAtUs;
  if (last) {
    const uint32_t gap = (uint32_t)((now - last) / 1000);
    if (gap > gaugeIdleMaxMs) gaugeIdleMaxMs = gap;
    if (gap >= 500) {
      const uint32_t k = gaugeLongCount % 8;
      gaugeLongAtMs[k] = (uint32_t)(last / 1000);
      gaugeLongMs[k] = gap;
      gaugeLongCount = gaugeLongCount + 1;
    }
  }
  gaugeIdleAtUs = now;
  gaugeIdleRuns = gaugeIdleRuns + 1;
  return true;
}

#define LINK_FADE_MS 120               // between two frames of the link (the browser sends at most every 70 ms)
#define LINK_HOLD_MS 12000             // back to the tower this long after the last frame (as lamplink.js HOLD_S)
#define LINK_DOWN_RELEASE_MS 600000UL  // a look the link holds for hours is let go when the stream is gone this long
#define STATUS_RECONNECT_MS 60000UL    // the relay hears of another status at most this often
#define MAX_WS_CLIENTS 2               // pages and apps connected to the lamp at once; a third closes the oldest (see loop)
#define FREE_AFTER_FAILURES 2          // fetches lost to memory before the stream is closed to make room (see freeForFetch)
#define FREE_EVERY_MS 600000UL         // and not more often than this
#define STATUS_SETTLE_MS 15000UL       // and not before the stream has been up this long (see reportStatus)
#ifndef DOMLAMP_VERSION
#define DOMLAMP_VERSION "dev"           // set by the build (platformio_override.ini)
#endif
#ifndef DOMLAMP_URL
#define DOMLAMP_URL "https://utrechtdom.city/api/light"
#endif

using namespace domlamp;

#ifndef DOMLAMP_LINK_URL
  #define DOMLAMP_LINK_URL "https://utrechtdom.city/api/link"
#endif
static const char DEFAULT_LINK_URL[] = DOMLAMP_LINK_URL;
// Zones that stay dark whatever the tower does ("dark-zones"): rooms of the lamp that let no light out.
#ifndef DOMLAMP_DARK_ZONES
  #define DOMLAMP_DARK_ZONES ""
#endif
static const char DEFAULT_DARK_ZONES[] = DOMLAMP_DARK_ZONES;

class DomlampUsermod : public Usermod {
 private:
  // ---- settings (cfg.json, usermod settings page) ----
  bool enabled = true;                 // "follow the Dom tower"; also in the JSON state
  String url = DOMLAMP_URL;
  uint16_t intervalS = 0;              // 0 = as often as the server asks ("next_s")
  bool verifyCertificate = true;
  uint8_t firstSegment = 0;            // the first of the zones' segments (the foot; with merge-sides the roof)
  bool twoSided = true;                // two segments for each zone: strip going up, strip coming down
  // One segment for each zone with both sides in it: a LED map lays the two pixels of every height next to
  // each other and the segments group them by two. Seven segments instead of fourteen, and an effect of
  // WLED runs over the heights. Wins from twoSided. Takes effect at the next start. The default since
  // 0.1.4: a lamp that is updated from an older version changes to seven segments at its next start.
  bool mergeSides = true;
  bool createSegments = true;          // make evenly divided segments when WLED has only its single default
  String fallbackOn = "17:00";
  String fallbackOff = "23:00";
  uint8_t fallbackLevel = 255;
  uint8_t persistHours = 6;            // keep the plan in flash at most this often; 0 = never
  // the relay for linking through the server (domlamp_link.h); empty = off. On by default, so a new lamp makes
  // its code at the first start and can be linked from the web app without a visit to the settings.
  String linkUrl = DEFAULT_LINK_URL;
  String linkCode = "";                // this lamp's code at the relay; made once, at random
  String darkZones = DEFAULT_DARK_ZONES;   // zone numbers (1 = foot) that are never lit, e.g. "3"
  uint8_t darkMask = 0;                // the same as bits, bit 0 = zone 1 (parseZoneList)

  // ---- state ----
  Fetcher fetcher;
  Linker linker;
  bool linkWanted = false;             // a valid relay address and code
  Url linkParsed = {};
  Director director;
  Plan plan = {};
  Url parsedUrl = {};
  bool urlValid = false;
  bool initDone = false;
  bool freeing = false;                // the stream to the relay is closed so that the fetch has memory (see freeForFetch)
  unsigned long freeingSinceMs = 0;
  unsigned long lastFreedMs = 0;
  uint16_t freedCount = 0;             // how often that was done since the start; on the info page
  unsigned long wsCheckedMs = 0;
  uint32_t serverTimeAtOk = 0;         // the server's time in the last plan that came in (at lastOkMs)
  uint8_t clockFixes = 0;              // how often the clock was set right from it
  int32_t lastClockOffS = 0;           // by how much it was off then, and where it had its time from
  uint8_t lastClockSource = 0;
  uint32_t blockFree = 0;              // the largest free block, as last measured in the loop
  unsigned long blockMeasuredMs = 0;
  unsigned long fetchAtMs = 0;         // a fetch the relay called for ("L"): when; 0 = none
  uint32_t planMark = 0;
  bool planMarkKnown = false;
  uint16_t planCalls = 0;              // how often the relay called for a fetch since the start
  uint32_t wsClosingId = 0;            // the connection asked to close at the last check
  bool hadConfig = false;              // the config file had a part of ours at the start
  bool updating = false;               // a firmware update is running
  bool everTried = false;
  bool segmentsChecked = false;
  bool waitingForClock = false;
  uint8_t failures = 0;
  uint8_t lastSegmentCount = 0;
  unsigned long lastAttemptMs = 0;
  unsigned long lastOkMs = 0;
  unsigned long lastDecisionMs = 0;
  bool everOk = false;
  bool planFromFlash = false;
  uint32_t savedPlanTime = 0;          // "time" of the plan in flash
  int32_t clockSkewS = 0;              // lamp clock minus server clock at the last fetch
  uint32_t lastTookMs = 0;
  uint32_t lastStackFree = 0;
  uint32_t lastBlockFree = 0;         // largest free block just before the last TLS handshake of a fetch
  char lastError[72] = "";

  // the transition in progress
  Scene target = {};
  ZoneStep steps[ZONE_COUNT] = {};
  bool zonePending[ZONE_COUNT] = {};
  bool transitionRunning = false;        // zone by zone, with WLED's own segment transitions: only when the
                                         // pixels cannot be drawn (segments missing, or more pixels than MAX_DRAWN)
  // The transition drawn height by height. A pixel's values are what it shows before WLED's gamma.
  static const unsigned MAX_DRAWN = 160;
  struct Drawn {
    uint16_t pixel;
    uint8_t height;                      // 0 = the lowest of drawnHeights
    uint8_t from[4], to[4];              // r, g, b, w
  };
  Drawn drawn[MAX_DRAWN];
  uint16_t drawnCount = 0;
  uint8_t drawnHeights = 0;
  bool drawing = false;
  bool drawSettled = false;              // the transition is over and the lamp keeps drawing its pixels: a scene
                                         // per pixel cannot be left to the segments, they hold one colour each
  bool drawKeeps = false;                // this scene is per pixel: keep drawing when the transition is over
  Transition drawTransition = Transition::Fade;
  uint32_t drawDurationMs = 0;
  unsigned long drawStartMs = 0;
  unsigned long lastFrameMs = 0;
  // {"Domlamp":{"try":"candle_on"}}: play a transition now, then return to the scene of the moment
  bool tryPending = false;
  Transition tryKind = Transition::Fade;
  bool tryReturning = false;
  unsigned long tryReturnMs = 0;

  // "hold": something else drives the segments for a while (the web app linked to this lamp, lamplink.js).
  // It asks for a number of seconds and keeps asking; when it stops, the lamp returns to the tower by itself.
  bool held = false;
  bool linkDrawing = false;              // while held: the link's frame is drawn per pixel
  bool linkEffects = false;              // while held: the link set an effect in the zones' segments
  unsigned long holdStartMs = 0;
  uint32_t holdMs = 0;
  unsigned long transitionStartMs = 0;

  // ---- 0.2: what the lamp does by itself (kamer-protocol.md) ----
  Settings settings = defaultSettings();
  bool weSetOverride = false;            // live input is shut out by this usermod (realtimeOverride)
  unsigned long lastLiveCheckMs = 0;
  // the last frame of the link: what comes back when a notification or the wake is over
  LinkFrame lastLink = {};
  bool lastLinkValid = false;
  bool linkHeld = false;                 // the hold is the link's, not that of the direct link (JSON "hold")
  unsigned long lastLinkAtMs = 0;
  uint32_t lastLinkHoldMs = 0;
  unsigned long linkDownSinceMs = 0;     // 0 = the stream is up
  unsigned long linkUpSinceMs = 0;       // 0 = the stream is down
  unsigned long gaugeLoopAtMs = 0;       // the load gauge: when loop() last ran, and its longest standstill
  uint32_t gaugeLoopMaxMs = 0;
  // waking and going to sleep
  bool routineActive = false;
  Routine routineKind = Routine::None;
  RoutineState routineNow = {Routine::None, 0.0f, false, 0};
  unsigned long lastRoutineCheckMs = 0;
  // a notification: an effect on every zone for some seconds
  bool notifyPending = false;
  uint8_t notifyS = 0;
  Effect notifyEffect = {};
  bool notifying = false;
  unsigned long notifyEndMs = 0;
  bool resumePending = false;            // the notification is over: show again what was there
  // what the relay was told last
  uint8_t statusSent = 0;
  unsigned long statusReconnectMs = 0;

  static const char _name[];
  static const char _enabled[];
  static const char _planFile[];

  // ---- clock ----

  // ---- link through the server ----

  void configureLink() {
    linkWanted = false;
    if (!linkUrl.length()) return;
    if (!validLinkCode(linkCode.c_str())) {       // first use: a code of its own, kept in the settings
      static const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
      char code[LINK_CODE_LEN + 1];
      for (int k = 0; k < LINK_CODE_LEN; k++) code[k] = alphabet[esp_random() % 32];
      code[LINK_CODE_LEN] = 0;
      linkCode = code;
      configNeedsWrite = true;
    }
    String full = linkUrl;
    while (full.endsWith("/")) full.remove(full.length() - 1);
    full += F("/lamp/");
    full += linkCode;
    linkWanted = parseUrl(full.c_str(), linkParsed);
  }

  // Keeps the stream to the relay up and shows what arrives on it. A frame holds the segments as the direct
  // link does: the lamp returns to the tower by itself when the frames stop.
  void runLink() {
    linker.setClock(clockOk() ? toki.second() : 0);
    if (!linkWanted || updating) {
      if (linker.running()) linker.stop();
      return;
    }
    if (!freeing && !linker.running() && WLED_CONNECTED && millis() > 10000) linker.start(linkParsed, verifyCertificate, DOMLAMP_VERSION);
    linker.takeFollow();                           // an "F" to a lamp that follows asks nothing: it must not wait
                                                   // and switch following back on when that is turned off later
    Settings incoming;
    if (linker.takeSettings(incoming) && takeSettings(incoming, settings)) settingsChanged(true, false);
    uint8_t seconds = 0;
    Effect effect = {};
    if (linker.takeNotify(seconds, effect)) startNotify(seconds, effect);
    uint32_t mark;
    if (linker.takePlan(mark)) planMarkHeard(mark);
    LinkFrame frame;
    if (!linker.take(frame)) return;
    if (frame.end) {
      lastLinkValid = false;
      if (held && linkHeld) holdMs = 0;
      return;
    }
    // kept: it is what returns after a notification or the wake, for as long as it would have been held
    lastLink = frame;
    lastLinkValid = true;
    lastLinkAtMs = millis();
    lastLinkHoldMs = frame.hold_s ? frame.hold_s * 1000UL : LINK_HOLD_MS;
    if (notifying || routineActive) return;         // they rank above the link
    showLinkFrame(frame);
  }

  // A frame of the link on the lamp, held for as long as the link asked.
  void showLinkFrame(const LinkFrame &frame) {
    bool changed = false;
    linkDrawing = false;
    held = true;
    linkHeld = true;
    holdStartMs = lastLinkAtMs;
    holdMs = lastLinkHoldMs;
    if (frame.has_effects) {
      for (int z = 0; z < ZONE_COUNT; z++) changed |= applyEffect(z, frame.effects[z]);
      linkEffects = true;
      drawing = false;
      transitionRunning = false;
      if (changed) {
        strip.trigger();
        interfaceUpdateCallMode = CALL_MODE_WS_SEND;
      }
      return;
    }
    endEffects();
    if (frame.has_pixels && strip.getLengthTotal() == PIXEL_COUNT) {
      // per pixel: drawn as a scene is, with the short fade of the link, from what the strip shows now
      Change change = {};
      strlcpy(change.target.name, "link", sizeof(change.target.name));
      memcpy(change.target.zones, frame.zones, sizeof(frame.zones));
      memcpy(change.target.pixels, frame.pixels, sizeof(frame.pixels));
      change.target.has_pixels = true;
      change.transition = Transition::Fade;
      change.duration_ms = LINK_FADE_MS;
      startTransition(change);
      linkDrawing = drawing;
    }
    if (!linkDrawing) {
      for (int z = 0; z < ZONE_COUNT; z++) changed |= applyZone(z, frame.zones[z], LINK_FADE_MS);
      drawing = false;
    }
    transitionRunning = false;
    if (changed) {
      strip.trigger();
      interfaceUpdateCallMode = CALL_MODE_WS_SEND;
    }
  }

  // ---- 0.2: settings, waking and sleeping, notifications ----

  // The settings changed (over the link, or in the config). They are kept in the config; the schedule and
  // the strength count from now.
  // save: they are not in the config yet. tellRelay: they were made in the house, so the relay does not know them.
  void settingsChanged(bool save, bool tellRelay) {
    if (save) configNeedsWrite = true;
    if (routineActive) {                            // it may be over, or another one: start from what holds now
      routineActive = false;
      resumePending = true;
    }
    lastRoutineCheckMs = 0;
    lastLiveCheckMs = 0;
    director.reset();                               // the strength may differ
    linker.setStatus(settings.version, statusNow());
    // Settings that came over the link: the relay saw them go out and counts them as taken (link.py), so the
    // stream stays open. Opening it anew took the lamp about three seconds, in which a look sent to it was
    // lost (measured 10 Dec 2026). Settings made in the house the relay cannot know of: those it is told.
    if (tellRelay) linker.reconnect();
  }

  // The level of everything the lamp draws by itself, scaled by the strength of the settings.
  void dim(Scene &scene) const {
    if (settings.strength == 255) return;
    for (int z = 0; z < ZONE_COUNT; z++) scene.zones[z].level = scaleLevel(scene.zones[z].level, settings.strength);
    if (scene.has_pixels)
      for (int i = 0; i < PIXEL_COUNT; i++) scene.pixels[i].level = scaleLevel(scene.pixels[i].level, settings.strength);
  }

  // Light software (sACN, Art-Net, DDP, the realtime UDP of WLED) is let in or shut out with WLED's own
  // override, which a restart forgets: it is set again here. Only an override this usermod set is taken back.
  void applyLive(bool following) {
    if (millis() - lastLiveCheckMs < 1000 && lastLiveCheckMs) return;
    lastLiveCheckMs = millis() | 1;
    if (following && !(settings.flags & SETTING_LIVE)) {
      if (realtimeOverride != REALTIME_OVERRIDE_ALWAYS) {
        realtimeOverride = REALTIME_OVERRIDE_ALWAYS;
        weSetOverride = true;
        strip.trigger();
      }
    } else if (weSetOverride) {
      weSetOverride = false;
      if (realtimeOverride == REALTIME_OVERRIDE_ALWAYS) realtimeOverride = REALTIME_OVERRIDE_NONE;
    }
  }

  // A look the link holds for hours must not outlive the link: ten minutes without the stream ends it.
  void watchLink() {
    if (!linker.connected()) linkUpSinceMs = 0;
    else if (!linkUpSinceMs) linkUpSinceMs = millis() | 1;
    if (linker.connected()) linkDownSinceMs = 0;
    else if (!linkDownSinceMs) linkDownSinceMs = millis() | 1;
    // signed: "| 1" can put the mark one millisecond ahead of the clock, and unsigned that reads as 49 days
    if (lastLinkValid && linkDownSinceMs && (long)(millis() - linkDownSinceMs) > (long)LINK_DOWN_RELEASE_MS) {
      lastLinkValid = false;
      if (held && linkHeld) holdMs = 0;
    }
  }

  // 0 the plan, 1 held by the link, 2 waking, 3 sleeping, 4 a notification, 5 light software, 6 a look of its
  // own (following is off: a preset chosen in WLED).
  uint8_t statusNow() const {
    if (!enabled) return 6;
    if (realtimeMode != REALTIME_MODE_INACTIVE && !realtimeOverride) return 5;
    if (notifying) return 4;
    if (routineActive) return routineKind == Routine::Wake ? 2 : 3;
    return held ? 1 : 0;
  }

  // The relay reads the status from the address the stream is opened with, so telling it of another one
  // costs a new stream and the frames of a few seconds. That is spent on what lasts and what the server
  // cannot know: waking, sleeping and light software. Not on "held" (the server holds it itself) and not
  // on a notification (it is over before the stream is back).
  void reportStatus() {
    const uint8_t st = statusNow();
    linker.setStatus(settings.version, st);
    const uint8_t lasting = st == 1 || st == 4 ? 0 : st;
    if (lasting == statusSent || !linker.connected()) return;
    // Not right behind another TLS handshake: on a single core (C3) a handshake keeps the idle task from running,
    // and three in a row (the fetch, the stream, the stream again) passed the 10 s of the task watchdog. Seen 13 Dec
    // 2026: a lamp that started with sACN coming in restarted every 18 s (abort in task_wdt_isr).
    if (fetcher.busy() || !linkUpSinceMs || millis() - linkUpSinceMs < STATUS_SETTLE_MS) return;
    if (statusReconnectMs && millis() - statusReconnectMs < STATUS_RECONNECT_MS) return;
    statusSent = lasting;
    statusReconnectMs = millis() | 1;
    linker.reconnect();
  }

  void startNotify(uint8_t seconds, const Effect &effect) {
    notifyS = seconds;
    notifyEffect = effect;
    notifyPending = true;
  }

  // True while a notification has the lamp.
  bool runNotify() {
    if (notifyPending) {
      notifyPending = false;
      if ((settings.flags & SETTING_NOTIFY) && segmentsChecked) {
        drawing = false;
        linkDrawing = false;
        transitionRunning = false;
        for (int z = 0; z < ZONE_COUNT; z++) applyEffect(z, notifyEffect);
        linkEffects = true;                         // endEffects() takes the effect out again
        notifying = true;
        notifyEndMs = millis() + notifyS * 1000UL;
        strip.trigger();
        interfaceUpdateCallMode = CALL_MODE_WS_SEND;
      }
    }
    if (!notifying) return false;
    if ((long)(millis() - notifyEndMs) < 0) return true;
    notifying = false;
    endEffects();
    routineActive = false;                          // a wake or a night that is due starts again from here
    lastRoutineCheckMs = 0;
    resumePending = true;
    return false;
  }

  // After a notification, a wake or a night: what the link still holds comes back, otherwise the plan.
  void resume() {
    endEffects();
    if (lastLinkValid && millis() - lastLinkAtMs < lastLinkHoldMs) showLinkFrame(lastLink);
    else director.reset();
  }

  // True while the wake or the night of the settings has the lamp.
  bool runRoutine() {
    if (!lastRoutineCheckMs || millis() - lastRoutineCheckMs >= 250) {
      lastRoutineCheckMs = millis() | 1;
      const bool scheduled = settings.flags & (SETTING_WAKE | SETTING_SLEEP);
      routineNow = scheduled && clockOk()
        ? routineAt(settings, (weekday(localTime) + 5) % 7, hour(localTime) * 60 + minute(localTime), second(localTime))
        : RoutineState{Routine::None, 0.0f, false, 0};
    }
    if (routineNow.what == Routine::None) {
      if (routineActive) {
        routineActive = false;
        resumePending = true;
      }
      return false;
    }
    if (!segmentsChecked) return false;             // the segments are not there yet
    if (!routineActive || routineKind != routineNow.what) {
      routineActive = true;
      routineKind = routineNow.what;
      const bool wake = routineKind == Routine::Wake;
      endEffects();
      linkDrawing = false;
      Change change = {};
      strlcpy(change.target.name, wake ? "wake" : "night", sizeof(change.target.name));
      memcpy(change.target.zones, wake ? settings.wake_look : settings.night_look, sizeof(change.target.zones));
      dim(change.target);
      change.source = Source::None;
      // the wake rises from the roof down as the candle does, the night dims everything at once; both
      // from what the lamp shows at this moment, and over what is left of their time
      change.transition = wake ? Transition::CandleOn : Transition::Fade;
      change.duration_ms = routineNow.holding ? QUICK_FADE_MS : max((uint32_t)(routineNow.left_s * 1000UL), (uint32_t)QUICK_FADE_MS);
      startTransition(change);
    }
    return true;
  }

  static bool clockOk() { return toki.getTimeSource() != TOKI_TS_NONE && toki.second() >= MIN_VALID_UNIX; }

  // ---- segments ----

  uint8_t segmentsPerZone() const { return twoSided && !mergeSides ? 2 : 1; }

  // The segment of a zone: side 0 counts up from firstSegment; side 1 mirrors it, because the strip comes
  // back down the other face of the mast (zone 6 = segment 7, zone 0 = segment 13).
  // With merge-sides the segments count from the roof down (zone 6 = the first segment), so that WLED's
  // list of segments stands as the tower does.
  int segmentOf(int zone, int side) const {
    if (mergeSides) return firstSegment + (ZONE_COUNT - 1 - zone);
    return side == 0 ? firstSegment + zone : firstSegment + (2 * ZONE_COUNT - 1 - zone);
  }

  bool applyZone(int zone, const Zone &z, uint32_t durationMs) {
    // a dark zone keeps its segments, so the numbering of the others holds, but is black and fully dimmed
    const bool dark = darkMask & (1u << zone);
    const uint32_t color = dark ? BLACK : RGBW32(z.r, z.g, z.b, z.w);
    const uint8_t level = dark ? 0 : z.level;
    bool changed = false;
    for (int side = 0; side < segmentsPerZone(); side++) {
      const int id = segmentOf(zone, side);
      if (id >= strip.getSegmentsNum()) continue;
      Segment &seg = strip.getSegment(id);
      if (!seg.isActive()) continue;
      // frozen: a preset painted single pixels in this segment (WLED's "i"); the tower's scene takes it back
      if (seg.colors[0] == color && seg.opacity == level && seg.on && !seg.freeze) continue;
      // WLED's own segment transition does the fade; it has to start before the values change.
      // Its timer is 16 bits of milliseconds.
      seg.startTransition((uint16_t)min(durationMs, (uint32_t)65000), blendingStyle != TRANSITION_FADE);
      seg.colors[0] = color;
      seg.opacity = level;
      seg.on = true;
      seg.freeze = false;
      changed = true;
    }
    return changed;
  }

  // An effect of WLED's own in the segments of a zone, as the link asked for it. The same effect again
  // changes nothing, so it runs on while the link repeats itself as a sign of life.
  bool applyEffect(int zone, const Effect &e) {
    const bool dark = darkMask & (1u << zone);
    const uint8_t fx = e.fx < strip.getModeCount() ? e.fx : 0;
    const uint32_t first = dark ? BLACK : RGBW32(e.first[0], e.first[1], e.first[2], e.first[3]);
    const uint32_t second = dark ? BLACK : RGBW32(e.second[0], e.second[1], e.second[2], e.second[3]);
    const uint8_t level = dark ? 0 : e.level;
    bool changed = false;
    for (int side = 0; side < segmentsPerZone(); side++) {
      const int id = segmentOf(zone, side);
      if (id >= strip.getSegmentsNum()) continue;
      Segment &seg = strip.getSegment(id);
      if (!seg.isActive()) continue;
      if (seg.mode == fx && seg.speed == e.speed && seg.intensity == e.intensity && seg.palette == 0 && seg.colors[0] == first &&
          seg.colors[1] == second && seg.opacity == level && seg.on && !seg.freeze) continue;
      seg.startTransition(700, blendingStyle != TRANSITION_FADE);
      seg.freeze = false;
      seg.on = true;
      seg.setMode(fx);
      seg.setPalette(0);                              // the default: the effect keeps the white of its colours
      seg.speed = e.speed;
      seg.intensity = e.intensity;
      seg.colors[0] = first;
      seg.colors[1] = second;
      seg.opacity = level;
      changed = true;
    }
    return changed;
  }

  // Back to plain colours in the zones' segments, once the link's effects are over.
  void endEffects() {
    if (!linkEffects) return;
    linkEffects = false;
    for (int zone = 0; zone < ZONE_COUNT; zone++)
      for (int side = 0; side < segmentsPerZone(); side++) {
        const int id = segmentOf(zone, side);
        if (id >= strip.getSegmentsNum()) continue;
        Segment &seg = strip.getSegment(id);
        if (seg.isActive() && seg.mode != 0) seg.setMode(0);
      }
  }

  // A scene is shown per pixel when it has pixels and this strip is the one they are for.
  static bool perPixel(const Scene &scene) { return scene.has_pixels && strip.getLengthTotal() == PIXEL_COUNT; }

  // What a pixel shows in a scene, before WLED's gamma. `logical`: its place in WLED's list of pixels; with
  // merge-sides the LED map lays the strip's pixels in another order (mergedPixel).
  void shownIn(const Scene &scene, int zone, unsigned logical, float gamma, uint8_t out[4]) const {
    const unsigned onStrip = mergeSides ? mergedPixel(logical, PIXEL_COUNT) : logical;
    const Zone &q = perPixel(scene) && onStrip < PIXEL_COUNT ? scene.pixels[onStrip] : scene.zones[zone];
    out[0] = shownValue(q.r, q.level, gamma);
    out[1] = shownValue(q.g, q.level, gamma);
    out[2] = shownValue(q.b, q.level, gamma);
    out[3] = shownValue(q.w, q.level, gamma);
  }

  // True when every segment of the zones still holds what applyZone() gave it for the scene shown.
  bool segmentsAsSet() const {
    for (int zone = 0; zone < ZONE_COUNT; zone++) {
      const bool dark = darkMask & (1u << zone);
      const Zone &z = target.zones[zone];
      const uint32_t color = dark ? BLACK : RGBW32(z.r, z.g, z.b, z.w);
      const uint8_t level = dark ? 0 : z.level;
      for (int side = 0; side < segmentsPerZone(); side++) {
        const int id = segmentOf(zone, side);
        if (id >= strip.getSegmentsNum()) return false;
        const Segment &seg = strip.getSegment(id);
        if (!seg.isActive() || seg.colors[0] != color || seg.opacity != level || !seg.on || seg.freeze) return false;
      }
    }
    return true;
  }

  // One row of `drawn` per pixel of the zones: its height, what it shows now and what it shows in `to`.
  // from: the scene to start from, or nullptr for what the strip shows at this moment (also when a
  // transition is cut short by the next one). False when the pixels cannot be drawn.
  bool buildDrawn(const Scene &to, const Scene *from) {
    const float gamma = gammaCorrectCol ? gammaCorrectVal : 1.0f;
    unsigned count = 0, base = 0;
    for (int z = 0; z < ZONE_COUNT; z++) {
      unsigned own = 0;                              // the heights of this zone: the pixels of its first segment
      const bool dark = darkMask & (1u << z);
      for (int side = 0; side < segmentsPerZone(); side++) {
        const int id = segmentOf(z, side);
        if (id >= strip.getSegmentsNum()) return false;
        const Segment &seg = strip.getSegment(id);
        if (!seg.isActive() || seg.stop <= seg.start) return false;
        const unsigned len = seg.stop - seg.start;
        const unsigned group = seg.groupLength() ? seg.groupLength() : 1;      // pixels that share a height
        const unsigned heights = (len + group - 1) / group;
        if (side == 0) own = heights;
        for (unsigned j = 0; j < len; j++) {         // j counts up from the lower end of the zone
          if (count >= MAX_DRAWN) return false;
          const unsigned h = base + (heights == own ? j / group : (j / group) * own / heights);
          if (h > 250) return false;
          Drawn &d = drawn[count++];
          d.pixel = side == 0 ? seg.start + j : seg.stop - 1 - j;      // the second segment runs back down
          d.height = (uint8_t)h;
          const uint32_t now = strip.getPixelColorNoMap(d.pixel);
          const uint8_t shown[4] = {R(now), G(now), B(now), W(now)};
          uint8_t to4[4] = {0, 0, 0, 0}, from4[4] = {0, 0, 0, 0};
          if (!dark) {
            shownIn(to, z, d.pixel, gamma, to4);
            if (from) shownIn(*from, z, d.pixel, gamma, from4);
          }
          for (int c = 0; c < 4; c++) {
            d.from[c] = from ? from4[c] : shown[c];
            d.to[c] = to4[c];
          }
        }
      }
      base += own;
    }
    drawnCount = (uint16_t)count;
    drawnHeights = (uint8_t)base;
    return count > 0;
  }

  // from: see buildDrawn.
  void startTransition(const Change &change, const Scene *from = nullptr) {
    target = change.target;
    transitionRunning = false;
    drawing = false;
    if (change.duration_ms > 0 && buildDrawn(change.target, from)) {
      // The segments take the new scene at once: the web UI shows it, and it is what stays when the
      // drawing is done or is cut short. Until then every frame is drawn over them.
      for (int z = 0; z < ZONE_COUNT; z++) applyZone(z, target.zones[z], 0);
      drawTransition = change.transition;
      drawDurationMs = change.duration_ms;
      drawStartMs = lastFrameMs = millis();
      drawing = true;
      drawSettled = false;
      drawKeeps = perPixel(change.target);
      strip.trigger();
      interfaceUpdateCallMode = CALL_MODE_WS_SEND;
      return;
    }
    schedule(change.transition, change.duration_ms, steps);
    for (int z = 0; z < ZONE_COUNT; z++) zonePending[z] = true;
    transitionRunning = true;
    transitionStartMs = millis();
  }

  // Keeps the frames coming while a transition is drawn: a still scene is only redrawn now and then.
  void runDrawing() {
    if (!drawing) return;
    const unsigned long now = millis();
    if (drawSettled) return;                         // every frame WLED sends is drawn over, none is asked for
    if (now - drawStartMs >= drawDurationMs) {
      if (drawKeeps) drawSettled = true;             // per pixel: the segments cannot show this
      else drawing = false;                          // the segments show the same from here on
      strip.trigger();
    } else if (now - lastFrameMs >= 20) {
      lastFrameMs = now;
      strip.trigger();
    }
  }

  // {"Domlamp":{"try":...}}: a transition played now, whatever the time of day. Going on starts from dark,
  // going out from light; three seconds after it the lamp returns to the scene of the moment.
  void startTry() {
    bool lit = false;
    for (int z = 0; z < ZONE_COUNT; z++) lit |= target.zones[z].level > 0 && (target.zones[z].r | target.zones[z].g | target.zones[z].b | target.zones[z].w);
    const Scene light = lit ? target : fallbackScene(true, fallbackLevel);
    const Scene dark = fallbackScene(false, 0);
    Change change = {};
    change.transition = tryKind;
    change.duration_ms = tryKind == Transition::Fade ? 5000 : 30000;
    change.target = tryKind == Transition::CandleOff ? dark : light;
    startTransition(change, tryKind == Transition::CandleOff ? &light : &dark);
    tryReturning = true;
    tryReturnMs = millis() + change.duration_ms + 3000;
  }

  void runTransition() {
    if (!transitionRunning) return;
    const uint32_t elapsed = millis() - transitionStartMs;
    bool anyPending = false, changed = false;
    for (int z = 0; z < ZONE_COUNT; z++) {
      if (!zonePending[z]) continue;
      if (elapsed >= steps[z].delay_ms) {
        changed |= applyZone(z, target.zones[z], steps[z].duration_ms);
        zonePending[z] = false;
      } else {
        anyPending = true;
      }
    }
    transitionRunning = anyPending;
    if (changed) {
      strip.trigger();
      // Tell the web UI. Not stateUpdated(): that restarts every segment's transition with WLED's
      // default time, which would cut a candle short.
      interfaceUpdateCallMode = CALL_MODE_WS_SEND;
    }
  }

  // The LED map that goes with merge-sides. The strip runs up one face of the mast and down the other, so
  // pixel h and pixel total - 1 - h sit at the same height; the map lays them next to each other (logical
  // 2h and 2h + 1). Made when merge-sides is on and there is no map yet, and made anew when the strip has
  // another length than the map this firmware made (a strip set to 30 pixels first and 44 later kept the
  // map of 30: pixels paired at the wrong height, the last 14 left out; found 7 Dec 2026). Removed again
  // when merge-sides is off, but only a map this firmware made itself (its name says so). A map of the
  // user's own is never touched.
  void applyLedmap() {
    static const char file[] = "/ledmap.json";
    static const char mark[] = "domlamp op-neer";
    bool ours = false;
    const bool exists = WLED_FS.exists(file);
    if (exists) {
      File f = WLED_FS.open(file, "r");
      char head[64];
      const size_t n = f ? f.readBytes(head, sizeof(head) - 1) : 0;
      head[n] = 0;
      if (f) f.close();
      ours = strstr(head, mark) != nullptr;
    }
    const unsigned total = strip.getLengthTotal();
    bool stale = false;                       // ours, but for a strip of another length
    if (exists && ours && mergeSides) {
      File f = WLED_FS.open(file, "r");
      unsigned entries = 0;
      bool inMap = false;
      while (f && f.available()) {
        const char c = (char)f.read();
        if (c == '[') { inMap = true; entries = 1; }
        else if (c == ']') break;
        else if (c == ',' && inMap) entries++;
      }
      if (f) f.close();
      stale = entries != total;
    }
    if (mergeSides && (!exists || stale)) {
      File f = WLED_FS.open(file, "w");
      if (!f) return;
      f.printf("{\"n\":\"%s\",\"map\":[", mark);
      for (unsigned i = 0; i < total; i++) {
        f.printf(i ? ",%u" : "%u", mergedPixel(i, total));
      }
      f.print("]}");
      f.close();
      strip.deserializeMap();
    } else if (!mergeSides && ours) {
      WLED_FS.remove(file);
      strip.deserializeMap();
    }
  }

  // Segments by the height of each room (defaultSegment) as a start, only on a WLED that still has its single default segment.
  void createDefaultSegments() {
    const unsigned needed = ZONE_COUNT * segmentsPerZone();
    if (!createSegments || strip.getSegmentsNum() != 1 || firstSegment > 1) return;
    const unsigned total = strip.getLengthTotal();
    if (total < needed || firstSegment + needed > WS2812FX::getMaxSegments()) return;
    strip.suspend();
    strip.waitForIt();
    const bool two = segmentsPerZone() == 2;
    for (unsigned j = 0; j < needed; j++) {
      unsigned start = 0, stop = 0;
      // the zone of segment j: up and then back down the strip, or (merged) from the roof to the foot
      const int zone = mergeSides ? (int)(ZONE_COUNT - 1 - j) : j < ZONE_COUNT ? (int)j : (int)(2 * ZONE_COUNT - 1 - j);
      defaultSegment(total, two, two ? j : (unsigned)zone, start, stop);
      const unsigned id = firstSegment + j;
      if (id < strip.getSegmentsNum()) strip.getSegment(id).setGeometry(start, stop);
      else strip.appendSegment(start, stop);
      if (id >= strip.getSegmentsNum()) break;
      char label[32];
      snprintf_P(label, sizeof(label), two ? (j < ZONE_COUNT ? PSTR("%s op") : PSTR("%s neer")) : PSTR("%s"),
                 ZONE_NAMES[zone]);
      Segment &seg = strip.getSegment(id);
      if (mergeSides) seg.setGeometry(start, stop, 2, 0);        // the two pixels of a height as one
      seg.setName(label);
      // A segment made with appendSegment() does not know yet what its LEDs can do. Without this WLED took
      // it for an on/off segment and forced its colour to full white on all four channels (seen on the
      // first lamp, 25 Nov 2026: info "seglc" 3 for segment 0 and 0 for the other thirteen).
      seg.refreshLightCapabilities();
      seg.colors[0] = BLACK;       // dark until the first scene fades in
      seg.opacity = 0;
    }
    strip.resume();
    stateChanged = true;
    DEBUG_PRINTF_P(PSTR("Domlamp: created %u default segments\n"), needed);
  }

  // ---- the plan in flash ----

  void loadPlan() {
    if (!WLED_FS.exists(FPSTR(_planFile))) return;
    File f = WLED_FS.open(FPSTR(_planFile), "r");
    if (!f) return;
    const size_t size = f.size();
    uint8_t *buf = size > 0 && size <= PACKED_PLAN_MAX ? static_cast<uint8_t *>(malloc(size)) : nullptr;
    if (buf && f.read(buf, size) == size && unpackPlan(buf, size, plan)) {
      planFromFlash = true;
      savedPlanTime = plan.time;
    }
    free(buf);
    f.close();
  }

  // Flash wear: at most one write of under 2 kB every persistHours, measured on the plan's own clock, so
  // a lamp that keeps restarting does not write more often either.
  void maybeSavePlan() {
    if (persistHours == 0 || !plan.valid) return;
    if (savedPlanTime != 0 && plan.time >= savedPlanTime && plan.time - savedPlanTime < persistHours * 3600UL) return;
    uint8_t *buf = static_cast<uint8_t *>(malloc(PACKED_PLAN_MAX));
    if (!buf) return;
    const size_t size = packPlan(plan, buf, PACKED_PLAN_MAX);
    if (size) {
      File f = WLED_FS.open(FPSTR(_planFile), "w");
      if (f) {
        if (f.write(buf, size) == size) savedPlanTime = plan.time;
        f.close();
      }
    }
    free(buf);
  }

  // ---- fetching ----

  void handleFetchResult() {
    const FetchResult *result = fetcher.take();
    if (!result) return;
    lastTookMs = result->took_ms;
    lastStackFree = result->stack_free;
    lastBlockFree = result->block_free;
    const bool wasFreeing = freeing;
    freeing = false;                               // whatever came of it, the stream may open again
    if (!result->ok) {
      if (failures < 250) failures++;
      strlcpy(lastError, result->error, sizeof(lastError));
      DEBUG_PRINTF_P(PSTR("Domlamp: fetch failed: %s\n"), lastError);
      if (!wasFreeing) freeForFetch();
      return;
    }
    plan = result->plan;
    planFromFlash = false;
    failures = 0;
    lastError[0] = 0;
    everOk = true;
    lastOkMs = millis();
    serverTimeAtOk = plan.time;
    if (clockOk()) {
      clockSkewS = (int32_t)(toki.second() - plan.time);
    } else {
      // No clock of its own (NTP off or unreachable): the server's will do. A low-ranking source, so NTP
      // and the browser still overrule it. The plan is written every half minute, so this runs a little late.
      toki.setTime(plan.time, TOKI_NO_MS_ACCURACY, TOKI_TS_SEC);
      updateLocalTime();
      clockSkewS = 0;
    }
    maybeSavePlan();
  }

  // The heap can get so broken up that no piece is left for a TLS connection, though enough is free in all:
  // pages left open on the lamp's own address did it on 14 Dec 2026, and the fetch then failed for two hours
  // with the stream to the relay open all the while. Closing that stream gives back its piece; the fetch goes
  // first and the stream opens again after it (by hand that brought the lamp back at once).
  void freeForFetch() {
    if (failures < FREE_AFTER_FAILURES || !strstr(lastError, "memory") || !linker.running()) return;
    if (lastFreedMs && millis() - lastFreedMs < FREE_EVERY_MS) return;
    freeing = true;
    freeingSinceMs = lastFreedMs = millis();
    if (freedCount < 65535) freedCount++;
    linker.stop();
    DEBUG_PRINTLN(F("Domlamp: the stream is closed to make room for the fetch"));
  }

  // The relay tells the mark of the server's plan when the stream opens and when the plan changes. Another mark
  // than the last one: fetch, some seconds from now (not every lamp at the same moment, and not in the middle
  // of what the relay sends next). The first mark after a fetch that just succeeded only gets remembered.
  // The clock against the server's: the time in the last plan that came in, plus what has passed since. A lamp
  // whose clock is more than an hour off (one stood at 2030 on 14 Dec 2026, cause unknown) fails every TLS
  // handshake on the certificate's dates and would stay in its fallback until someone pulls the plug. Set it
  // right from the server's time and ask NTP again.
  void checkClock() {
    if (!serverTimeAtOk || !clockOk()) return;
    const uint32_t expected = serverTimeAtOk + (millis() - lastOkMs) / 1000UL;
    const int32_t off = (int32_t)(toki.second() - expected);
    if (off < 3600 && off > -3600) return;
    lastClockOffS = off;
    lastClockSource = toki.getTimeSource();
    toki.setTime(expected, TOKI_NO_MS_ACCURACY, TOKI_TS_SEC);
    updateLocalTime();
    ntpLastSyncTime = NTP_NEVER;                 // WLED's own sign for "not synced yet": it asks again
    if (clockFixes < 255) clockFixes++;
    DEBUG_PRINTLN(F("Domlamp: the clock was more than an hour off and is set from the server's time"));
  }

  void planMarkHeard(uint32_t mark) {
    if (planMarkKnown && mark == planMark) return;
    const bool justFetched = !planMarkKnown && lastOkMs && millis() - lastOkMs < 120000UL;
    planMark = mark;
    planMarkKnown = true;
    if (justFetched) return;
    fetchAtMs = millis() + 3000UL + (esp_random() % 42000UL);
    if (!fetchAtMs) fetchAtMs = 1;
    if (planCalls < 65535) planCalls++;
  }

  // Following is off (a preset chosen in WLED): the stream to the relay stays up all the same, so that the
  // lamp can be reached from the browser. It tells the relay it plays a look of its own (status 6) and shows
  // nothing that arrives, until the browser takes it over ("F"): then it follows again, and what comes behind
  // the "F" is shown as always. Until 14 Dec 2026 the stream closed with the following, and the only way back
  // was WLED's own page.
  void ownLink() {
    linker.setClock(clockOk() ? toki.second() : 0);
    if (!linkWanted) {
      if (linker.running()) linker.stop();
      return;
    }
    if (!linker.running() && WLED_CONNECTED && millis() > 10000) linker.start(linkParsed, verifyCertificate, DOMLAMP_VERSION);
    watchLink();
    reportStatus();
    if (linker.takeFollow()) {
      enabled = true;
      director.reset();                              // show the scene again, whatever the preset left
      everTried = false;                             // and fetch a fresh plan
      stateChanged = true;
      return;                                        // the frame behind the "F" stays for runLink()
    }
    uint32_t mark;
    linker.takePlan(mark);                           // the plan is fetched anyway when the following starts again
    LinkFrame frame;
    linker.take(frame);                              // not shown, and not kept for later
  }

  void maybeFetch() {
    if (fetcher.busy() || !urlValid || !WLED_CONNECTED || millis() < 8000) return;
    const uint32_t base = intervalS ? intervalS : (plan.valid && !planFromFlash ? plan.next_s : 60);
    if (freeing) {
      // wait for the stream's task to end and give its memory back, at most ten seconds; then fetch at once
      if (linker.running() && millis() - freeingSinceMs < 10000) return;
    } else if (fetchAtMs && !failures) {
      if ((long)(millis() - fetchAtMs) < 0) return;            // called by the relay: at the moment drawn for it
    } else if (everTried && millis() - lastAttemptMs < pollDelay(base, failures) * 1000UL) return;
    fetchAtMs = 0;
    // A certificate can only be checked against a known date.
    waitingForClock = parsedUrl.tls && verifyCertificate && !clockOk();
    if (waitingForClock) return;
    FetchRequest request;
    request.url = parsedUrl;
    request.verify = verifyCertificate;
    request.now = toki.second();
    everTried = true;
    lastAttemptMs = millis();
    if (!fetcher.start(request)) {
      const FetchResult *result = fetcher.take();   // the task could not be made
      if (result) strlcpy(lastError, result->error, sizeof(lastError));
      if (failures < 250) failures++;
      freeing = false;
    }
  }

  void decide() {
    if (millis() < 3000) return;                    // let WLED apply its boot preset first
    if (!segmentsChecked) {
      segmentsChecked = true;
      applyLedmap();
      createDefaultSegments();
      director.reset();
    }
    if (strip.getSegmentsNum() != lastSegmentCount) {   // segments added or removed: show the scene on them
      lastSegmentCount = strip.getSegmentsNum();
      director.reset();
    }
    Inputs in;
    in.now = clockOk() ? toki.second() : 0;
    in.minute_of_day = clockOk() ? hour(localTime) * 60 + minute(localTime) : -1;
    in.fallback_on_min = parseClockTime(fallbackOn.c_str());
    in.fallback_off_min = parseClockTime(fallbackOff.c_str());
    if (in.fallback_on_min < 0) in.fallback_on_min = 17 * 60;
    if (in.fallback_off_min < 0) in.fallback_off_min = 23 * 60;
    in.fallback_level = fallbackLevel;
    Change change;
    if (director.update(&plan, in, change)) {
      dim(change.target);
      startTransition(change);
    }
  }

  static void addInfoRow(JsonObject &user, const __FlashStringHelper *label, const String &text) {
    JsonArray row = user.createNestedArray(label);
    row.add(text);
  }

  static String ago(unsigned long sinceMs) {
    const unsigned long s = (millis() - sinceMs) / 1000;
    if (s < 120) return String(s) + F(" s ago");
    if (s < 7200) return String(s / 60) + F(" min ago");
    return String(s / 3600) + F(" h ago");
  }

 public:
  void setup() override {
    urlValid = parseUrl(url.c_str(), parsedUrl);
    darkMask = parseZoneList(darkZones.c_str());   // also on a lamp without a config file yet
    configureLink();
    loadPlan();
    esp_register_freertos_idle_hook_for_cpu(gaugeIdleHook, 0);
    ledsBusyHook() = [] { return strip.isUpdating(); };
    // A lamp without a config of ours (first start): light software addresses four channels per pixel, as the
    // strip is RGBW; WLED's own default is three (Tom, 13 Dec 2026). Here and not in readFromConfig(): WLED does
    // not call that at all while the config file has no usermod part (found on five fresh lamps, 14 Dec 2026).
    // The first save of the settings (the wifi) stores it; from then on the config has our part and this is skipped.
    // The same first start: full brightness. WLED's own default is half (128), and the plan's levels and the
    // 2 A limit already decide how bright the lamp is (Tom, 14 Dec 2026).
    if (!hadConfig) {
      DMXMode = DMX_MODE_MULTIPLE_RGBW;
      briS = 255;
      briLast = 255;
      if (bri) bri = 255;
    }
    initDone = true;
  }

  void loop() override {
    if (!initDone) return;
    clockOfLoop = toki.second();
    // Every page or app connected to the lamp's own address keeps memory, and WLED allows eight of them: with
    // three open the fetch no longer found room (14 Dec 2026). Our own site comes in through the relay and needs
    // none, so two is enough: the lamp's page and one app. One more closes the oldest, one per second.
    // The oldest is asked to close; one that does not answer within a second (a page gone without a goodbye
    // still counts as connected) is cut off.
    // The largest free block for the info page, measured here every five seconds between two frames and not
    // at every request: the measurement walks the heap with interrupts off, and a page that asks often made
    // the LEDs flash (filmed, 14 Dec 2026: 18 flashes in ten minutes at ten requests a second, none without).
    if (millis() - blockMeasuredMs >= 5000 && !strip.isUpdating()) {
      blockMeasuredMs = millis();
      blockFree = ESP.getMaxAllocHeap();
    }
    if (millis() - wsCheckedMs >= 1000) {
      wsCheckedMs = millis();
      checkClock();
      if (ws.count() > MAX_WS_CLIENTS) {
        for (const auto &c : ws.getClients()) {
          if (c->status() != WS_CONNECTED) continue;
          if (c->id() == wsClosingId) { if (c->client()) c->client()->close(true); }
          else { wsClosingId = c->id(); c->close(1013); }       // 1013: try again later
          break;
        }
      } else wsClosingId = 0;
    }
    // The layout of the lamp does not wait for "follow": a lamp that starts with following off (a preset of
    // its own look) needs its LED map and its segments all the same. Three seconds in, after a boot preset.
    if (!segmentsChecked && !updating && millis() >= 3000) {
      segmentsChecked = true;
      applyLedmap();
      createDefaultSegments();
      director.reset();
    }
    if (!enabled || updating) {
      if (updating && linker.running()) linker.stop();
      gaugeLoopAtMs = millis();                      // not a standstill of the loop: it just does not get further than here
      freeing = false;
      drawing = tryPending = tryReturning = false;
      routineActive = notifying = notifyPending = resumePending = false;
      applyLive(false);                             // not following: live input is WLED's own business again
      if (!updating) ownLink();
      return;
    }
    handleFetchResult();
    maybeFetch();
    applyLive(true);
    runLink();
#if CONFIG_FREERTOS_UNICORE
    // WLED's loop only yields, and that gives nothing to a task of a lower priority: on a single core the idle
    // task then ran once in 2 s, and every TLS handshake cost it some of those turns (6 to 8 s without one at
    // the start, where the task watchdog restarts the lamp at 10 s). A tick of sleep per round lets it run in
    // between; the light keeps its 43 frames per second. Measured on a C3, 13 Dec 2026.
    delay(1);
#endif
    {                                              // the load gauge
      const unsigned long nowMs = millis();
      if (gaugeLoopAtMs && nowMs - gaugeLoopAtMs > gaugeLoopMaxMs) gaugeLoopMaxMs = nowMs - gaugeLoopAtMs;
      gaugeLoopAtMs = nowMs;
    }
    watchLink();
    reportStatus();
    // the ranking (kamer-protocol.md): a notification, then waking and sleeping, then the link, then the plan
    if (runNotify()) return;
    if (runRoutine()) {
      resumePending = false;
      tryPending = tryReturning = false;
      runTransition();
      runDrawing();
      return;
    }
    if (resumePending) {
      resumePending = false;
      resume();
    }
    if (held) {
      tryPending = tryReturning = false;
      if (!linkDrawing) drawing = false;            // whoever holds the lamp has the pixels
      if (millis() - holdStartMs < holdMs) {        // the plan is still fetched, the segments are left alone
        runDrawing();
        return;
      }
      held = false;
      linkDrawing = false;
      endEffects();
      transitionRunning = false;
      director.reset();                             // show the tower's scene again
    }
    if (tryPending) {
      tryPending = false;
      startTry();
    } else if (tryReturning) {
      if ((long)(millis() - tryReturnMs) >= 0) {
        tryReturning = false;
        director.reset();
      }
    } else if (millis() - lastDecisionMs >= 250) {
      lastDecisionMs = millis();
      decide();
    }
    runTransition();
    runDrawing();
  }

  // Called for every frame, after WLED has blended its segments and before the pixels go out.
  void handleOverlayDraw() override {
    // live input has the strip, unless it is shut out (then WLED shows its segments, and this goes on top)
    if (!drawing || (realtimeMode != REALTIME_MODE_INACTIVE && !realtimeOverride)) return;
    const uint32_t t = drawSettled ? drawDurationMs : millis() - drawStartMs;
    for (unsigned i = 0; i < drawnCount; i++) {
      const Drawn &d = drawn[i];
      const float x = heightProgress(drawTransition, drawDurationMs, d.height, drawnHeights, t);
      strip.setPixelColor(d.pixel, RGBW32(blendShown(d.from[0], d.to[0], x), blendShown(d.from[1], d.to[1], x),
                                          blendShown(d.from[2], d.to[2], x), blendShown(d.from[3], d.to[3], x)));
    }
  }

  // Free the memory and the network for a firmware update.
  void onUpdateBegin(bool init) override { updating = init; }

  // A boot preset may arrive after the first scene was shown; in the first seconds any change of state
  // makes the scene show again. After that a change by hand is left alone until the next change of scene.
  // A change by hand in the middle of a transition shows at once: the drawing stops. A change that leaves
  // the zones' segments as the scene set them (the brightness, another segment) does not stop it.
  void onStateChange(uint8_t mode) override {
    (void)mode;
    if (millis() < 15000) director.reset();
    else if (!segmentsAsSet()) drawing = false;
  }

  void addToJsonInfo(JsonObject &root) override {
    JsonObject user = root["u"];
    if (user.isNull()) user = root.createNestedObject("u");

    JsonArray head = user.createNestedArray(F("Dom tower"));
    String button = F("<button class=\"btn btn-xs\" onclick=\"requestJson({");
    button += FPSTR(_name);
    button += F(":{");
    button += FPSTR(_enabled);
    button += enabled ? F(":false}});\">") : F(":true}});\">");
    button += F("<i class=\"icons");
    button += enabled ? F(" on") : F(" off");
    button += F("\">&#xe08f;</i></button>");
    head.add(button);
    head.add(!enabled ? F(" not following") : notifying ? F(" showing a notification") : routineActive ? (routineKind == Routine::Wake ? F(" waking") : F(" night"))
             : held ? F(" held by a linked app") : F(" following"));
    if (!enabled) return;

    String scene = director.sceneName();
    if (director.source() == Source::Plan) scene += planFromFlash ? F(" (stored plan)") : F(" (plan)");
    else if (!clockOk()) scene += F(" (no clock)");
    if (target.has_pixels) scene += perPixel(target) ? (drawing ? F(", per pixel") : F(", per pixel but changed by hand")) : F(", per zone: the strip is not 44 pixels");
    addInfoRow(user, F("Dom scene"), scene);

    const uint32_t nowS = clockOfLoop;   // not toki.second(): this is the web task
    if (nowS >= MIN_VALID_UNIX && director.source() == Source::Plan) {
      const Entry *next = nextEntry(plan, nowS);
      if (next) {
        const uint32_t s = next->at - nowS;
        char text[48];
        snprintf_P(text, sizeof(text), PSTR("%s in %u h %02u min"), next->scene.name, (unsigned)(s / 3600),
                   (unsigned)(s % 3600 / 60));
        addInfoRow(user, F("Dom next"), text);
      }
    }

    String fetch;
    if (everOk) {
      fetch = ago(lastOkMs);
      fetch += F(", ");
      fetch += lastTookMs;
      fetch += F(" ms");
    } else {
      fetch = F("never");
    }
    if (planCalls) {
      fetch += F("; called by the relay ");
      fetch += planCalls;
      fetch += 'x';
    }
    addInfoRow(user, F("Dom last fetch"), fetch);

    String error;
    if (!urlValid) error = F("the URL in the settings is not valid");
    else if (lastError[0]) error = lastError;
    else if (waitingForClock) error = F("waiting for the clock (switch on NTP)");
    else if (!WLED_CONNECTED) error = F("no network");
    if (error.length()) {
      if (failures > 1) {
        error += F(" (");
        error += failures;
        error += F("x)");
      }
      addInfoRow(user, F("Dom error"), error);
    }
    {
      // where the clock has its time from (WLED's ranking), so that a wrong clock can be traced to its source
      const uint8_t src = toki.getTimeSource();
      String clock = src >= TOKI_TS_NTP ? F("NTP") : src >= TOKI_TS_UDP_NTP ? F("another WLED (NTP)") : src == TOKI_TS_JSON ? F("set over the API")
                   : src == TOKI_TS_RTC ? F("RTC") : src == TOKI_TS_SEC ? F("the server's plan") : src == TOKI_TS_NONE ? F("none") : F("another WLED");
      clock += F(" (source ");
      clock += src;
      clock += ')';
      if (everOk && (clockSkewS > 120 || clockSkewS < -120)) {
        clock += F("; ");
        clock += clockSkewS;
        clock += F(" s from the server's at the last fetch");
      }
      if (clockFixes) {
        clock += F("; set right ");
        clock += clockFixes;
        clock += F("x, last time it was ");
        clock += lastClockOffS;
        clock += F(" s off with source ");
        clock += lastClockSource;
      }
      addInfoRow(user, F("Dom clock"), clock);
    }
    if (linkUrl.length()) {
      String link = linkCode;
      if (!linkWanted) link += F(", the relay address is not valid");
      else if (linker.connected()) link += F(", online");
      else if (linker.error()[0]) { link += F(", "); link += linker.error(); }
      else link += F(", connecting");
      link += F(" (");
      link += linker.frames();
      link += F(" frames, ");
      link += linker.connects();
      link += F(" connects)");
      addInfoRow(user, F("Dom link code"), link);
    }
    {
      char text[96];
      char wake[8] = "off", sleep[8] = "off";
      if (settings.flags & SETTING_WAKE) snprintf_P(wake, sizeof(wake), PSTR("%02u:%02u"), settings.wake_hour, settings.wake_minute);
      if (settings.flags & SETTING_SLEEP) snprintf_P(sleep, sizeof(sleep), PSTR("%02u:%02u"), settings.sleep_hour, settings.sleep_minute);
      snprintf_P(text, sizeof(text), PSTR("v%u: wake %s, sleep %s, live input %s, notifications %s, strength %u%%"), settings.version, wake, sleep,
                 settings.flags & SETTING_LIVE ? "on" : "off", settings.flags & SETTING_NOTIFY ? "on" : "off", (unsigned)((settings.strength * 100 + 127) / 255));
      addInfoRow(user, F("Dom settings"), text);
    }
    addInfoRow(user, F("Dom firmware"), F(DOMLAMP_VERSION));
    if (everTried && lastStackFree) {
      String stack = String(lastStackFree);
      stack += F(" B unused");
      addInfoRow(user, F("Dom fetch stack"), stack);
    }
    // The heap now and what the last fetch found for its TLS handshake: a second TLS connection next to
    // the link needs one block for its buffers, so the largest block tells more than the total.
    String memory = String(ESP.getFreeHeap());
    memory += F(" B free, largest block ");
    memory += blockFree;
    memory += F(" B");
    if (lastBlockFree) {
      memory += F("; ");
      memory += lastBlockFree;
      memory += F(" B before the last fetch");
    }
    if (freedCount) {
      memory += F("; the stream was closed for the fetch ");
      memory += freedCount;
      memory += F("x");
    }
    addInfoRow(user, F("Dom memory"), memory);
    // the load gauge; the idle time still running counts too, so a standstill shows while it lasts
    const uint32_t idleNow = gaugeIdleAtUs ? (uint32_t)((esp_timer_get_time() - gaugeIdleAtUs) / 1000) : 0;
    String load = F("idle task kept waiting ");
    const uint32_t idleMax = gaugeIdleMaxMs;
    load += idleMax > idleNow ? idleMax : idleNow;
    load += F(" ms at most (watchdog at 10000), loop stood still ");
    load += gaugeLoopMaxMs;
    load += F(" ms at most, least free heap ");
    load += ESP.getMinFreeHeap();
    load += F(" B");
    addInfoRow(user, F("Dom load"), load);
    // the idle task: how often it ran, and its last long waits as "start+length" in ms since the start
    String waits = String(gaugeIdleRuns);
    waits += F(" runs at ");
    waits += millis();
    waits += F(" ms, ");
    waits += gaugeLongCount;
    waits += F(" long waits:");
    const uint32_t have = gaugeLongCount < 8 ? gaugeLongCount : 8;
    for (uint32_t k = 0; k < have; k++) {
      const uint32_t at = (gaugeLongCount - have + k) % 8;
      waits += ' ';
      waits += gaugeLongAtMs[at];
      waits += '+';
      waits += gaugeLongMs[at];
    }
    addInfoRow(user, F("Dom idle"), waits);
  }

  // {"Domlamp":{"enabled":false}} in the JSON API or in a preset switches following off, true on again.
  void addToJsonState(JsonObject &root) override {
    if (!initDone) return;
    JsonObject um = root[FPSTR(_name)];
    if (um.isNull()) um = root.createNestedObject(FPSTR(_name));
    um[FPSTR(_enabled)] = enabled;
    um[F("sv")] = settings.version;                 // the version of the settings (0.2)
    um[F("st")] = statusNow();
    // what the lamp draws itself at this moment, per pixel along WLED's list (rrggbbww in hex, before gamma
    // and brightness); absent when the segments show the scene. For checking a look from outside.
    if (drawing && drawnCount <= PIXEL_COUNT) {
      static const char hex[] = "0123456789abcdef";
      char text[PIXEL_COUNT * 8 + 1];
      memset(text, '0', sizeof(text) - 1);
      text[drawnCount * 8] = 0;
      for (unsigned i = 0; i < drawnCount; i++) {
        const Drawn &d = drawn[i];
        if (d.pixel >= drawnCount) continue;
        const uint32_t c = strip.getPixelColorNoMap(d.pixel);
        const uint8_t v[4] = {R(c), G(c), B(c), W(c)};
        for (int k = 0; k < 4; k++) {
          text[d.pixel * 8 + 2 * k] = hex[v[k] >> 4];
          text[d.pixel * 8 + 2 * k + 1] = hex[v[k] & 15];
        }
      }
      um[F("drawn")] = String(text);
    }
  }

  void readFromJsonState(JsonObject &root) override {
    if (!initDone) return;
    JsonObject um = root[FPSTR(_name)];
    if (um.isNull()) return;
    const bool was = enabled;
    getJsonValue(um[FPSTR(_enabled)], enabled);
    // "free": for a test, as if the fetch had just been lost to memory: the stream closes, the fetch goes first
    if (!um[F("free")].isNull()) {
      if (failures < FREE_AFTER_FAILURES) failures = FREE_AFTER_FAILURES;
      strlcpy(lastError, "TLS: out of memory (test)", sizeof(lastError));
      lastFreedMs = 0;
      freeForFetch();
    }
    if (!um[F("gauge")].isNull()) {                 // start the load gauge anew (the least free heap is the chip's own and stays)
      gaugeIdleMaxMs = 0;
      gaugeLoopMaxMs = 0;
    }
    if (!um[F("hold")].isNull()) {                  // seconds, at most ten minutes; 0 ends the hold at once
      const int seconds = um[F("hold")] | 0;
      held = true;
      holdStartMs = millis();
      holdMs = (uint32_t)constrain(seconds, 0, 600) * 1000UL;
      linkDrawing = false;                          // the direct link drives the segments itself
      linkHeld = false;
      lastLinkValid = false;
    }
    // "notify": {"s": seconds, "fx", "sx", "ix", "bri", "col": [[r, g, b, w], [r, g, b, w]]}: an effect on every
    // zone for some seconds, then back; the same as the "N" line of the link. In a preset it is what Home
    // Assistant can call. Started from loop(), as "try" is.
    JsonObject note = um[F("notify")];
    if (!note.isNull()) {
      Effect e = {};
      e.fx = note[F("fx")] | 2;                     // Breathe
      e.speed = note[F("sx")] | 128;
      e.intensity = note[F("ix")] | 128;
      e.level = note[F("bri")] | 255;
      e.first[3] = 255;                             // without colours: the white LED
      JsonArray col = note[F("col")];
      for (int k = 0; k < 2 && k < (int)col.size(); k++) {
        JsonArray c = col[k];
        for (int q = 0; q < 4; q++) (k ? e.second : e.first)[q] = c[q] | 0;
      }
      startNotify((uint8_t)constrain((int)(note[F("s")] | 10), 1, (int)NOTIFY_MAX_S), e);
    }
    // "settings": the 170 hex digits of an "S" line, with its rule for the version; for trying without a server
    const char *hex = um[F("settings")] | (const char *)nullptr;
    if (hex) {
      Settings incoming;
      if (settingsFromHex(hex, strlen(hex), incoming) && takeSettings(incoming, settings)) settingsChanged(true, true);
    }
    if (enabled && !was) {
      director.reset();              // show the scene again, whatever was set by hand meanwhile
      everTried = false;             // and fetch a fresh plan
    }
    // "try": "candle_on" | "candle_off" | "fade". Started from loop(): this request ends in a change of
    // state, and that would stop the drawing again (onStateChange).
    const char *what = um[F("try")] | (const char *)nullptr;
    if (what) {
      tryKind = strcmp(what, "candle_on") == 0 ? Transition::CandleOn : strcmp(what, "candle_off") == 0 ? Transition::CandleOff : Transition::Fade;
      tryPending = true;
    }
  }

  void addToConfig(JsonObject &root) override {
    JsonObject top = root.createNestedObject(FPSTR(_name));
    top[FPSTR(_enabled)] = enabled;
    top[F("url")] = url;
    top[F("interval")] = intervalS;
    top[F("verify-certificate")] = verifyCertificate;
    top[F("first-segment")] = firstSegment;
    top[F("two-segments-per-zone")] = twoSided;
    top[F("merge-sides")] = mergeSides;
    top[F("create-segments")] = createSegments;
    top[F("fallback-on")] = fallbackOn;
    top[F("fallback-off")] = fallbackOff;
    top[F("fallback-level")] = fallbackLevel;
    top[F("store-plan-hours")] = persistHours;
    top[F("link-url")] = linkUrl;
    top[F("link-code")] = linkCode;
    top[F("dark-zones")] = darkZones;
    char hex[SETTINGS_HEX_LEN + 1];
    settingsToHex(settings, hex);
    top[F("settings")] = String(hex);
  }

  bool readFromConfig(JsonObject &root) override {
    JsonObject top = root[FPSTR(_name)];
    bool complete = !top.isNull();
    if (!top.isNull()) hadConfig = true;
    const bool was = enabled;
    // No defaults here: every setting starts at its default (the members above), so a key that is absent keeps
    // what the lamp has. A change over the JSON API that names one setting must not reset the others (a lamp
    // given only its link-url went back to the default url, 9 Dec 2026).
    complete &= getJsonValue(top[FPSTR(_enabled)], enabled);
    complete &= getJsonValue(top[F("url")], url);
    complete &= getJsonValue(top[F("interval")], intervalS);
    complete &= getJsonValue(top[F("verify-certificate")], verifyCertificate);
    complete &= getJsonValue(top[F("first-segment")], firstSegment);
    complete &= getJsonValue(top[F("two-segments-per-zone")], twoSided);
    complete &= getJsonValue(top[F("merge-sides")], mergeSides);
    complete &= getJsonValue(top[F("create-segments")], createSegments);
    complete &= getJsonValue(top[F("fallback-on")], fallbackOn);
    complete &= getJsonValue(top[F("fallback-off")], fallbackOff);
    complete &= getJsonValue(top[F("fallback-level")], fallbackLevel);
    complete &= getJsonValue(top[F("store-plan-hours")], persistHours);
    const String linkWas = linkUrl + linkCode;
    complete &= getJsonValue(top[F("link-url")], linkUrl);
    complete &= getJsonValue(top[F("link-code")], linkCode);
    linkCode.toUpperCase();
    complete &= getJsonValue(top[F("dark-zones")], darkZones);
    darkMask = parseZoneList(darkZones.c_str());
    // 0.2: absent on a lamp that comes from an older version: the defaults, which change nothing. Not part
    // of `complete`: its absence is no reason to write the config again.
    String stored;
    Settings parsed;
    bool settingsNew = false;
    if (getJsonValue(top[F("settings")], stored) && settingsFromHex(stored.c_str(), stored.length(), parsed)) {
      char now[SETTINGS_HEX_LEN + 1];
      settingsToHex(settings, now);
      // While running, an older version than the lamp has is the settings page posting back what it showed
      // before newer settings came in over the link: those stay.
      if (!initDone || parsed.version >= settings.version) {
        settingsNew = !stored.equalsIgnoreCase(now);
        settings = parsed;
      }
    }
    if (firstSegment + ZONE_COUNT * 2 > WS2812FX::getMaxSegments()) firstSegment = 0;
    urlValid = parseUrl(url.c_str(), parsedUrl);
    if (initDone) {                  // settings saved while running: apply them now
      director.reset();
      everTried = false;
      failures = 0;
      lastError[0] = 0;
      if (enabled && !was) segmentsChecked = false;
      if (settingsNew) settingsChanged(false, true);
      if (linkWas != linkUrl + linkCode) {         // another relay or code: the stream starts again by itself
        if (linker.running()) linker.stop();
        configureLink();
      }
    }
    return complete;
  }

  void appendConfigData(Print &script) override {
    script.print(F("addInfo('Domlamp:url',1,'http(s)://host/path; https on port 443 only');"));
    script.print(F("addInfo('Domlamp:interval',1,'s between fetches (0 = as the server asks)');"));
    script.print(F("addInfo('Domlamp:verify-certificate',1,'needs the clock (NTP)');"));
    script.print(F("addInfo('Domlamp:first-segment',1,'segment of the lowest zone');"));
    script.print(F("addInfo('Domlamp:two-segments-per-zone',1,'strip up and down: zone 1-7 = segments 0-6 and 13-7');"));
    script.print(F("addInfo('Domlamp:merge-sides',1,'up and down in one segment per zone (7 segments, a LED map is made); restart after changing');"));
    script.print(F("addInfo('Domlamp:create-segments',1,'only when WLED has one segment');"));
    script.print(F("addInfo('Domlamp:fallback-on',1,'HH:MM, warm white without a plan');"));
    script.print(F("addInfo('Domlamp:fallback-off',1,'HH:MM');"));
    script.print(F("addInfo('Domlamp:fallback-level',1,'0-255');"));
    script.print(F("addInfo('Domlamp:store-plan-hours',1,'h between writes to flash (0 = never)');"));
    script.print(F("addInfo('Domlamp:link-url',1,'relay for linking through the server (empty = off)');"));
    script.print(F("addInfo('Domlamp:link-code',1,'8 characters; empty = make one');"));
    script.print(F("addInfo('Domlamp:dark-zones',1,'zones that stay dark, e.g. 3 or 3,5 (1 = foot)');"));
    script.print(F("addInfo('Domlamp:settings',1,'wake, sleep and what is let in: set from the site');"));
  }
};

const char DomlampUsermod::_name[] PROGMEM = "Domlamp";
const char DomlampUsermod::_enabled[] PROGMEM = "enabled";
const char DomlampUsermod::_planFile[] PROGMEM = "/domlamp-plan.bin";

static DomlampUsermod usermod_domlamp;
REGISTER_USERMOD(usermod_domlamp);
