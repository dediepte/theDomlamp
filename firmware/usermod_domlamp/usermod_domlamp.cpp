// Domlamp: a WLED usermod that makes a model of the Dom tower follow the lighting of the real one.
//
// It fetches a small plan (GET /api/licht, see web/src/lightplan.js) and drives seven zones of the lamp,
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

#define LINK_FADE_MS 120               // between two frames of the link (the browser sends at most every 70 ms)
#define LINK_HOLD_MS 12000             // back to the tower this long after the last frame (as lamplink.js HOLD_S)
#ifndef DOMLAMP_VERSION
#define DOMLAMP_VERSION "dev"           // set by the build (platformio_override.ini)
#endif
#ifndef DOMLAMP_URL
#define DOMLAMP_URL "https://utrechtdom.city/api/licht"
#endif

using namespace domlamp;

#ifndef DOMLAMP_LINK_URL
  #define DOMLAMP_LINK_URL "https://utrechtdom.city/api/koppel"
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
  uint16_t intervalS = 0;              // 0 = as often as the server asks ("volgende_s")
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
  uint32_t savedPlanTime = 0;          // "tijd" of the plan in flash
  int32_t clockSkewS = 0;              // lamp clock minus server clock at the last fetch
  uint32_t lastTookMs = 0;
  uint32_t lastStackFree = 0;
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
  Transition drawTransition = Transition::Fade;
  uint32_t drawDurationMs = 0;
  unsigned long drawStartMs = 0;
  unsigned long lastFrameMs = 0;
  // {"Domlamp":{"try":"kaars_aan"}}: play a transition now, then return to the scene of the moment
  bool tryPending = false;
  Transition tryKind = Transition::Fade;
  bool tryReturning = false;
  unsigned long tryReturnMs = 0;

  // "hold": something else drives the segments for a while (the web app linked to this lamp, lamplink.js).
  // It asks for a number of seconds and keeps asking; when it stops, the lamp returns to the tower by itself.
  bool held = false;
  unsigned long holdStartMs = 0;
  uint32_t holdMs = 0;
  unsigned long transitionStartMs = 0;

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
    if (!linker.running() && WLED_CONNECTED && millis() > 10000) linker.start(linkParsed, verifyCertificate);
    LinkFrame frame;
    if (!linker.take(frame)) return;
    if (frame.end) {
      if (held) holdMs = 0;
      return;
    }
    bool changed = false;
    for (int z = 0; z < ZONE_COUNT; z++) changed |= applyZone(z, frame.zones[z], LINK_FADE_MS);
    transitionRunning = false;
    drawing = false;
    held = true;
    holdStartMs = millis();
    holdMs = LINK_HOLD_MS;
    if (changed) {
      strip.trigger();
      interfaceUpdateCallMode = CALL_MODE_WS_SEND;
    }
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

  // One row of `drawn` per pixel of the zones: its height, what it shows now and what it shows in `to`.
  // from: the scene to start from, or nullptr for what the strip shows at this moment (also when a
  // transition is cut short by the next one). False when the pixels cannot be drawn.
  bool buildDrawn(const Scene &to, const Scene *from) {
    const float gamma = gammaCorrectCol ? gammaCorrectVal : 1.0f;
    unsigned count = 0, base = 0;
    for (int z = 0; z < ZONE_COUNT; z++) {
      unsigned own = 0;                              // the heights of this zone: the pixels of its first segment
      const bool dark = darkMask & (1u << z);
      uint8_t to4[4] = {0, 0, 0, 0}, from4[4] = {0, 0, 0, 0};
      const Zone &t = to.zones[z];
      if (!dark) {
        to4[0] = shownValue(t.r, t.level, gamma); to4[1] = shownValue(t.g, t.level, gamma);
        to4[2] = shownValue(t.b, t.level, gamma); to4[3] = shownValue(t.w, t.level, gamma);
        if (from) {
          const Zone &f = from->zones[z];
          from4[0] = shownValue(f.r, f.level, gamma); from4[1] = shownValue(f.g, f.level, gamma);
          from4[2] = shownValue(f.b, f.level, gamma); from4[3] = shownValue(f.w, f.level, gamma);
        }
      }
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
    if (now - drawStartMs >= drawDurationMs) {
      drawing = false;                               // the segments show the same from here on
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
  // 2h and 2h + 1). Made when merge-sides is on and there is no map yet; removed again when it is off, but
  // only a map this firmware made itself (its name says so). A map of the user's own is never touched.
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
    if (mergeSides && !exists) {
      const unsigned total = strip.getLengthTotal();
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
    if (!result->ok) {
      if (failures < 250) failures++;
      strlcpy(lastError, result->error, sizeof(lastError));
      DEBUG_PRINTF_P(PSTR("Domlamp: fetch failed: %s\n"), lastError);
      return;
    }
    plan = result->plan;
    planFromFlash = false;
    failures = 0;
    lastError[0] = 0;
    everOk = true;
    lastOkMs = millis();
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

  void maybeFetch() {
    if (fetcher.busy() || !urlValid || !WLED_CONNECTED || millis() < 8000) return;
    const uint32_t base = intervalS ? intervalS : (plan.valid && !planFromFlash ? plan.next_s : 60);
    if (everTried && millis() - lastAttemptMs < pollDelay(base, failures) * 1000UL) return;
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
    if (director.update(&plan, in, change)) startTransition(change);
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
    initDone = true;
  }

  void loop() override {
    if (!initDone) return;
    // The layout of the lamp does not wait for "follow": a lamp that starts with following off (a preset of
    // its own look) needs its LED map and its segments all the same. Three seconds in, after a boot preset.
    if (!segmentsChecked && !updating && millis() >= 3000) {
      segmentsChecked = true;
      applyLedmap();
      createDefaultSegments();
      director.reset();
    }
    if (!enabled || updating) {
      if (linker.running()) linker.stop();
      drawing = tryPending = tryReturning = false;
      return;
    }
    handleFetchResult();
    maybeFetch();
    runLink();
    if (held) {
      drawing = tryPending = tryReturning = false;  // whoever holds the lamp has the pixels
      if (millis() - holdStartMs < holdMs) return;  // the plan is still fetched, the segments are left alone
      held = false;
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
    if (!drawing || realtimeMode != REALTIME_MODE_INACTIVE) return;
    const uint32_t t = millis() - drawStartMs;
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
  // A change by hand in the middle of a transition shows at once: the drawing stops.
  void onStateChange(uint8_t mode) override {
    (void)mode;
    if (millis() < 15000) director.reset();
    else drawing = false;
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
    head.add(!enabled ? F(" not following") : held ? F(" held by a linked app") : F(" following"));
    if (!enabled) return;

    String scene = director.sceneName();
    if (director.source() == Source::Plan) scene += planFromFlash ? F(" (stored plan)") : F(" (plan)");
    else if (!clockOk()) scene += F(" (no clock)");
    addInfoRow(user, F("Dom scene"), scene);

    if (clockOk() && director.source() == Source::Plan) {
      const Entry *next = nextEntry(plan, toki.second());
      if (next) {
        const uint32_t s = next->at - toki.second();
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
    if (everOk && (clockSkewS > 120 || clockSkewS < -120)) {
      String skew = String(clockSkewS);
      skew += F(" s from the server");
      addInfoRow(user, F("Dom clock"), skew);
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
    addInfoRow(user, F("Dom firmware"), F(DOMLAMP_VERSION));
    if (everTried && lastStackFree) {
      String stack = String(lastStackFree);
      stack += F(" B unused");
      addInfoRow(user, F("Dom fetch stack"), stack);
    }
  }

  // {"Domlamp":{"enabled":false}} in the JSON API or in a preset switches following off, true on again.
  void addToJsonState(JsonObject &root) override {
    if (!initDone) return;
    JsonObject um = root[FPSTR(_name)];
    if (um.isNull()) um = root.createNestedObject(FPSTR(_name));
    um[FPSTR(_enabled)] = enabled;
  }

  void readFromJsonState(JsonObject &root) override {
    if (!initDone) return;
    JsonObject um = root[FPSTR(_name)];
    if (um.isNull()) return;
    const bool was = enabled;
    getJsonValue(um[FPSTR(_enabled)], enabled);
    if (!um[F("hold")].isNull()) {                  // seconds, at most ten minutes; 0 ends the hold at once
      const int seconds = um[F("hold")] | 0;
      held = true;
      holdStartMs = millis();
      holdMs = (uint32_t)constrain(seconds, 0, 600) * 1000UL;
    }
    if (enabled && !was) {
      director.reset();              // show the scene again, whatever was set by hand meanwhile
      everTried = false;             // and fetch a fresh plan
    }
    // "try": "kaars_aan" | "kaars_uit" | "vervagen". Started from loop(): this request ends in a change of
    // state, and that would stop the drawing again (onStateChange).
    const char *what = um[F("try")] | (const char *)nullptr;
    if (what) {
      tryKind = strcmp(what, "kaars_aan") == 0 ? Transition::CandleOn : strcmp(what, "kaars_uit") == 0 ? Transition::CandleOff : Transition::Fade;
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
  }

  bool readFromConfig(JsonObject &root) override {
    JsonObject top = root[FPSTR(_name)];
    bool complete = !top.isNull();
    const bool was = enabled;
    complete &= getJsonValue(top[FPSTR(_enabled)], enabled, true);
    complete &= getJsonValue(top[F("url")], url, DOMLAMP_URL);
    complete &= getJsonValue(top[F("interval")], intervalS, 0);
    complete &= getJsonValue(top[F("verify-certificate")], verifyCertificate, true);
    complete &= getJsonValue(top[F("first-segment")], firstSegment, 0);
    complete &= getJsonValue(top[F("two-segments-per-zone")], twoSided, true);
    complete &= getJsonValue(top[F("merge-sides")], mergeSides, true);
    complete &= getJsonValue(top[F("create-segments")], createSegments, true);
    complete &= getJsonValue(top[F("fallback-on")], fallbackOn, "17:00");
    complete &= getJsonValue(top[F("fallback-off")], fallbackOff, "23:00");
    complete &= getJsonValue(top[F("fallback-level")], fallbackLevel, 255);
    complete &= getJsonValue(top[F("store-plan-hours")], persistHours, 6);
    const String linkWas = linkUrl + linkCode;
    complete &= getJsonValue(top[F("link-url")], linkUrl, DEFAULT_LINK_URL);
    // no default: a change that does not name the code (the JSON API with only the address) must keep it
    complete &= getJsonValue(top[F("link-code")], linkCode);
    linkCode.toUpperCase();
    complete &= getJsonValue(top[F("dark-zones")], darkZones, DEFAULT_DARK_ZONES);
    darkMask = parseZoneList(darkZones.c_str());
    if (firstSegment + ZONE_COUNT * 2 > WS2812FX::getMaxSegments()) firstSegment = 0;
    urlValid = parseUrl(url.c_str(), parsedUrl);
    if (initDone) {                  // settings saved while running: apply them now
      director.reset();
      everTried = false;
      failures = 0;
      lastError[0] = 0;
      if (enabled && !was) segmentsChecked = false;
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
  }
};

const char DomlampUsermod::_name[] PROGMEM = "Domlamp";
const char DomlampUsermod::_enabled[] PROGMEM = "enabled";
const char DomlampUsermod::_planFile[] PROGMEM = "/domlamp-plan.bin";

static DomlampUsermod usermod_domlamp;
REGISTER_USERMOD(usermod_domlamp);
