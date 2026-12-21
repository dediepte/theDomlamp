// See domlamp_link.h.
#ifdef ARDUINO_ARCH_ESP32

#include "domlamp_link.h"

#include "domlamp_net.h"

#include <memory>
#include <new>

#include "domlamp_certs.h"

namespace domlamp {

namespace {

constexpr uint32_t TASK_STACK = 12288;       // as the plan fetch: BearSSL works on the stack
constexpr uint32_t HEAP_NEEDED = 70000;      // free in total before a TLS stream is opened: it keeps about
                                             // 45 kB for as long as it is up, and the plan fetch needs its own
constexpr uint32_t BLOCK_NEEDED = 20000;     // in one piece: the receive buffer
constexpr uint32_t SILENCE_MS = 40000;       // the relay sends a sign of life every 10 s
constexpr uint32_t RETRY_MIN_MS = 5000, RETRY_MAX_MS = 60000;

portMUX_TYPE frameLock = portMUX_INITIALIZER_UNLOCKED;

}  // namespace

bool Linker::start(const Url &url, bool verify, const char *fw) {
  if (running_.load()) return false;
  url_ = url;
  verify_ = verify;
  fw_ = fw ? fw : "";
  again_.store(false);
  stop_.store(false);
  running_.store(true);
  if (xTaskCreateUniversal(taskMain, "domlink", TASK_STACK, this, 1, nullptr, 0) != pdPASS) {
    running_.store(false);
    setError("no memory for the link task");
    return false;
  }
  return true;
}

bool Linker::take(LinkFrame &out) {
  if (!fresh_.load()) return false;
  portENTER_CRITICAL(&frameLock);
  out = frame_;
  fresh_.store(false);
  portEXIT_CRITICAL(&frameLock);
  return true;
}

bool Linker::takeSettings(Settings &out) {
  if (!fresh_settings_.load()) return false;
  portENTER_CRITICAL(&frameLock);
  out = settings_;
  fresh_settings_.store(false);
  portEXIT_CRITICAL(&frameLock);
  return true;
}

bool Linker::takeNotify(uint8_t &seconds, Effect &effect) {
  if (!fresh_notify_.load()) return false;
  portENTER_CRITICAL(&frameLock);
  seconds = notify_s_;
  effect = notify_;
  fresh_notify_.store(false);
  portEXIT_CRITICAL(&frameLock);
  return true;
}

void Linker::setError(const char *text) { strlcpy(error_, text, sizeof(error_)); }

bool Linker::pause(uint32_t ms) {
  for (uint32_t waited = 0; waited < ms; waited += 100) {
    if (stop_.load()) return false;
    vTaskDelay(pdMS_TO_TICKS(100));
  }
  return !stop_.load();
}

void Linker::taskMain(void *self) {
  Linker *linker = static_cast<Linker *>(self);
  linker->run();
  linker->connected_.store(false);
  linker->running_.store(false);
  vTaskDelete(nullptr);
}

void Linker::run() {
  uint32_t retry = RETRY_MIN_MS;
  while (!stop_.load()) {
    if (WiFi.status() != WL_CONNECTED) {
      setError("no network");
    } else if (url_.tls && verify_ && now_.load() == 0) {
      setError("waiting for the clock");
    } else if (stream()) {
      retry = RETRY_MIN_MS;                  // it had been up: try again soon
    } else {
      retry = min(retry * 2, RETRY_MAX_MS);
    }
    connected_.store(false);
    // asked to open the stream again (new settings, another status): no waiting, it is not a failure
    if (again_.exchange(false)) {
      retry = RETRY_MIN_MS;
      // a breath between two handshakes, so the idle task runs (the task watchdog watches it)
      if (!pause(1500)) return;
      continue;
    }
    if (!pause(retry)) return;
  }
}

bool Linker::stream() {
  if (url_.tls && url_.port != 443) {
    setError("https works on port 443 only");
    return false;
  }
  if (url_.tls && !tlsRoom(HEAP_NEEDED, BLOCK_NEEDED)) {
    setError("not enough free memory for TLS");
    return false;
  }
  WiFiClient tcp;
  PoliteClient polite(tcp);
  std::unique_ptr<ESP_SSLClient> tls;
  Client *io = &tcp;

  if (!tcp.connect(url_.host, url_.port, 8000)) {
    setError("cannot connect to the server");
    return false;
  }
  tcp.setTimeout(8);
  tcp.setNoDelay(true);
  if (url_.tls) {
    tls.reset(new (std::nothrow) ESP_SSLClient());
    if (!tls) {
      setError("no memory for TLS");
      tcp.stop();
      return false;
    }
    tls->setClient(&polite);
    tls->setBufferSizes(TLS_RX_BUFFER, TLS_TX_BUFFER);
    tls->setHandshakeTimeout(8);
    if (verify_) {
      tls->setCACert(ROOTS_PEM);
      tls->setX509Time(now_.load());
    } else {
      tls->setInsecure();
    }
    bool shook;
    {
      HandshakeTurn turn;
      shook = tls->connect(url_.host, url_.port);
    }
    if (!shook) {
      setError("TLS handshake failed");
      tcp.stop();
      return false;
    }
    io = tls.get();
  }

  // HTTP/1.0: the answer then comes as it is, not in chunks, until the connection closes.
  // With the status of this moment behind the address (0.2): the relay keeps it for whoever asks about this lamp.
  char request[sizeof(url_.host) + sizeof(url_.path) + 160];
  const int request_len = snprintf(request, sizeof(request),
                                   "GET %s?fw=%.24s&sv=%u&st=%u HTTP/1.0\r\nHost: %s\r\nUser-Agent: domlamp-wled/1\r\n"
                                   "Accept: text/event-stream\r\n\r\n",
                                   url_.path, fw_, (unsigned)sv_.load(), (unsigned)st_.load(), url_.host);
  again_.store(false);                       // what was asked for before this request is in it
  io->write(reinterpret_cast<const uint8_t *>(request), (size_t)request_len);

  char line[LINK_PIXEL_LINE_LEN + 8];
  uint32_t pixelsAt = 0;                     // when the last "P" line came
  bool hadPixels = false;
  uint32_t hold_s = 0;                       // from a "T" line, for the frame right behind it
  size_t len = 0;
  bool overflow = false, up = false;
  int headerLines = 0;                       // -1 once the headers are over
  uint32_t lastData = millis();
  while (!stop_.load() && !again_.load()) {
    const int available = io->available();
    if (available <= 0) {
      if (!io->connected()) {
        if (!up) setError("the server closed the stream");
        break;
      }
      if (millis() - lastData > SILENCE_MS) {
        setError("the stream went silent");
        break;
      }
      vTaskDelay(pdMS_TO_TICKS(5));
      continue;
    }
    lastData = millis();
    uint8_t chunk[96];
    const int got = io->read(chunk, min((size_t)available, sizeof(chunk)));
    for (int k = 0; k < got; k++) {
      const char c = (char)chunk[k];
      if (c != '\n') {
        if (len < sizeof(line) - 1) line[len++] = c;
        else overflow = true;
        continue;
      }
      line[len] = 0;
      if (headerLines >= 0) {
        if (headerLines == 0 && !strstr(line, " 200")) {          // the status line
          snprintf(error_, sizeof(error_), "the relay answered: %.24s", line);
          io->stop();
          tcp.stop();
          return false;
        }
        const bool blank = len == 0 || (len == 1 && line[0] == '\r');
        headerLines = blank && !overflow ? -1 : headerLines + 1;
        if (headerLines < 0) {
          up = true;
          error_[0] = 0;
          connects_.fetch_add(1);
          connected_.store(true);
        }
      } else if (!overflow) {
        LinkFrame frame = {};
        bool is_frame = false;
        Settings settings;
        uint8_t notify_s = 0;
        Effect notify = {};
        uint32_t plan_mark = 0;
        if (line[0] == 'F' && (len == 1 || (len == 2 && line[1] == '\r'))) {
          follow_.store(true);
        } else if (parseLinkPlan(line, len, plan_mark)) {
          plan_mark_.store(plan_mark);
          fresh_plan_.store(true);
        } else if (parseLinkHold(line, len, hold_s)) {
          // nothing to show: it goes with the frames that follow
        } else if (parseLinkSettings(line, len, settings)) {
          portENTER_CRITICAL(&frameLock);
          settings_ = settings;
          fresh_settings_.store(true);
          portEXIT_CRITICAL(&frameLock);
        } else if (parseLinkNotify(line, len, notify_s, notify)) {
          portENTER_CRITICAL(&frameLock);
          notify_s_ = notify_s;
          notify_ = notify;
          fresh_notify_.store(true);
          portEXIT_CRITICAL(&frameLock);
        } else if (line[0] == 'X') {
          frame.end = true;
          is_frame = true;
        } else if (parseLinkPixels(line, len, frame.zones, frame.pixels)) {
          frame.has_pixels = true;
          is_frame = true;
          hadPixels = true;
          pixelsAt = millis();
          frames_.fetch_add(1);
        } else if (parseLinkEffects(line, len, frame.effects)) {
          frame.has_effects = true;
          is_frame = true;
          frames_.fetch_add(1);
        } else if (parseLinkLine(line, len, frame.zones)) {
          // right behind a "P" line: the same frame once more, for lamps that cannot read that one
          is_frame = !(hadPixels && millis() - pixelsAt < 500);
          if (is_frame) frames_.fetch_add(1);
        }
        if (is_frame) {
          frame.hold_s = hold_s;
          hold_s = 0;                        // a "T" goes with the next frame only, not with all that follow
          portENTER_CRITICAL(&frameLock);
          frame_ = frame;
          fresh_.store(true);
          portEXIT_CRITICAL(&frameLock);
        }
      }
      len = 0;
      overflow = false;
    }
  }
  io->stop();
  tcp.stop();
  return up;
}

}  // namespace domlamp

#endif  // ARDUINO_ARCH_ESP32
