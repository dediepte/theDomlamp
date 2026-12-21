// The link through the server: the lamp keeps one stream open to the relay (web/deploy/link/link.py)
// and shows what a browser with the lamp's code sends there. For a lamp that the browser cannot reach
// itself: a page on https may not talk to a device in the house (web/src/lamplink.js has the direct way).
// Runs in a task of its own, like the plan fetch. ESP32 family only.
#pragma once

#include <atomic>

#include "domlamp_core.h"

namespace domlamp {

struct LinkFrame {
  bool end;                    // the browser let go: back to the tower at once
  Zone zones[ZONE_COUNT];
  bool has_pixels;             // a "P" line: the pixels as well
  Zone pixels[PIXEL_COUNT];
  bool has_effects;            // an "E" line: an effect per zone, played by the lamp
  Effect effects[ZONE_COUNT];
  uint32_t hold_s;             // how long this frame is held (the "T" line before it); 0 = the usual time
};

class Linker {
 public:
  // Starts the task that connects, reads and reconnects until stop(). False when it runs already or cannot be made.
  // fw: this firmware's version, told to the relay with every stream; it must stay valid.
  bool start(const Url &url, bool verify, const char *fw);
  // What the lamp tells the relay when it opens the stream: the version of its settings and what it follows.
  void setStatus(uint16_t settings_version, uint8_t state) { sv_.store(settings_version); st_.store(state); }
  // Close the stream and open it again at once, so that the relay hears the status of this moment.
  void reconnect() { again_.store(true); }
  // Asks the task to close the stream and end; running() turns false once it has.
  void stop() { stop_.store(true); }
  bool running() const { return running_.load(); }
  bool connected() const { return connected_.load(); }
  // Unix seconds for the certificate's validity dates; 0 = no clock yet (https then waits).
  void setClock(uint32_t now) { now_.store(now); }
  // The newest frame since the last call, if any. Older ones in between are skipped: only the last counts.
  bool take(LinkFrame &out);
  // Settings ("S") and a notification ("N") wait apart from the frames: a frame behind them must not push them out.
  bool takeSettings(Settings &out);
  bool takeNotify(uint8_t &seconds, Effect &effect);
  // "F": the browser takes the lamp over from a look of its own; true once for each one that came in.
  bool takeFollow() { return follow_.exchange(false); }
  // The mark of the server's plan ("L"), when one came in since the last call.
  bool takePlan(uint32_t &mark) { if (!fresh_plan_.exchange(false)) return false; mark = plan_mark_.load(); return true; }
  uint32_t frames() const { return frames_.load(); }
  uint32_t connects() const { return connects_.load(); }
  // Text of the last failure, empty when the stream is up. Read from the loop while the task may write it:
  // a torn text is possible and harmless (it is only shown).
  const char *error() const { return error_; }

 private:
  static void taskMain(void *self);
  void run();
  bool stream();               // one connection, until it ends; true when it had been up
  void setError(const char *text);
  bool pause(uint32_t ms);     // false when stop() was asked meanwhile

  Url url_ = {};
  bool verify_ = true;
  const char *fw_ = "";
  std::atomic<uint16_t> sv_{0};
  std::atomic<uint8_t> st_{0};
  std::atomic<bool> again_{false};
  std::atomic<bool> fresh_settings_{false};
  Settings settings_ = {};
  std::atomic<bool> fresh_notify_{false};
  std::atomic<bool> fresh_plan_{false};
  std::atomic<bool> follow_{false};
  std::atomic<uint32_t> plan_mark_{0};
  uint8_t notify_s_ = 0;
  Effect notify_ = {};
  std::atomic<bool> stop_{false};
  std::atomic<bool> running_{false};
  std::atomic<bool> connected_{false};
  std::atomic<uint32_t> now_{0};
  std::atomic<uint32_t> frames_{0};
  std::atomic<uint32_t> connects_{0};
  std::atomic<bool> fresh_{false};
  LinkFrame frame_ = {};
  char error_[48] = "";
};

}  // namespace domlamp
