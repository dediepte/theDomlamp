// What the plan fetch (domlamp_fetch.cpp) and the link stream (domlamp_link.cpp) share: the TLS library
// with the same switches in both, and the TCP client that keeps the core free while TLS waits.
//
// WLED 16 builds on a framework whose mbedTLS has TLS switched off (CONFIG_MBEDTLS_TLS_DISABLED) and that
// ships no WiFiClientSecure, so the TLS here is BearSSL, through the ESP_SSLClient library, on top of a
// plain WiFiClient. BearSSL speaks TLS 1.2.
#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClient.h>

// Keep BearSSL's client context inside the ESP_SSLClient object instead of in a separate allocation that
// the library frees when the handshake fails: only then can the reason of the failure still be read.
#define STATIC_SSLCLIENT_CONTEXT
// WLED sets BEARSSL_SSL_BASIC for every build (meant for the ESP8266 core). In this library it would
// switch off elliptic curves, and the plan server's certificate chain is ECDSA.
#undef BEARSSL_SSL_BASIC
#include <ESP_SSLClient.h>

namespace domlamp {

constexpr int TLS_RX_BUFFER = 16384;         // a full TLS record: the server does not negotiate smaller ones
constexpr int TLS_TX_BUFFER = 1024;          // a request is about 150 bytes

// One TLS handshake at a time, with a breath after it. A handshake computes about 2.5 s in one piece on a C3
// (the library does not come back to the client in between), and on a single core the idle task does not run
// meanwhile; the task watchdog restarts the lamp when the idle task waits 10 s. The fetch and the link used to
// shake hands right behind each other (5.3 s at the start, 8 s and more with a third). Measured 13 Dec 2026.
// Tried and dropped: the TLS tasks at the idle task's priority (the handshake then misses its 8 s), and a sleep
// between the steps of a handshake (it has no steps to sleep between).
class HandshakeTurn {
 public:
  HandshakeTurn() {
    static SemaphoreHandle_t made = xSemaphoreCreateMutex();
    lock_ = made;
    // Not had within 15 s (the other handshake hangs): go on without the turn, and do not give back what
    // was never taken (giving another task's mutex stops the lamp on an assert).
    held_ = lock_ && xSemaphoreTake(lock_, pdMS_TO_TICKS(15000)) == pdTRUE;
  }
  ~HandshakeTurn() {
    vTaskDelay(pdMS_TO_TICKS(20));               // the idle task's turn, before the next handshake
    if (held_) xSemaphoreGive(lock_);
  }
 private:
  SemaphoreHandle_t lock_;
  bool held_ = false;
};

// The largest free block. Measuring it walks the heap with interrupts off, and on a C3 that can garble the frame
// the LEDs are being sent at that moment (WLED guards its own measurement for it, wled.cpp). So wait until the
// strip is not sending, 150 ms at most. The usermod sets the hook; without one the measurement is taken at once.
#ifndef DOMLAMP_HEAP_WAIT
#define DOMLAMP_HEAP_WAIT 1
#endif
inline bool (*&ledsBusyHook())() { static bool (*hook)() = nullptr; return hook; }
inline uint32_t largestBlock() {
#if DOMLAMP_HEAP_WAIT
  const unsigned long t0 = millis();
  while (ledsBusyHook() && ledsBusyHook()() && millis() - t0 < 150) delay(1);
#endif
  return ESP.getMaxAllocHeap();
}

// Is there room for a TLS connection that takes `heap` bytes in all, `block` of them in one piece? Asked of
// the chip's own heap, also on a board with PSRAM. On the S2 Mini (57 kB free, 2 MB PSRAM beside it) asking
// less of the own heap did let the connection through, but left WLED without a free block of 14 kB: it
// dropped its segments and reported "effect RAM depleted" (measured 7 and 8 Dec 2026). Such a board says
// "not enough free memory for TLS" and keeps working by the clock.
inline bool tlsRoom(uint32_t heap, uint32_t block) {
  return ESP.getFreeHeap() >= heap && largestBlock() >= block;
}

// The TCP connection as the TLS library sees it. The library polls available() in a tight loop while it
// waits for the server; sleeping here when nothing has arrived gives the core back to WLED's loop (on a
// single-core chip) and to the idle task, whose watchdog would otherwise restart the lamp after 10 s.
class PoliteClient : public Client {
 public:
  explicit PoliteClient(WiFiClient &tcp) : tcp_(tcp) {}
  int connect(IPAddress ip, uint16_t port) override { return tcp_.connect(ip, port); }
  int connect(const char *host, uint16_t port) override { return tcp_.connect(host, port); }
  size_t write(uint8_t b) override { return tcp_.write(b); }
  size_t write(const uint8_t *buf, size_t size) override { return tcp_.write(buf, size); }
  int available() override {
    const int n = tcp_.available();
    if (n <= 0) vTaskDelay(pdMS_TO_TICKS(2));
    return n;
  }
  int read() override { return tcp_.read(); }
  int read(uint8_t *buf, size_t size) override { return tcp_.read(buf, size); }
  int peek() override { return tcp_.peek(); }
  void flush() override { tcp_.flush(); }
  void stop() override { tcp_.stop(); }
  uint8_t connected() override { return tcp_.connected(); }
  operator bool() override { return tcp_.connected(); }

 private:
  WiFiClient &tcp_;
};

}  // namespace domlamp
