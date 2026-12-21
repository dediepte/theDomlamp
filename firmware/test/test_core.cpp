// Host test for the Domlamp core (usermod_domlamp/domlamp_core.cpp). No hardware, no WLED.
// Build and run: ./run.sh
#include "../usermod_domlamp/domlamp_core.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace domlamp;

static int checks = 0, failures = 0;

#define CHECK(cond)                                                              \
  do {                                                                           \
    ++checks;                                                                    \
    if (!(cond)) {                                                               \
      ++failures;                                                                \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);                \
    }                                                                            \
  } while (0)

static std::string readFile(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
}

static ParseError parse(const std::string &json, Plan &plan) { return parsePlan(json.data(), json.size(), plan); }

static bool zoneIs(const Zone &z, int r, int g, int b, int w, int level) {
  return z.r == r && z.g == g && z.b == b && z.w == w && z.level == level;
}

// A small valid document to cut and bend.
static std::string zonesJson(int w, int level) {
  std::string s = "[";
  for (int z = 0; z < ZONE_COUNT; z++) {
    if (z) s += ",";
    s += "[0,0,0," + std::to_string(w) + "," + std::to_string(level) + "]";
  }
  return s + "]";
}
static std::string entryJson(uint32_t at, const char *scene, const char *transition, int duration, int level) {
  return std::string("{\"at\":") + std::to_string(at) + ",\"scene\":\"" + scene + "\",\"transition\":\"" + transition +
         "\",\"duration_s\":" + std::to_string(duration) + ",\"zones\":" + zonesJson(255, level) + "}";
}
static const uint32_t T0 = 1795629048UL;
static std::string docJson(const std::string &entries, const char *version = "2") {
  return std::string("{\"version\":") + version + ",\"time\":" + std::to_string(T0) +
         ",\"next_s\":60,\"zones\":[\"foot\",\"first_square\",\"gallery1\",\"second_square\",\"gallery2\","
         "\"lantern\",\"roof\"],\"now\":{\"scene\":\"warm_white\",\"since\":1795621560,\"zones\":" +
         zonesJson(255, 200) + "},\"plan\":[" + entries + "]}";
}

static void testParseSample(const std::string &dir) {
  const std::string json = readFile(dir + "/light-sample.json");
  CHECK(!json.empty());
  Plan plan;
  CHECK(parse(json, plan) == ParseError::Ok);
  CHECK(plan.valid && !plan.truncated);
  CHECK(plan.time == 1795629048UL);
  CHECK(plan.until == 1795629048UL + 36UL * 3600UL);
  CHECK(plan.since == 1795621560UL);
  CHECK(plan.next_s == 60);
  CHECK(std::strcmp(plan.now.name, "warm_white") == 0);
  CHECK(zoneIs(plan.now.zones[0], 0, 0, 0, 255, 255));
  CHECK(zoneIs(plan.now.zones[5], 90, 52, 0, 255, 255));
  CHECK(zoneIs(plan.now.zones[6], 136, 79, 0, 255, 255));
  CHECK(plan.count == 8);
  CHECK(plan.entries[0].at == 1795644000UL);
  CHECK(std::strcmp(plan.entries[0].scene.name, "after23_glass") == 0);
  CHECK(plan.entries[0].transition == Transition::Fade && plan.entries[0].duration_s == 5);
  CHECK(zoneIs(plan.entries[0].scene.zones[0], 108, 62, 0, 255, 89));
  CHECK(zoneIs(plan.entries[0].scene.zones[1], 0, 0, 0, 255, 102));
  CHECK(zoneIs(plan.entries[0].scene.zones[2], 0, 0, 0, 0, 0));
  CHECK(plan.entries[3].transition == Transition::CandleOff && plan.entries[3].duration_s == 30);
  CHECK(std::strcmp(plan.entries[3].scene.name, "day") == 0);
  CHECK(plan.entries[4].transition == Transition::CandleOn && plan.entries[4].duration_s == 30);
  CHECK(plan.entries[7].at == 1795752000UL);

  // which scene is in force when
  CHECK(activeIndex(plan, plan.time) == -1);
  CHECK(activeIndex(plan, 1795644000UL - 1) == -1);
  CHECK(activeIndex(plan, 1795644000UL) == 0);
  CHECK(activeIndex(plan, 1795647600UL + 10) == 1);
  CHECK(activeIndex(plan, 1795676940UL) == 3);
  CHECK(activeIndex(plan, 1795999999UL) == 7);
  CHECK(std::strcmp(sceneAt(plan, -1).name, "warm_white") == 0);
  CHECK(std::strcmp(sceneAt(plan, 3).name, "day") == 0);
  CHECK(!planExpired(plan, plan.time));
  CHECK(!planExpired(plan, plan.until - 1));
  CHECK(planExpired(plan, plan.until));
  CHECK(nextEntry(plan, plan.time) == &plan.entries[0]);
  CHECK(nextEntry(plan, 1795644000UL) == &plan.entries[1]);
  CHECK(nextEntry(plan, 1795752000UL) == nullptr);
}

static void testParseErrors() {
  Plan plan;
  CHECK(parse(docJson(""), plan) == ParseError::Ok && plan.count == 0 && plan.valid);
  CHECK(parse("", plan) == ParseError::Syntax && !plan.valid);
  CHECK(parse("<html>502 Bad Gateway</html>", plan) == ParseError::Syntax);
  CHECK(parse("[]", plan) == ParseError::Syntax);
  CHECK(parse("{}", plan) == ParseError::Version);
  CHECK(parse(docJson("", "1"), plan) == ParseError::Version && !plan.valid);   // the plan with Dutch field names
  CHECK(parse(docJson("", "3"), plan) == ParseError::Version && !plan.valid);
  CHECK(parse(docJson("") + "x", plan) == ParseError::Syntax);

  // cut off at every length: never accepted, never a crash
  const std::string whole = docJson(entryJson(T0 + 600, "day", "candle_off", 30, 0));
  bool any_accepted = false;
  for (size_t n = 0; n < whole.size(); n++) {
    if (parsePlan(whole.data(), n, plan) == ParseError::Ok || plan.valid) any_accepted = true;
  }
  CHECK(!any_accepted);
  CHECK(parse(whole, plan) == ParseError::Ok && plan.count == 1);

  // unknown members are skipped, also nested ones
  std::string extra = whole;
  extra.insert(1, "\"nieuw\":{\"a\":[1,2,{\"b\":null}],\"c\":\"x\\\"y\",\"d\":-1.5e3,\"e\":true},");
  CHECK(parse(extra, plan) == ParseError::Ok && plan.count == 1);
  // also inside "now": the occasion behind a coloured scene, a name or null
  for (const char *why : {"\"occasion\":\"Orange the World\",", "\"occasion\":null,"}) {
    std::string occasion = whole;
    occasion.insert(occasion.find("\"since\""), why);
    CHECK(parse(occasion, plan) == ParseError::Ok && plan.count == 1);
  }

  // zones
  std::string names = whole;
  names.replace(names.find("\"foot\""), 6, "\"cellar\"");
  CHECK(parse(names, plan) == ParseError::ZoneNames);
  std::string six = docJson("");
  six.replace(six.find(",[0,0,0,255,200]]"), 17, "]");      // one zone short in "now"
  CHECK(parse(six, plan) == ParseError::BadZones);
  std::string big = docJson("");
  big.replace(big.find("[0,0,0,255,200]"), 15, "[0,0,0,256,200]");
  CHECK(parse(big, plan) == ParseError::BadZones);
  std::string negative = docJson("");
  negative.replace(negative.find("[0,0,0,255,200]"), 15, "[0,0,0,-1,200]");
  CHECK(parse(negative, plan) == ParseError::BadZones);
  std::string no_now = docJson("");
  no_now.replace(no_now.find("\"now\""), 5, "\"was\"");
  CHECK(parse(no_now, plan) == ParseError::NoCurrent);
  std::string no_time = docJson("");
  no_time.replace(no_time.find("\"time\""), 6, "\"clock\"");
  CHECK(parse(no_time, plan) == ParseError::NoTime);

  // entries
  CHECK(parse(docJson("{\"scene\":\"day\",\"zones\":" + zonesJson(0, 0) + "}"), plan) == ParseError::BadEntry);
  CHECK(parse(docJson("{\"at\":" + std::to_string(T0 + 60) + "}"), plan) == ParseError::BadEntry);
  CHECK(parse(docJson(entryJson(T0 + 600, "a", "fade", 5, 1) + "," + entryJson(T0 + 300, "b", "fade", 5, 2)),
              plan) == ParseError::BadEntry);                // not ascending
  CHECK(parse(docJson(entryJson(T0 + 600, "a", "rainbow", 5, 1)), plan) == ParseError::Ok);
  CHECK(plan.entries[0].transition == Transition::Fade);     // an unknown transition is a plain fade
  CHECK(parse(docJson(entryJson(T0 + 600, "a_scene_name_from_the_server_that_is_far_too_long", "fade", 99999, 1)),
              plan) == ParseError::Ok);
  CHECK(std::strlen(plan.entries[0].scene.name) == SCENE_NAME_LEN - 1);
  CHECK(plan.entries[0].duration_s == 600);

  // more changes than fit: keep the first ones and stop trusting the plan where the dropped ones begin
  std::string many;
  for (int i = 0; i < MAX_ENTRIES + 3; i++) {
    if (i) many += ",";
    many += entryJson(T0 + 600 * (uint32_t)(i + 1), "s", "fade", 5, i);
  }
  CHECK(parse(docJson(many), plan) == ParseError::Ok);
  CHECK(plan.count == MAX_ENTRIES && plan.truncated);
  CHECK(plan.until == T0 + 600 * (uint32_t)(MAX_ENTRIES + 1));
  CHECK(!planExpired(plan, plan.until - 1) && planExpired(plan, plan.until));
}

static void testFallback() {
  CHECK(parseClockTime("17:00") == 17 * 60);
  CHECK(parseClockTime("7:05") == 7 * 60 + 5);
  CHECK(parseClockTime("00:00") == 0);
  CHECK(parseClockTime("23:59") == 23 * 60 + 59);
  CHECK(parseClockTime("24:00") == -1);
  CHECK(parseClockTime("12:60") == -1);
  CHECK(parseClockTime("12") == -1);
  CHECK(parseClockTime("12:5") == -1);
  CHECK(parseClockTime("") == -1);
  CHECK(parseClockTime("ab:cd") == -1);
  CHECK(parseClockTime(nullptr) == -1);

  const int on = 17 * 60, off = 23 * 60;
  CHECK(!fallbackIsOn(on, off, on - 1));
  CHECK(fallbackIsOn(on, off, on));
  CHECK(fallbackIsOn(on, off, off - 1));
  CHECK(!fallbackIsOn(on, off, off));
  CHECK(!fallbackIsOn(on, off, 3 * 60));
  // across midnight: 22:00 to 01:30
  CHECK(fallbackIsOn(22 * 60, 90, 23 * 60));
  CHECK(fallbackIsOn(22 * 60, 90, 0));
  CHECK(fallbackIsOn(22 * 60, 90, 89));
  CHECK(!fallbackIsOn(22 * 60, 90, 90));
  CHECK(!fallbackIsOn(22 * 60, 90, 12 * 60));
  CHECK(fallbackIsOn(600, 600, 0) && fallbackIsOn(600, 600, 600));   // equal times: always on

  Scene s = fallbackScene(true, 180);
  for (int z = 0; z < ZONE_COUNT; z++) CHECK(zoneIs(s.zones[z], 0, 0, 0, 255, 180));
  s = fallbackScene(false, 180);
  for (int z = 0; z < ZONE_COUNT; z++) CHECK(zoneIs(s.zones[z], 0, 0, 0, 0, 0));
}

static Inputs inputs(uint32_t now, int minute_of_day) { return Inputs{now, minute_of_day, 17 * 60, 23 * 60, 200}; }

static void testDirector(const std::string &dir) {
  Plan plan;
  CHECK(parse(readFile(dir + "/light-sample.json"), plan) == ParseError::Ok);
  Director d;
  Change c;

  // first look: the current scene, with the quick fade
  CHECK(d.update(&plan, inputs(plan.time, 600), c));
  CHECK(c.source == Source::Plan && std::strcmp(c.target.name, "warm_white") == 0);
  CHECK(c.transition == Transition::Fade && c.duration_ms == QUICK_FADE_MS);
  // nothing changes: no report, minute after minute
  for (uint32_t t = plan.time + 1; t < 1795644000UL; t += 61) CHECK(!d.update(&plan, inputs(t, 600), c));
  // the first change arrives: its own transition
  CHECK(d.update(&plan, inputs(1795644000UL, 600), c));
  CHECK(std::strcmp(c.target.name, "after23_glass") == 0 && c.transition == Transition::Fade && c.duration_ms == 5000);
  CHECK(std::strcmp(d.sceneName(), "after23_glass") == 0 && d.source() == Source::Plan);
  CHECK(!d.update(&plan, inputs(1795644001UL, 600), c));
  // the candle going out in the morning, noticed two seconds late
  CHECK(d.update(&plan, inputs(1795647600UL, 600), c));
  CHECK(d.update(&plan, inputs(1795665600UL, 600), c));
  CHECK(d.update(&plan, inputs(1795676942UL, 600), c));
  CHECK(std::strcmp(c.target.name, "day") == 0 && c.transition == Transition::CandleOff && c.duration_ms == 30000);
  // and lighting in the evening
  CHECK(d.update(&plan, inputs(1795707900UL, 600), c));
  CHECK(c.transition == Transition::CandleOn && c.duration_ms == 30000);
  CHECK(zoneIs(c.target.zones[6], 136, 79, 0, 255, 255));

  // a lamp that wakes up long after a change does not replay the candle
  Director late;
  CHECK(late.update(&plan, inputs(1795707900UL + FRESH_ENTRY_S + 1, 600), c));
  CHECK(std::strcmp(c.target.name, "warm_white") == 0 && c.transition == Transition::Fade && c.duration_ms == QUICK_FADE_MS);
  // but one that wakes up inside the window does
  Director fresh;
  CHECK(fresh.update(&plan, inputs(1795707900UL + FRESH_ENTRY_S, 600), c));
  CHECK(c.transition == Transition::CandleOn);

  // a new fetch with the same light does not move the lamp; reset() makes it show again
  Plan again = plan;
  CHECK(!late.update(&again, inputs(1795707900UL + 200, 600), c));
  late.reset();
  CHECK(late.update(&again, inputs(1795707900UL + 201, 600), c));
  CHECK(c.duration_ms == QUICK_FADE_MS);

  // the plan runs out: the fallback window takes over (17:00-23:00)
  Director out;
  CHECK(out.update(&plan, inputs(plan.until - 1, 18 * 60), c) && c.source == Source::Plan);
  CHECK(out.update(&plan, inputs(plan.until, 18 * 60), c));
  CHECK(c.source == Source::Fallback && zoneIs(c.target.zones[0], 0, 0, 0, 255, 200));
  CHECK(c.transition == Transition::Fade && c.duration_ms == QUICK_FADE_MS);
  CHECK(!out.update(&plan, inputs(plan.until + 60, 18 * 60 + 1), c));
  CHECK(out.update(&plan, inputs(plan.until + 5 * 3600, 23 * 60), c));
  CHECK(c.source == Source::Fallback && zoneIs(c.target.zones[3], 0, 0, 0, 0, 0));
  CHECK(std::strcmp(out.sceneName(), "fallback off") == 0);

  // never a plan
  Director none;
  CHECK(none.update(nullptr, inputs(T0, 12 * 60), c));
  CHECK(c.source == Source::Fallback && zoneIs(c.target.zones[0], 0, 0, 0, 0, 0));
  CHECK(none.update(nullptr, inputs(T0 + 5 * 3600, 17 * 60), c));
  CHECK(zoneIs(c.target.zones[0], 0, 0, 0, 255, 200));
  Plan invalid = {};
  Director with_invalid;
  CHECK(with_invalid.update(&invalid, inputs(T0, 18 * 60), c) && c.source == Source::Fallback);

  // no clock at all: on, also with a plan that cannot be placed in time
  Director blind;
  CHECK(blind.update(&plan, inputs(0, -1), c));
  CHECK(c.source == Source::Fallback && zoneIs(c.target.zones[6], 0, 0, 0, 255, 200));
  // the clock arrives: the plan takes over
  CHECK(blind.update(&plan, inputs(1795676940UL + 300, 600), c));
  CHECK(c.source == Source::Plan && std::strcmp(c.target.name, "day") == 0);
}

// candle() from web/src/lights.js, for the lamp's seven zones (index 0 = foot)
static double referenceCandle(int zone, double t, double duration, bool on) {
  int order[ZONE_COUNT];
  for (int k = 0; k < ZONE_COUNT; k++) order[k] = on ? ZONE_COUNT - 1 - k : k;   // top down, or reversed
  const double step = duration / ZONE_COUNT;
  for (int k = 0; k < ZONE_COUNT; k++) {
    if (order[k] != zone) continue;
    const double x = std::fmin(1.0, std::fmax(0.0, (t - k * step) / step));
    return on ? x : 1 - x;
  }
  return -1;
}

// The light of a lamp of `heights` heights going on, as the sum of how far each height is.
static double lit(Transition transition, uint32_t duration_ms, int heights, uint32_t t) {
  double sum = 0;
  for (int h = 0; h < heights; h++) sum += heightProgress(transition, duration_ms, h, heights, t);
  return sum;
}

static void testHeights() {
  const int H = 22;
  // a fade moves every height alike
  for (int h = 0; h < H; h++) CHECK(std::fabs(heightProgress(Transition::Fade, 5000, h, H, 1250) - 0.25f) < 1e-6);
  // nothing has moved at the start, everything is there at the end and after it
  for (int h = 0; h < H; h++) {
    CHECK(heightProgress(Transition::CandleOn, 30000, h, H, 0) == 0.0f);
    CHECK(heightProgress(Transition::CandleOn, 30000, h, H, 30000) == 1.0f);
    CHECK(heightProgress(Transition::CandleOff, 30000, h, H, 45000) == 1.0f);
  }
  // going on starts at the roof, going out at the foot
  CHECK(heightProgress(Transition::CandleOn, 30000, H - 1, H, 500) > 0.0f);
  CHECK(heightProgress(Transition::CandleOn, 30000, 0, H, 500) == 0.0f);
  CHECK(heightProgress(Transition::CandleOff, 30000, 0, H, 500) > 0.0f);
  CHECK(heightProgress(Transition::CandleOff, 30000, H - 1, H, 500) == 0.0f);
  // each height is done before the end and never runs back
  for (int h = 0; h < H; h++) {
    float before = 0;
    for (uint32_t t = 0; t <= 30000; t += 25) {
      const float now = heightProgress(Transition::CandleOn, 30000, h, H, t);
      CHECK(now >= before && now >= 0.0f && now <= 1.0f);
      before = now;
    }
  }
  // the point of it: the light never stands still on the way, where zone by zone it waits for seconds
  double longest = 0, since = -1, last = lit(Transition::CandleOn, 30000, H, 0);
  for (uint32_t t = 25; t <= 30000; t += 25) {
    const double now = lit(Transition::CandleOn, 30000, H, t);
    if (now - last < 1e-9) { if (since < 0) since = t - 25; longest = std::fmax(longest, t - since); } else since = -1;
    last = now;
  }
  CHECK(longest == 0);
  std::printf("  height by height, 30 s: longest standstill %.0f ms\n", longest);
  // a lamp with a single height, or no time at all, does not divide by zero
  CHECK(heightProgress(Transition::CandleOn, 30000, 0, 1, 15000) == 0.5f);
  CHECK(heightProgress(Transition::CandleOn, 0, 3, H, 0) == 1.0f);

  // what a pixel shows before gamma
  CHECK(shownValue(255, 255) == 255 && shownValue(200, 255) == 200);
  CHECK(shownValue(255, 0) == 0 && shownValue(0, 200) == 0);
  CHECK(shownValue(255, 128) == 186);                              // 255 * 0.502^(1/2.2): half the light
  CHECK(shownValue(255, 128, 1.0f) == 128);                        // without gamma the level itself
  CHECK(blendShown(10, 200, 0.0f) == 10 && blendShown(10, 200, 1.0f) == 200 && blendShown(10, 200, 0.5f) == 105);
  CHECK(blendShown(200, 10, 0.5f) == 105 && blendShown(0, 255, 2.0f) == 255 && blendShown(0, 255, -1.0f) == 0);
}

static void testSchedule() {
  ZoneStep steps[ZONE_COUNT];
  schedule(Transition::Fade, 5000, steps);
  for (int z = 0; z < ZONE_COUNT; z++) CHECK(steps[z].delay_ms == 0 && steps[z].duration_ms == 5000);
  CHECK(std::fabs(progress(steps[0], 2500) - 0.5f) < 1e-6);

  schedule(Transition::CandleOn, 30000, steps);
  CHECK(steps[6].delay_ms == 0);                                   // the roof first
  CHECK(steps[0].delay_ms == 6 * (30000 / 7));                     // the foot last
  for (int z = 0; z + 1 < ZONE_COUNT; z++) CHECK(steps[z].delay_ms > steps[z + 1].delay_ms);
  schedule(Transition::CandleOff, 30000, steps);
  CHECK(steps[0].delay_ms == 0);                                   // the foot first
  for (int z = 0; z + 1 < ZONE_COUNT; z++) CHECK(steps[z].delay_ms < steps[z + 1].delay_ms);
  for (int z = 0; z < ZONE_COUNT; z++) CHECK(steps[z].duration_ms == 30000 / 7);
  CHECK(steps[6].delay_ms + steps[6].duration_ms <= 30000);

  // the same course as the web app's candle(), every 100 ms
  double worst = 0;
  for (int on = 0; on < 2; on++) {
    schedule(on ? Transition::CandleOn : Transition::CandleOff, 30000, steps);
    for (uint32_t t = 0; t <= 31000; t += 100) {
      for (int z = 0; z < ZONE_COUNT; z++) {
        const double p = progress(steps[z], t);
        const double mine = on ? p : 1 - p;                        // going out: from 1 down to 0
        worst = std::fmax(worst, std::fabs(mine - referenceCandle(z, t / 1000.0, 30.0, on != 0)));
      }
    }
  }
  CHECK(worst < 0.002);                                            // whole milliseconds against 30/7 s
  std::printf("  candle against the reference: largest difference %.5f\n", worst);

  schedule(Transition::CandleOn, 0, steps);
  for (int z = 0; z < ZONE_COUNT; z++) CHECK(progress(steps[z], 0) == 1.0f);
}

static void testPolling() {
  CHECK(pollDelay(60, 0) == 60);
  CHECK(pollDelay(60, 1) == 120);
  CHECK(pollDelay(60, 3) == 480);
  CHECK(pollDelay(60, 4) == 900);
  CHECK(pollDelay(60, 200) == 900);
  CHECK(pollDelay(0, 0) == 15);
  CHECK(pollDelay(3600, 0) == 3600);
  CHECK(pollDelay(3600, 1) == 60);          // a long interval: after a failure back within a minute
  CHECK(pollDelay(3600, 2) == 120);
  CHECK(pollDelay(3600, 5) == 900);
  uint32_t mark = 0;
  CHECK(parseLinkPlan("L00c0ffee", 9, mark) && mark == 0x00c0ffee);
  CHECK(parseLinkPlan("L00c0ffee\r", 10, mark));
  CHECK(!parseLinkPlan("L00c0ffe", 8, mark) && !parseLinkPlan("T00c0ffee", 9, mark) && !parseLinkPlan("L00c0ffeg", 9, mark));

  Url u;
  CHECK(parseUrl("https://utrechtdom.city/api/light", u));
  CHECK(u.tls && u.port == 443 && !std::strcmp(u.host, "utrechtdom.city") && !std::strcmp(u.path, "/api/light"));
  CHECK(parseUrl("http://192.168.1.20:8080/light.json?x=1", u));
  CHECK(!u.tls && u.port == 8080 && !std::strcmp(u.host, "192.168.1.20") && !std::strcmp(u.path, "/light.json?x=1"));
  CHECK(parseUrl("https://example.org", u) && !std::strcmp(u.path, "/") && u.port == 443);
  CHECK(!parseUrl("utrechtdom.city/api/light", u));
  CHECK(!parseUrl("ftp://example.org/", u));
  CHECK(!parseUrl("https:///api", u));
  CHECK(!parseUrl("https://example.org:0/", u));
  CHECK(!parseUrl("https://example.org:99999/", u));
  CHECK(!parseUrl("https://user@example.org/", u));
  CHECK(!parseUrl("https://example.org/a b", u));
  CHECK(!parseUrl("", u) && !parseUrl(nullptr, u));
  CHECK(!parseUrl(("https://example.org/" + std::string(200, 'a')).c_str(), u));
}

static HttpState http(std::string raw, bool eof, HttpResponse &r, std::vector<char> &buf) {
  buf.assign(raw.begin(), raw.end());
  buf.push_back('#');                       // the spare byte the function may overwrite
  return parseHttpResponse(buf.data(), raw.size(), eof, r);
}

static void testHttp(const std::string &dir) {
  HttpResponse r;
  std::vector<char> buf;

  // what the server really sent (captured through its TLS, chunked)
  const std::string raw = readFile(dir + "/response-chunked.raw");
  CHECK(raw.size() > 1000);
  CHECK(http(raw, false, r, buf) == HttpState::Complete);
  CHECK(r.status == 200);
  Plan plan;
  CHECK(parsePlan(r.body, r.body_len, plan) == ParseError::Ok);
  CHECK(plan.valid && plan.count >= 1 && r.body[r.body_len] == 0);
  std::printf("  captured response: %zu bytes, body %zu bytes, %d plan entries\n", raw.size(), r.body_len, plan.count);
  // arriving in pieces: incomplete until the last byte is in
  bool early = false;
  for (size_t n = 0; n + 1 < raw.size(); n += 7)
    if (http(raw.substr(0, n), false, r, buf) != HttpState::Incomplete) early = true;
  CHECK(!early);
  CHECK(http(raw.substr(0, raw.size() - 9), true, r, buf) == HttpState::Bad);   // closed halfway

  CHECK(http("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhello", false, r, buf) == HttpState::Complete);
  CHECK(r.status == 200 && r.body_len == 5 && !std::strcmp(r.body, "hello"));
  CHECK(http("HTTP/1.1 200 OK\r\ncontent-length: 5\r\n\r\nhel", false, r, buf) == HttpState::Incomplete);
  CHECK(http("HTTP/1.1 200 OK\r\ncontent-length: 5\r\n\r\nhel", true, r, buf) == HttpState::Bad);
  CHECK(http("HTTP/1.1 200 OK\r\nServer: x\r\n\r\nhello", false, r, buf) == HttpState::Incomplete);
  CHECK(http("HTTP/1.1 200 OK\r\nServer: x\r\n\r\nhello", true, r, buf) == HttpState::Complete);
  CHECK(r.body_len == 5 && !std::strcmp(r.body, "hello"));
  CHECK(http("HTTP/1.1 308 Permanent Redirect\r\nLocation: https://x/\r\nContent-Length: 0\r\n\r\n", false, r, buf) ==
        HttpState::Complete);
  CHECK(r.status == 308 && r.body_len == 0);
  CHECK(http("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n10\r\n0123456789abcdef\r\n0\r\n\r\n",
             false, r, buf) == HttpState::Complete);
  CHECK(r.body_len == 19 && !std::strcmp(r.body, "abc0123456789abcdef"));
  CHECK(http("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nzz\r\nabc\r\n0\r\n\r\n", false, r, buf) ==
        HttpState::Bad);
  CHECK(http("SSH-2.0-OpenSSH\r\n\r\n", false, r, buf) == HttpState::Bad);
  CHECK(http("HTTP/1.1 200", false, r, buf) == HttpState::Incomplete);
  CHECK(http("", true, r, buf) == HttpState::Bad);
}

static void testPersistence(const std::string &dir) {
  Plan plan, back;
  CHECK(parse(readFile(dir + "/light-sample.json"), plan) == ParseError::Ok);
  uint8_t buf[PACKED_PLAN_MAX];
  const size_t n = packPlan(plan, buf, sizeof(buf));
  CHECK(n > 0 && n <= PACKED_PLAN_MAX);
  std::printf("  packed plan: %zu bytes for %d entries\n", n, plan.count);
  CHECK(unpackPlan(buf, n, back));
  CHECK(back.valid && back.time == plan.time && back.until == plan.until && back.since == plan.since);
  CHECK(back.next_s == plan.next_s && back.count == plan.count && back.truncated == plan.truncated);
  CHECK(!std::strcmp(back.now.name, plan.now.name) && sameLight(back.now, plan.now));
  for (int i = 0; i < plan.count; i++) {
    CHECK(back.entries[i].at == plan.entries[i].at && back.entries[i].transition == plan.entries[i].transition);
    CHECK(back.entries[i].duration_s == plan.entries[i].duration_s);
    CHECK(!std::strcmp(back.entries[i].scene.name, plan.entries[i].scene.name));
    CHECK(sameLight(back.entries[i].scene, plan.entries[i].scene));
  }
  // damage anywhere is noticed
  bool accepted = false;
  for (size_t i = 0; i < n; i++) {
    buf[i] ^= 0x10;
    if (unpackPlan(buf, n, back) || back.valid) accepted = true;
    buf[i] ^= 0x10;
  }
  CHECK(!accepted);
  CHECK(!unpackPlan(buf, n - 1, back));
  CHECK(!unpackPlan(buf, 0, back));
  CHECK(packPlan(plan, buf, 20) == 0);
  Plan invalid = {};
  CHECK(packPlan(invalid, buf, sizeof(buf)) == 0);

  // a full plan fits the buffer
  std::string many;
  for (int i = 0; i < MAX_ENTRIES; i++) {
    if (i) many += ",";
    many += entryJson(T0 + 600 * (uint32_t)(i + 1), "s", "candle_on", 30, i);
  }
  CHECK(parse(docJson(many), plan) == ParseError::Ok && plan.count == MAX_ENTRIES);
  const size_t full = packPlan(plan, buf, sizeof(buf));
  CHECK(full > 0 && full <= PACKED_PLAN_MAX);
  std::printf("  packed plan, every entry used: %zu bytes (buffer %zu)\n", full, (size_t)PACKED_PLAN_MAX);
  CHECK(unpackPlan(buf, full, back) && back.count == MAX_ENTRIES && back.entries[MAX_ENTRIES - 1].scene.zones[0].level == MAX_ENTRIES - 1);
  CHECK(crc32((const uint8_t *)"123456789", 9) == 0xCBF43926UL);   // the standard check value
}

static void testLinkEffects() {
  Effect e[ZONE_COUNT] = {};
  std::string line = "E";
  for (int z = 0; z < ZONE_COUNT; z++) {
    char part[25];
    std::snprintf(part, sizeof(part), "%02x%02x%02X%02x%02x%02x%02x%02x%02x%02x%02x%02x", 100 + z, 40, 128, 250 - z, 255, 140, 0, 200, 90, 30, 0, 20 + z);
    line += part;
  }
  CHECK(line.size() == LINK_EFFECT_LINE_LEN);
  CHECK(parseLinkEffects(line.c_str(), line.size(), e));
  CHECK(e[0].fx == 100 && e[0].speed == 40 && e[0].intensity == 128 && e[0].level == 250);
  CHECK(e[0].first[0] == 255 && e[0].first[1] == 140 && e[0].first[2] == 0 && e[0].first[3] == 200);
  CHECK(e[6].fx == 106 && e[6].level == 244 && e[6].second[0] == 90 && e[6].second[3] == 26);
  const std::string cr = line + "\r";
  CHECK(parseLinkEffects(cr.c_str(), cr.size(), e));
  CHECK(!parseLinkEffects(line.c_str(), line.size() - 2, e));
  std::string bad = line;
  bad[9] = 'x';
  CHECK(!parseLinkEffects(bad.c_str(), bad.size(), e));
  bad = line;
  bad[0] = 'Z';
  CHECK(!parseLinkEffects(bad.c_str(), bad.size(), e));
  Zone zones[ZONE_COUNT] = {}, pixels[PIXEL_COUNT] = {};
  CHECK(!parseLinkLine(line.c_str(), line.size(), zones));                // an effect line is no frame of zones
  CHECK(!parseLinkPixels(line.c_str(), line.size(), zones, pixels));
}

static std::string hexOf(const std::vector<uint8_t> &bytes) {
  static const char d[] = "0123456789ABCDEF";
  std::string out;
  for (uint8_t b : bytes) { out += d[b >> 4]; out += d[b & 15]; }
  return out;
}

// The 85 bytes of the settings as kamer-protocol.md lays them out: wake 07:00 on weekdays with 20 minutes
// of rise and 30 of hold, sleep 23:00 every day over 15 minutes until 06:30.
static std::vector<uint8_t> settingsBytes() {
  std::vector<uint8_t> b(SETTINGS_BYTES, 0);
  b[0] = 0x01; b[1] = 0x02;                      // version 258
  b[2] = SETTING_WAKE | SETTING_SLEEP | SETTING_NOTIFY;
  b[3] = 128;
  b[4] = 7; b[5] = 0; b[6] = 0x1F; b[7] = 20; b[8] = 30;
  for (int z = 0; z < ZONE_COUNT; z++) { b[9 + 5 * z] = 255; b[10 + 5 * z] = 140; b[12 + 5 * z] = (uint8_t)(200 + z); b[13 + 5 * z] = (uint8_t)(100 + z); }
  b[44] = 23; b[45] = 0; b[46] = 0x7F; b[47] = 15; b[48] = 6; b[49] = 30;
  b[50] = 255; b[53] = 40; b[54] = 20;           // the night look: the foot only
  return b;
}

static void testSettings() {
  const Settings d = defaultSettings();
  CHECK(d.version == 0 && d.flags == 0x0C && d.strength == 255);
  CHECK(routineAt(d, 0, 420, 0).what == Routine::None);

  const std::vector<uint8_t> bytes = settingsBytes();
  const std::string hex = hexOf(bytes), line = "S" + hex;
  CHECK(hex.size() == SETTINGS_HEX_LEN && line.size() == LINK_SETTINGS_LINE_LEN);
  Settings s = {};
  CHECK(parseLinkSettings(line.c_str(), line.size(), s));
  CHECK(s.version == 258 && s.flags == (SETTING_WAKE | SETTING_SLEEP | SETTING_NOTIFY) && s.strength == 128);
  CHECK(s.wake_hour == 7 && s.wake_minute == 0 && s.wake_days == 0x1F && s.wake_lead_min == 20 && s.wake_hold_min == 30);
  CHECK(zoneIs(s.wake_look[0], 255, 140, 0, 200, 100) && zoneIs(s.wake_look[6], 255, 140, 0, 206, 106));
  CHECK(s.sleep_hour == 23 && s.sleep_days == 0x7F && s.sleep_duration_min == 15 && s.sleep_until_hour == 6 && s.sleep_until_minute == 30);
  CHECK(zoneIs(s.night_look[0], 255, 0, 0, 40, 20) && zoneIs(s.night_look[1], 0, 0, 0, 0, 0));
  const std::string cr = line + "\r";
  CHECK(parseLinkSettings(cr.c_str(), cr.size(), s));
  // lower case, and what is stored reads back the same
  char stored[SETTINGS_HEX_LEN + 1];
  settingsToHex(s, stored);
  CHECK(std::strlen(stored) == SETTINGS_HEX_LEN);
  Settings again = {};
  CHECK(settingsFromHex(stored, SETTINGS_HEX_LEN, again));
  char twice[SETTINGS_HEX_LEN + 1];
  settingsToHex(again, twice);
  CHECK(std::strcmp(stored, twice) == 0);
  CHECK(again.version == 258 && zoneIs(again.wake_look[3], 255, 140, 0, 203, 103) && again.sleep_until_minute == 30);

  // not settings
  Settings keep = defaultSettings();
  CHECK(!parseLinkSettings(line.c_str(), line.size() - 2, keep));
  std::string bad = line;
  bad[20] = 'g';
  CHECK(!parseLinkSettings(bad.c_str(), bad.size(), keep));
  bad = line;
  bad[0] = 'E';
  CHECK(!parseLinkSettings(bad.c_str(), bad.size(), keep));
  CHECK(!settingsFromHex(nullptr, SETTINGS_HEX_LEN, keep));
  struct { int at; uint8_t value; } wrong[] = {{3, 0}, {4, 24}, {5, 60}, {7, 61}, {8, 241}, {44, 24}, {45, 60}, {47, 61}, {48, 24}, {49, 60}};
  for (const auto &w : wrong) {
    std::vector<uint8_t> b = bytes;
    b[w.at] = w.value;
    const std::string h = hexOf(b);
    CHECK(!settingsFromHex(h.c_str(), h.size(), keep));
  }
  CHECK(keep.version == 0 && keep.flags == 0x0C && keep.strength == 255);          // untouched by every refusal
  // bits that mean nothing are dropped, not refused
  std::vector<uint8_t> extra = bytes;
  extra[2] = 0xFF; extra[6] = 0xFF;
  const std::string eh = hexOf(extra);
  CHECK(settingsFromHex(eh.c_str(), eh.size(), keep) && keep.flags == 0x0F && keep.wake_days == 0x7F);

  // the version rule
  Settings current = defaultSettings();
  CHECK(takeSettings(s, current) && current.version == 258);
  Settings older = s;
  older.version = 257; older.strength = 9;
  CHECK(!takeSettings(older, current) && current.strength == 128);
  Settings same = s;
  same.strength = 9;
  CHECK(!takeSettings(same, current) && current.strength == 128);
  Settings newer = s;
  newer.version = 259; newer.strength = 200;
  CHECK(takeSettings(newer, current) && current.version == 259 && current.strength == 200);
  Settings zero = s;
  zero.version = 0;
  CHECK(takeSettings(zero, current) && current.version == 0 && current.flags == 0x0C && current.strength == 255);
  CHECK(!takeSettings(zero, current));                                             // the defaults were there already
  CHECK(takeSettings(older, current) && current.version == 257);                   // and after a reset any number counts again

  // the strength
  CHECK(scaleLevel(0, 128) == 0 && scaleLevel(200, 255) == 200 && scaleLevel(255, 128) == 128);
  CHECK(scaleLevel(1, 1) == 1 && scaleLevel(100, 1) == 1 && scaleLevel(200, 128) == 100);
}

static void testRoutine() {
  Settings s = {};
  const std::string hex = hexOf(settingsBytes());
  CHECK(settingsFromHex(hex.c_str(), hex.size(), s));
  const int MON = 0, FRI = 4, SAT = 5, SUN = 6;
  // wake 07:00 on Monday to Friday: the rise from 06:40, the hold until 07:30. Sleep is 23:00 until 06:30,
  // so 06:35 is free.
  CHECK(routineAt(s, MON, 6 * 60 + 35, 0).what == Routine::None);
  RoutineState r = routineAt(s, MON, 6 * 60 + 40, 0);
  CHECK(r.what == Routine::Wake && r.progress == 0.0f && !r.holding && r.left_s == 1200);
  r = routineAt(s, MON, 6 * 60 + 50, 0);
  CHECK(r.what == Routine::Wake && std::fabs(r.progress - 0.5f) < 1e-6 && r.left_s == 600);
  r = routineAt(s, MON, 6 * 60 + 59, 59);
  CHECK(r.what == Routine::Wake && !r.holding && r.left_s == 1 && r.progress > 0.99f);
  r = routineAt(s, MON, 7 * 60, 0);
  CHECK(r.what == Routine::Wake && r.holding && r.progress == 1.0f && r.left_s == 0);
  CHECK(routineAt(s, MON, 7 * 60 + 29, 59).what == Routine::Wake);
  CHECK(routineAt(s, MON, 7 * 60 + 30, 0).what == Routine::None);
  CHECK(routineAt(s, FRI, 6 * 60 + 50, 0).what == Routine::Wake);
  CHECK(routineAt(s, SAT, 6 * 60 + 50, 0).what == Routine::None);                 // not a wake day
  CHECK(routineAt(s, SUN, 7 * 60, 0).what == Routine::None);

  // sleep 23:00 every day: dimming for 15 minutes, the night look until 06:30 the next morning
  CHECK(routineAt(s, MON, 22 * 60 + 59, 59).what == Routine::None);
  r = routineAt(s, MON, 23 * 60, 0);
  CHECK(r.what == Routine::Sleep && r.progress == 0.0f && !r.holding && r.left_s == 900);
  r = routineAt(s, MON, 23 * 60 + 5, 0);
  CHECK(r.what == Routine::Sleep && std::fabs(r.progress - 1.0f / 3) < 1e-6);
  r = routineAt(s, MON, 23 * 60 + 15, 0);
  CHECK(r.what == Routine::Sleep && r.holding && r.progress == 1.0f);
  r = routineAt(s, 1, 0, 0);                                                      // Tuesday 00:00: Monday's sleep
  CHECK(r.what == Routine::Sleep && r.holding);
  CHECK(routineAt(s, 1, 6 * 60 + 29, 59).what == Routine::Sleep);
  CHECK(routineAt(s, 1, 6 * 60 + 30, 0).what == Routine::None);
  // the day that counts is the day it started
  Settings weekend = s;
  weekend.sleep_days = 1u << SAT;
  CHECK(routineAt(weekend, SAT, 23 * 60 + 30, 0).what == Routine::Sleep);
  CHECK(routineAt(weekend, SUN, 3 * 60, 0).what == Routine::Sleep);               // still Saturday's
  CHECK(routineAt(weekend, SUN, 23 * 60 + 30, 0).what == Routine::None);
  CHECK(routineAt(weekend, SAT, 3 * 60, 0).what == Routine::None);                // Friday had none

  // waking wins from sleeping: the night runs until 08:00, the wake rises at 06:40
  Settings both = s;
  both.sleep_until_hour = 8; both.sleep_until_minute = 0;
  CHECK(routineAt(both, MON, 6 * 60 + 39, 0).what == Routine::Sleep);             // Sunday's night
  CHECK(routineAt(both, MON, 6 * 60 + 45, 0).what == Routine::Wake);
  CHECK(routineAt(both, MON, 7 * 60 + 45, 0).what == Routine::Sleep);             // the wake let go, the night not yet
  CHECK(routineAt(both, MON, 8 * 60, 0).what == Routine::None);

  // a rise that starts before midnight belongs to the wake day after it
  Settings early = s;
  early.flags = SETTING_WAKE;
  early.wake_hour = 0; early.wake_minute = 10; early.wake_lead_min = 30; early.wake_hold_min = 10;
  early.wake_days = 1u << MON;
  r = routineAt(early, SUN, 23 * 60 + 40, 0);
  CHECK(r.what == Routine::Wake && r.progress == 0.0f && r.left_s == 1800);
  r = routineAt(early, SUN, 23 * 60 + 55, 0);
  CHECK(r.what == Routine::Wake && std::fabs(r.progress - 0.5f) < 1e-6);
  CHECK(routineAt(early, MON, 0, 0).what == Routine::Wake);
  CHECK(routineAt(early, MON, 10, 0).holding);
  CHECK(routineAt(early, MON, 20, 0).what == Routine::None);
  CHECK(routineAt(early, MON, 23 * 60 + 50, 0).what == Routine::None);            // Tuesday is no wake day
  CHECK(routineAt(early, SAT, 23 * 60 + 50, 0).what == Routine::None);
  // and a hold that runs past midnight belongs to the day before
  Settings late = early;
  late.wake_hour = 23; late.wake_minute = 30; late.wake_lead_min = 0; late.wake_hold_min = 60;
  CHECK(routineAt(late, MON, 23 * 60 + 29, 0).what == Routine::None);
  r = routineAt(late, MON, 23 * 60 + 30, 0);
  CHECK(r.what == Routine::Wake && r.holding && r.progress == 1.0f);
  CHECK(routineAt(late, 1, 29, 59).what == Routine::Wake);
  CHECK(routineAt(late, 1, 30, 0).what == Routine::None);

  // a sleep without a night: only the dimming; "until" equal to the start means a whole day
  Settings nap = s;
  nap.flags = SETTING_SLEEP;
  nap.sleep_hour = 13; nap.sleep_minute = 0; nap.sleep_duration_min = 10; nap.sleep_until_hour = 13; nap.sleep_until_minute = 5;
  CHECK(routineAt(nap, MON, 13 * 60 + 9, 0).what == Routine::Sleep);              // the dimming is never cut short
  CHECK(routineAt(nap, MON, 13 * 60 + 10, 0).what == Routine::None);
  nap.sleep_until_minute = 0;
  CHECK(routineAt(nap, 1, 12 * 60 + 59, 0).what == Routine::Sleep);
  // switched off, or a time that is no time
  Settings off = s;
  off.flags = SETTING_LIVE;
  CHECK(routineAt(off, MON, 7 * 60, 0).what == Routine::None && routineAt(off, MON, 23 * 60 + 30, 0).what == Routine::None);
  CHECK(routineAt(s, 7, 7 * 60, 0).what == Routine::None && routineAt(s, MON, -1, 0).what == Routine::None);
  CHECK(routineAt(s, MON, 1440, 0).what == Routine::None);
}

static void testLinkHoldAndNotify() {
  uint32_t seconds = 7;
  CHECK(parseLinkHold("T00007080", 9, seconds) && seconds == 28800);
  CHECK(parseLinkHold("T00000000", 9, seconds) && seconds == 0);
  CHECK(parseLinkHold("T00015180\r", 10, seconds) && seconds == 86400);
  CHECK(parseLinkHold("Tffffffff", 9, seconds) && seconds == 86400);              // more than a day is a day
  seconds = 5;
  CHECK(!parseLinkHold("T0000708", 8, seconds) && !parseLinkHold("T0000708g", 9, seconds) && !parseLinkHold("X00007080", 9, seconds));
  CHECK(seconds == 5);
  const std::string n = "N" + hexOf({10, 2, 128, 128, 255, 0, 80, 255, 60, 1, 2, 3, 4});
  CHECK(n.size() == LINK_NOTIFY_LINE_LEN);
  uint8_t s = 0;
  Effect e = {};
  CHECK(parseLinkNotify(n.c_str(), n.size(), s, e));
  CHECK(s == 10 && e.fx == 2 && e.speed == 128 && e.intensity == 128 && e.level == 255);
  CHECK(e.first[0] == 0 && e.first[1] == 80 && e.first[2] == 255 && e.first[3] == 60 && e.second[0] == 1 && e.second[3] == 4);
  for (uint8_t wrong : {0, 121, 255}) {
    const std::string w = "N" + hexOf({wrong, 2, 128, 128, 255, 0, 80, 255, 60, 0, 0, 0, 0});
    CHECK(!parseLinkNotify(w.c_str(), w.size(), s, e));
  }
  CHECK(s == 10);
  CHECK(!parseLinkNotify(n.c_str(), n.size() - 1, s, e));
  // one kind of line is never taken for another
  Zone zones[ZONE_COUNT] = {};
  Effect effects[ZONE_COUNT] = {};
  Settings settings = {};
  CHECK(!parseLinkLine(n.c_str(), n.size(), zones) && !parseLinkEffects(n.c_str(), n.size(), effects));
  CHECK(!parseLinkSettings(n.c_str(), n.size(), settings) && !parseLinkHold(n.c_str(), n.size(), seconds));
}

static void testLink() {
  Zone zones[ZONE_COUNT] = {};
  std::string line = "Z";
  for (int z = 0; z < ZONE_COUNT; z++) {
    char part[11];
    std::snprintf(part, sizeof(part), "%02x%02X%02x%02x%02x", 10 + z, 200, 0, 255, z);
    line += part;
  }
  CHECK(line.size() == LINK_LINE_LEN);
  CHECK(parseLinkLine(line.c_str(), line.size(), zones));
  CHECK(zones[0].r == 10 && zones[0].g == 200 && zones[0].b == 0 && zones[0].w == 255 && zones[0].level == 0);
  CHECK(zones[6].r == 16 && zones[6].level == 6);
  const std::string cr = line + "\r";
  CHECK(parseLinkLine(cr.c_str(), cr.size(), zones));
  CHECK(!parseLinkLine(line.c_str(), line.size() - 1, zones));          // cut off
  const std::string longer = line + "0";
  CHECK(!parseLinkLine(longer.c_str(), longer.size(), zones));
  std::string bad = line;
  bad[5] = 'g';
  CHECK(!parseLinkLine(bad.c_str(), bad.size(), zones));
  bad = line;
  bad[0] = 'X';
  CHECK(!parseLinkLine(bad.c_str(), bad.size(), zones));
  CHECK(!parseLinkLine("", 0, zones));
  CHECK(!parseLinkLine(":", 1, zones));                                   // the relay's sign of life
  // per pixel: the zones and then the pixels
  std::string pline = "P" + line.substr(1);
  for (int i = 0; i < PIXEL_COUNT; i++) {
    char part[11];
    std::snprintf(part, sizeof(part), "%02x%02X%02x%02x%02x", i, 100 + i, 1, 2, 250 - i);
    pline += part;
  }
  Zone pz[ZONE_COUNT] = {}, px[PIXEL_COUNT] = {};
  CHECK(pline.size() == LINK_PIXEL_LINE_LEN);
  CHECK(parseLinkPixels(pline.c_str(), pline.size(), pz, px));
  CHECK(pz[0].r == 10 && pz[6].r == 16 && pz[6].level == 6);
  CHECK(zoneIs(px[0], 0, 100, 1, 2, 250) && zoneIs(px[43], 43, 143, 1, 2, 207));
  const std::string pcr = pline + "\r";
  CHECK(parseLinkPixels(pcr.c_str(), pcr.size(), pz, px));
  CHECK(!parseLinkPixels(pline.c_str(), pline.size() - 1, pz, px));
  CHECK(!parseLinkPixels((pline + "0").c_str(), pline.size() + 1, pz, px));
  CHECK(!parseLinkPixels(line.c_str(), line.size(), pz, px));             // a "Z" line is not one
  CHECK(!parseLinkLine(pline.c_str(), pline.size(), zones));              // and the other way round
  Zone keep[PIXEL_COUNT];
  std::memcpy(keep, px, sizeof(keep));
  for (size_t k = 1; k < pline.size(); k += 37) {                         // a bad digit anywhere: nothing is written
    std::string wrong = pline;
    wrong[k] = 'x';
    px[0].r = 77;
    CHECK(!parseLinkPixels(wrong.c_str(), wrong.size(), pz, px) && px[0].r == 77);
  }
  CHECK(validLinkCode("ABCDEFGH") && validLinkCode("Z2345678"));
  CHECK(!validLinkCode("ABCDEFG") && !validLinkCode("ABCDEFGHJ") && !validLinkCode(""));
  CHECK(!validLinkCode("ABCDEFG1") && !validLinkCode("ABCDEFGO") && !validLinkCode("abcdefgh") && !validLinkCode(nullptr));
}

void testDefaultSegments() {
  // mk2: 44 pixels, 22 a face; the map of the model (1-based leds 1, 2-7, 8, 9-14, 15, 16-21, 22 | 23 ... 44)
  const unsigned up[8] = {0, 1, 7, 8, 14, 15, 21, 22};
  unsigned start = 0, stop = 0;
  for (unsigned j = 0; j < 7; j++) {
    defaultSegment(44, true, j, start, stop);
    CHECK(start == up[j] && stop == up[j + 1]);
    defaultSegment(44, true, 13 - j, start, stop);                         // the same zone coming down
    CHECK(start == 44 - up[j + 1] && stop == 44 - up[j]);
    defaultSegment(22, false, j, start, stop);
    CHECK(start == up[j] && stop == up[j + 1]);
  }
  // any length: the segments join, cover the strip and none is empty
  for (unsigned total : {14u, 30u, 43u, 44u, 45u, 52u, 88u, 300u}) {
    unsigned at = 0;
    bool fine = true;
    for (unsigned j = 0; j < 14; j++) {
      defaultSegment(total, true, j, start, stop);
      if (start != at || stop <= start) fine = false;
      at = stop;
    }
    CHECK(fine && at == total);
  }
  defaultSegment(44, true, 14, start, stop);
  CHECK(start == 44 && stop == 44);
}

static void testMerged() {
  // 44 pixels: 0 and 43 at the foot, 21 and 22 at the top
  CHECK(mergedPixel(0, 44) == 0 && mergedPixel(1, 44) == 43 && mergedPixel(2, 44) == 1 && mergedPixel(3, 44) == 42);
  CHECK(mergedPixel(42, 44) == 21 && mergedPixel(43, 44) == 22);
  // every pixel exactly once, for an even and an odd strip
  for (unsigned total : {44u, 52u, 45u, 2u, 1u}) {
    std::vector<int> seen(total, 0);
    for (unsigned i = 0; i < total; i++) { CHECK(mergedPixel(i, total) < total); seen[mergedPixel(i, total)]++; }
    for (unsigned i = 0; i < total; i++) CHECK(seen[i] == 1);
  }
  // one segment for each zone over the merged strip: twice the pixels of a face
  unsigned start = 0, stop = 0, sizes[ZONE_COUNT];
  for (unsigned j = 0; j < ZONE_COUNT; j++) { defaultSegment(44, false, j, start, stop); sizes[j] = stop - start; }
  const unsigned want[ZONE_COUNT] = {2, 12, 2, 12, 2, 12, 2};
  for (unsigned j = 0; j < ZONE_COUNT; j++) CHECK(sizes[j] == want[j]);
}

static void testZoneList() {
  CHECK(parseZoneList("") == 0 && parseZoneList(nullptr) == 0);
  CHECK(parseZoneList("3") == 0x04);
  CHECK(parseZoneList("3,5") == 0x14 && parseZoneList(" 5 3 ") == 0x14 && parseZoneList("3;3") == 0x04);
  CHECK(parseZoneList("1234567") == 0x7f);
  CHECK(parseZoneList("0, 8, 9, x") == 0);                 // outside 1..7: ignored
}

// ---- looks per pixel ("looks") ------------------------------------------------------------------------

// A look in which pixel i is [i, 2i, 3, 4, level].
static std::string lookHex(int level, int pixels = PIXEL_COUNT) {
  std::string s;
  char part[11];
  for (int i = 0; i < pixels; i++) {
    std::snprintf(part, sizeof(part), "%02x%02X%02x%02x%02x", i, 2 * i, 3, 4, level);   // both cases of hex
    s += part;
  }
  return s;
}
static std::string withLooks(const std::string &doc, const std::string &looks) {
  return doc.substr(0, doc.size() - 1) + ",\"looks\":" + looks + "}";
}

static void testLooks(const std::string &dir) {
  const std::string entries = entryJson(T0 + 100, "after23_glass", "fade", 2, 10) + "," +
                              entryJson(T0 + 200, "warm_white", "fade", 2, 20) + "," +
                              entryJson(T0 + 300, "day", "candle_off", 30, 0);
  const std::string doc = docJson(entries);
  Plan plan;

  // without "looks": nothing per pixel, as before 0.1.5
  CHECK(parse(doc, plan) == ParseError::Ok);
  CHECK(!plan.now.has_pixels && !plan.entries[0].scene.has_pixels);

  // every scene of the name gets the look, the others keep their zones only
  CHECK(parse(withLooks(doc, "{\"warm_white\":\"" + lookHex(99) + "\"}"), plan) == ParseError::Ok);
  CHECK(plan.now.has_pixels && plan.entries[1].scene.has_pixels);
  CHECK(!plan.entries[0].scene.has_pixels && !plan.entries[2].scene.has_pixels);
  for (int i = 0; i < PIXEL_COUNT; i++) {
    CHECK(zoneIs(plan.now.pixels[i], i, 2 * i, 3, 4, 99));
    CHECK(zoneIs(plan.entries[1].scene.pixels[i], i, 2 * i, 3, 4, 99));
  }
  CHECK(zoneIs(plan.now.zones[0], 0, 0, 0, 255, 200));           // the zones stay what they were
  CHECK(plan.count == 3 && plan.entries[1].duration_s == 2);

  // two looks, and "looks" in front of the scenes it is for
  const std::string front = "{\"looks\":{\"after23_glass\":\"" + lookHex(7) + "\",\"warm_white\":\"" + lookHex(8) + "\"}," + doc.substr(1);
  CHECK(parse(front, plan) == ParseError::Ok);
  CHECK(plan.entries[0].scene.has_pixels && plan.entries[0].scene.pixels[43].level == 7);
  CHECK(plan.now.has_pixels && plan.now.pixels[43].level == 8 && plan.now.pixels[43].r == 43);

  // a look that is too short, too long, not hex or not a string is left out; the plan still holds, and a
  // good look beside it is still used
  const std::string good = "\"warm_white\":\"" + lookHex(5) + "\"";
  const std::string bad[] = {
      "\"after23_glass\":\"" + lookHex(5, PIXEL_COUNT - 1) + "\"", "\"after23_glass\":\"" + lookHex(5) + "00\"",
      "\"after23_glass\":\"" + lookHex(5).substr(0, LOOK_HEX_LEN - 1) + "g\"", "\"after23_glass\":\"\"",
      "\"after23_glass\":12", "\"after23_glass\":[1,2,3]", "\"after23_glass\":{\"a\":\"b\"}", "\"after23_glass\":null",
      "\"after23_glass\":\"" + lookHex(5).substr(0, LOOK_HEX_LEN - 2) + "\\u0041\""};
  for (const std::string &b : bad) {
    CHECK(parse(withLooks(doc, "{" + b + "," + good + "}"), plan) == ParseError::Ok);
    CHECK(!plan.entries[0].scene.has_pixels);
    CHECK(plan.now.has_pixels && plan.now.pixels[1].level == 5);
    CHECK(parse(withLooks(doc, "{" + good + "," + b + "}"), plan) == ParseError::Ok);
    CHECK(!plan.entries[0].scene.has_pixels && plan.now.has_pixels);
  }
  // "looks" that is not an object, or empty, or for a scene that is not in the plan
  for (const char *other : {"[]", "12", "\"x\"", "null", "{}", "{\"oranje\":\"00\"}"}) {
    CHECK(parse(withLooks(doc, other), plan) == ParseError::Ok);
    CHECK(!plan.now.has_pixels && plan.count == 3);
  }
  CHECK(parse(withLooks(doc, "{\"oranje\":\"" + lookHex(1) + "\"}"), plan) == ParseError::Ok);
  CHECK(!plan.now.has_pixels && !plan.entries[0].scene.has_pixels);
  // a name longer than a scene's name can be: matches nothing
  CHECK(parse(withLooks(doc, "{\"warm_whitewarm_whitewarm_whitewarm_white\":\"" + lookHex(1) + "\"}"), plan) == ParseError::Ok);
  CHECK(!plan.now.has_pixels);

  // cut off anywhere: never a plan, never a read past the end (the sanitizers watch)
  const std::string full = withLooks(doc, "{\"warm_white\":\"" + lookHex(99) + "\"}");
  for (size_t n = 0; n < full.size(); n++) {
    const std::string cut = full.substr(0, n);
    CHECK(parsePlan(cut.data(), cut.size(), plan) != ParseError::Ok && !plan.valid);
  }

  // the same light: the pixels count
  Plan a, b;
  CHECK(parse(withLooks(doc, "{\"warm_white\":\"" + lookHex(99) + "\"}"), a) == ParseError::Ok);
  CHECK(parse(withLooks(doc, "{\"warm_white\":\"" + lookHex(98) + "\"}"), b) == ParseError::Ok);
  CHECK(sameLight(a.now, a.entries[1].scene) == false);          // other zones (level 200 and 20)
  CHECK(!sameLight(a.now, b.now));                               // same zones, other pixels
  CHECK(parse(doc, b) == ParseError::Ok);
  CHECK(!sameLight(a.now, b.now));                               // with and without pixels
  CHECK(sameLight(a.now, a.now));

  // the director reports a change when only the pixels of the scene change
  Director director;
  Inputs in = {};
  in.now = T0 + 10;
  in.minute_of_day = 600;
  Change change;
  CHECK(director.update(&b, in, change) && !change.target.has_pixels);
  CHECK(!director.update(&b, in, change));
  CHECK(director.update(&a, in, change) && change.target.has_pixels && change.target.pixels[2].g == 4);
  CHECK(!director.update(&a, in, change));

  // kept in flash and read back
  static uint8_t buf[PACKED_PLAN_MAX];
  const size_t n = packPlan(a, buf, sizeof(buf));
  Plan back;
  CHECK(n > 0 && unpackPlan(buf, n, back));
  CHECK(back.now.has_pixels && sameLight(back.now, a.now) && !back.entries[0].scene.has_pixels);
  CHECK(sameLight(back.entries[1].scene, a.entries[1].scene));
  // a plan as 0.1.4 kept it ("DLP1") is not read
  buf[3] = '1';
  CHECK(!unpackPlan(buf, n, back) && !back.valid);

  // the plan as the server writes it now
  const std::string live = readFile(dir + "/light-looks.json");
  CHECK(!live.empty() && parse(live, plan) == ParseError::Ok);
  int with = plan.now.has_pixels ? 1 : 0;
  for (int i = 0; i < plan.count; i++) with += plan.entries[i].scene.has_pixels ? 1 : 0;
  CHECK(with > 0);
  std::printf("  plan with looks: %zu bytes, %d entries, %d scenes per pixel\n", live.size(), plan.count, with);
}

int main(int argc, char **argv) {
  const std::string dir = argc > 1 ? argv[1] : ".";
  testParseSample(dir);
  testParseErrors();
  testFallback();
  testDirector(dir);
  testSchedule();
  testHeights();
  testPolling();
  testHttp(dir);
  testPersistence(dir);
  testLink();
  testLinkEffects();
  testLinkHoldAndNotify();
  testSettings();
  testRoutine();
  testDefaultSegments();
  testZoneList();
  testMerged();
  testLooks(dir);
  std::printf("%d checks, %d failed\n", checks, failures);
  return failures ? 1 : 0;
}
