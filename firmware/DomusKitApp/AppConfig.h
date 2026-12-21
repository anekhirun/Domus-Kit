/*********************************************************************************
 *  MIT License
 *
 *  Copyright (c) 2026 Rattapon A.
 *
 *  https://github.com/anekhirun/Domus-Kit
 *
 *  Permission is hereby granted, free of charge, to any person obtaining a copy
 *  of this software and associated documentation files (the "Software"), to deal
 *  in the Software without restriction, including without limitation the rights
 *  to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 *  copies of the Software, and to permit persons to whom the Software is
 *  furnished to do so, subject to the following conditions:
 *
 *  The above copyright notice and this permission notice shall be included in all
 *  copies or substantial portions of the Software.
 *
 *  THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 *  IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 *  FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 *  AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 *  LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 *  OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 *  SOFTWARE.
 *
 ********************************************************************************/

// DomusKitApp - persistent no-code configuration, compact JSON and GPIO safety.
// Pure C/C++ (no Arduino String / ArduinoJson dependency) so the same logic can
// be host-tested with a tiny nvs/gpio stub.

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <ctype.h>
#include <strings.h>
#include <nvs.h>
#include <driver/gpio.h>

#define DK_APP_MAX_CHANNELS 4
#define DK_APP_JSON_MAX     3072

static const char DK_APP_NVS_NAMESPACE[] = "dk_app";
static const char DK_APP_NVS_KEY[] = "cfg";
static const char DK_APP_NVS_DIRTY_KEY[] = "dirty";

inline bool appSetErr(char *err, size_t errCap, const char *fmt, ...) {
  if (err && errCap) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, errCap, fmt, ap);
    va_end(ap);
  }
  return false;
}

// UTF-8 byte capacities allow the documented character limits for Thai text
// (up to 4 bytes per code point) without truncating names.
#define DK_APP_DEVICE_NAME_CHARS 32
#define DK_APP_DEVICE_NAME_BYTES 129
#define DK_APP_HOST_NAME_CHARS   24
#define DK_APP_HOST_NAME_BYTES   97
#define DK_APP_CHANNEL_NAME_CHARS 24
#define DK_APP_CHANNEL_NAME_BYTES 97
#define DK_APP_ADMIN_PWD_CHARS   32
#define DK_APP_PRESET_CHARS      23

inline size_t appUtf8Len(const char *s) {
  if (!s) return 0;
  size_t n = 0;
  for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
    if ((*p & 0xC0) != 0x80) n++;  // count code points, not continuation bytes
  }
  return n;
}

inline const char *appChipSlug() {
#if defined(CONFIG_IDF_TARGET_ESP32)
  return "esp32";
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  return "esp32c3";
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  return "esp32s3";
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  return "esp32c6";
#else
  return "esp32";
#endif
}

// Chip-aware GPIO capabilities (ESP32 GPIO 34..39 are input-only).
inline bool appIsValidInputPin(int pin) {
  return pin >= 0 && GPIO_IS_VALID_GPIO(pin);
}

inline bool appIsValidOutputPin(int pin) {
  return pin >= 0 && GPIO_IS_VALID_GPIO(pin) && GPIO_IS_VALID_OUTPUT_GPIO(pin);
}

inline const char *appChipName() {
#if defined(CONFIG_IDF_TARGET_ESP32)
  return "ESP32";
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  return "ESP32-C3";
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  return "ESP32-S3";
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  return "ESP32-C6";
#else
  return CONFIG_IDF_TARGET;
#endif
}

inline const char *appChipModelName() {
#if defined(CONFIG_IDF_TARGET_ESP32)
  return "DomusKit-ESP32";
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
  return "DomusKit-ESP32-C3";
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
  return "DomusKit-ESP32-S3";
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
  return "DomusKit-ESP32-C6";
#else
  return "DomusKit-ESP32";
#endif
}

////////////////////////////////////////////////////////////////////////
// Small bounds-safe JSON cursor shared with the Web API handlers

struct AppJsonCursor {
  const char *p;

  explicit AppJsonCursor(const char *s) : p(s ? s : "") {}

  void ws() {
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
  }

  bool peek(char ch) {
    ws();
    return *p == ch;
  }

  bool next() {
    ws();
    if (!*p) return false;
    p++;
    return true;
  }

  bool consume(char ch) {
    ws();
    if (*p == ch) {
      p++;
      return true;
    }
    return false;
  }

  static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  }

  bool parseString(char *out, size_t cap, bool *overflow = NULL) {
    ws();
    if (*p != '"') return false;
    p++;
    size_t n = 0;
    if (overflow) *overflow = false;

    auto emit = [&](char ch) {
      if (!out || cap == 0) return;
      if (n + 1 < cap) {
        out[n++] = ch;
      } else if (overflow) {
        *overflow = true;
      }
    };

    while (*p && *p != '"') {
      unsigned char c = (unsigned char)*p++;
      if (c == '\\') {
        if (!*p) return false;
        char esc = *p++;
        switch (esc) {
          case '"':  emit('"');  break;
          case '\\': emit('\\'); break;
          case '/':  emit('/');  break;
          case 'b':  emit('\b'); break;
          case 'f':  emit('\f'); break;
          case 'n':  emit('\n'); break;
          case 'r':  emit('\r'); break;
          case 't':  emit('\t'); break;
          case 'u': {
            uint32_t cp = 0;
            for (int i = 0; i < 4; i++) {
              if (!*p) return false;
              int h = hexVal(*p++);
              if (h < 0) return false;
              cp = (cp << 4) | (uint32_t)h;
            }
            // Handle UTF-16 surrogate pair if present.
            if (cp >= 0xD800 && cp <= 0xDBFF && p[0] == '\\' && p[1] == 'u') {
              const char *save = p;
              p += 2;
              uint32_t lo = 0;
              bool ok = true;
              for (int i = 0; i < 4; i++) {
                int h = hexVal(*p);
                if (h < 0) { ok = false; break; }
                p++;
                lo = (lo << 4) | (uint32_t)h;
              }
              if (ok && lo >= 0xDC00 && lo <= 0xDFFF) {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
              } else {
                p = save;
              }
            }
            // UTF-8 encode code point.
            if (cp == 0) {
              emit((char)0);
            } else if (cp < 0x80) {
              emit((char)cp);
            } else if (cp < 0x800) {
              emit((char)(0xC0 | (cp >> 6)));
              emit((char)(0x80 | (cp & 0x3F)));
            } else if (cp < 0x10000) {
              emit((char)(0xE0 | (cp >> 12)));
              emit((char)(0x80 | ((cp >> 6) & 0x3F)));
              emit((char)(0x80 | (cp & 0x3F)));
            } else {
              emit((char)(0xF0 | (cp >> 18)));
              emit((char)(0x80 | ((cp >> 12) & 0x3F)));
              emit((char)(0x80 | ((cp >> 6) & 0x3F)));
              emit((char)(0x80 | (cp & 0x3F)));
            }
            break;
          }
          default:
            return false;
        }
      } else if (c < 0x20) {
        return false;
      } else {
        emit((char)c);
      }
    }
    if (*p != '"') return false;
    p++;
    if (out && cap > 0) out[n] = '\0';
    return true;
  }

  bool parseLong(long &out) {
    ws();
    const char *start = p;
    if (*p == '-') p++;
    if (!isdigit((unsigned char)*p)) {
      p = start;
      return false;
    }
    long sign = 1;
    if (*start == '-') sign = -1;
    long value = 0;
    while (isdigit((unsigned char)*p)) {
      int d = *p - '0';
      if (value > (2147483647L - d) / 10) return false;
      value = value * 10 + d;
      p++;
    }
    if (*p == '.' || *p == 'e' || *p == 'E') return false;
    out = sign * value;
    return true;
  }

  bool parseBool(bool &out) {
    ws();
    if (!strncmp(p, "true", 4)) {
      p += 4;
      out = true;
      return true;
    }
    if (!strncmp(p, "false", 5)) {
      p += 5;
      out = false;
      return true;
    }
    long v;
    if (parseLong(v) && (v == 0 || v == 1)) {
      out = (v != 0);
      return true;
    }
    return false;
  }

  bool skipValue() {
    ws();
    if (*p == '"') {
      bool overflow = false;
      return parseString(NULL, 0, &overflow);
    }
    if (*p == '{' || *p == '[') {
      char open = *p++;
      char close = (open == '{') ? '}' : ']';
      ws();
      if (*p == close) {
        p++;
        return true;
      }
      for (;;) {
        if (open == '{') {
          if (!parseString(NULL, 0)) return false;
          if (!consume(':')) return false;
        }
        if (!skipValue()) return false;
        ws();
        if (*p == ',') {
          p++;
          continue;
        }
        if (*p == close) {
          p++;
          return true;
        }
        return false;
      }
    }
    if (!strncmp(p, "true", 4)) { p += 4; return true; }
    if (!strncmp(p, "false", 5)) { p += 5; return true; }
    if (!strncmp(p, "null", 4)) { p += 4; return true; }
    const char *start = p;
    if (*p == '-') p++;
    while (isdigit((unsigned char)*p)) p++;
    if (*p == '.') {
      p++;
      while (isdigit((unsigned char)*p)) p++;
    }
    if (*p == 'e' || *p == 'E') {
      p++;
      if (*p == '+' || *p == '-') p++;
      while (isdigit((unsigned char)*p)) p++;
    }
    return p != start;
  }
};

struct ChannelConfig {
  bool enabled;
  char name[DK_APP_CHANNEL_NAME_BYTES];
  uint8_t type;            // 0=switch,1=outlet,2=light,3=dimmer,4=pixel,5=fan,6=curtain,7=garage,8=contact,9=motion,10=temp/humidity
  int8_t relayPin;         // relay/output pin (or sensor input pin for types 8/9 and 1-wire types 10 sub 0..2)
  bool activeLow;
  uint8_t powerOnState;    // 0=always off, 1=always on, 2=restore NVS
  int8_t buttonPin;        // optional wall button (types 0..7 only)
  uint8_t buttonMode;      // 0=momentary SpanButton, 1=rocker SpanToggle
  uint8_t subType;         // type 5: 0=PWM fan,1=on/off fan; type 10: 0=DHT22,1=DHT11,2=DS18B20,3=SHT3x,4=AHT20
  int8_t auxPin;           // type 6: Close relay; type 7: optional Closed reed switch input
  uint16_t travelSec;      // type 6/7 travel duration in seconds (3..300)
  uint16_t pulseMs;        // type 7 pulse trigger duration in ms (100..2000)
  uint16_t pixelCount;     // type 4 pixel count (1..300)
  char pixelType[9];       // type 4 pixel order: GRB, RGB, GRBW, RGBW, GRBCW, GRBCWX

  void reset() {
    enabled = false;
    name[0] = '\0';
    type = 0;
    relayPin = -1;
    activeLow = false;
    powerOnState = 2;
    buttonPin = -1;
    buttonMode = 0;
    subType = 0;
    auxPin = -1;
    travelSec = 15;
    pulseMs = 500;
    pixelCount = 30;
    strcpy(pixelType, "GRB");
  }
};

struct AppConfig {
  char deviceName[DK_APP_DEVICE_NAME_BYTES];
  char hostName[DK_APP_HOST_NAME_BYTES];
  char presetId[DK_APP_PRESET_CHARS + 1];
  int8_t statusLedPin;
  bool statusLedActiveLow;
  int8_t controlBtnPin;
  int8_t i2cSdaPin;
  int8_t i2cSclPin;
  uint16_t autoRecoverMin;
  char adminPassword[33];
  uint8_t numChannels;
  ChannelConfig channels[DK_APP_MAX_CHANNELS];

  AppConfig() { setDefaults(); }

  ////////////////////////////////////////////////////////////////////////
  // Chip-specific built-in defaults (working 1-channel switch at first boot)

  void setDefaults() {
    memset(this, 0, sizeof(*this));
    strcpy(deviceName, "DomusKit Smart Device");
    strcpy(hostName, "domuskit");
    strcpy(adminPassword, "domuskit-ota");
    statusLedActiveLow = false;
    statusLedPin = -1;
    controlBtnPin = -1;
    i2cSdaPin = -1;
    i2cSclPin = -1;
    autoRecoverMin = 30;
    numChannels = 1;

    for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) {
      channels[i].reset();
    }

    channels[0].enabled = true;
    channels[0].type = 0;
    channels[0].powerOnState = 2;
    channels[0].buttonMode = 0;
    strcpy(channels[0].name, "Switch 1");

#if defined(CONFIG_IDF_TARGET_ESP32)
    strcpy(presetId, "esp32_devkit");
    channels[0].relayPin = 26;
    channels[0].buttonPin = 27;
    statusLedPin = 2;
    statusLedActiveLow = false;
    controlBtnPin = 0;
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
    strcpy(presetId, "esp32c3_supermini");
    channels[0].relayPin = 4;
    channels[0].buttonPin = 5;
    statusLedPin = 8;
    statusLedActiveLow = true;
    controlBtnPin = 9;
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
    strcpy(presetId, "custom");
    channels[0].relayPin = 4;
    channels[0].buttonPin = -1;
    statusLedPin = -1;
    statusLedActiveLow = false;
    controlBtnPin = 0;
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
    strcpy(presetId, "custom");
    channels[0].relayPin = 4;
    channels[0].buttonPin = -1;
    statusLedPin = -1;
    statusLedActiveLow = false;
    controlBtnPin = 9;
#else
    strcpy(presetId, "custom");
    channels[0].relayPin = 4;
    channels[0].buttonPin = -1;
    statusLedPin = -1;
    statusLedActiveLow = false;
    controlBtnPin = 0;
#endif
  }

  ////////////////////////////////////////////////////////////////////////
  // Compact JSON serializer (< 2 KB, zero external dependencies)

  struct JsonWriter {
    char *buf;
    size_t cap;
    size_t pos;
    bool ok;

    JsonWriter(char *b, size_t c) : buf(b), cap(c), pos(0), ok(true) {}

    void put(char ch) {
      if (pos + 1 < cap) {
        buf[pos++] = ch;
      } else {
        ok = false;
      }
    }

    void raw(const char *s) {
      while (s && *s) {
        put(*s++);
      }
    }

    void escaped(const char *s) {
      static const char hex[] = "0123456789ABCDEF";
      if (!s) s = "";
      put('"');
      for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        unsigned char c = *p;
        switch (c) {
          case '"':  raw("\\\""); break;
          case '\\': raw("\\\\"); break;
          case '\b': raw("\\b");  break;
          case '\f': raw("\\f");  break;
          case '\n': raw("\\n");  break;
          case '\r': raw("\\r");  break;
          case '\t': raw("\\t");  break;
          default:
            if (c < 0x20) {
              raw("\\u00");
              put(hex[(c >> 4) & 0x0F]);
              put(hex[c & 0x0F]);
            } else {
              put((char)c);
            }
            break;
        }
      }
      put('"');
    }

    void num(long v) {
      char tmp[24];
      snprintf(tmp, sizeof(tmp), "%ld", v);
      raw(tmp);
    }

    void boolean(bool v) {
      raw(v ? "true" : "false");
    }

    void finish() {
      if (cap > 0) {
        if (pos < cap) {
          buf[pos] = '\0';
        } else {
          ok = false;
        }
      } else {
        ok = false;
      }
    }
  };

  size_t toJson(char *out, size_t outCap, bool includePassword = true) const {
    if (!out || outCap == 0) return 0;
    JsonWriter w(out, outCap);
    w.raw("{\"v\":1,\"deviceName\":");
    w.escaped(deviceName);
    w.raw(",\"hostName\":");
    w.escaped(hostName);
    w.raw(",\"presetId\":");
    w.escaped(presetId);
    w.raw(",\"statusLedPin\":");
    w.num(statusLedPin);
    w.raw(",\"statusLedActiveLow\":");
    w.boolean(statusLedActiveLow);
    w.raw(",\"controlBtnPin\":");
    w.num(controlBtnPin);
    w.raw(",\"sda\":");
    w.num(i2cSdaPin);
    w.raw(",\"scl\":");
    w.num(i2cSclPin);
    w.raw(",\"recoverMin\":");
    w.num(autoRecoverMin);
    if (includePassword) {
      w.raw(",\"adminPassword\":");
      w.escaped(adminPassword);
    }
    w.raw(",\"numChannels\":");
    w.num(numChannels);
    w.raw(",\"channels\":[");

    int count = numChannels;
    if (count < 1) count = 1;
    if (count > DK_APP_MAX_CHANNELS) count = DK_APP_MAX_CHANNELS;
    for (int i = 0; i < count; i++) {
      const ChannelConfig &c = channels[i];
      if (i > 0) w.put(',');
      w.raw("{\"enabled\":");
      w.boolean(c.enabled);
      w.raw(",\"name\":");
      w.escaped(c.name);
      w.raw(",\"type\":");
      w.num(c.type);
      w.raw(",\"relayPin\":");
      w.num(c.relayPin);
      w.raw(",\"activeLow\":");
      w.boolean(c.activeLow);
      w.raw(",\"powerOnState\":");
      w.num(c.powerOnState);
      w.raw(",\"buttonPin\":");
      w.num(c.buttonPin);
      w.raw(",\"buttonMode\":");
      w.num(c.buttonMode);
      w.raw(",\"sub\":");
      w.num(c.subType);
      w.raw(",\"aux\":");
      w.num(c.auxPin);
      w.raw(",\"trv\":");
      w.num(c.travelSec);
      w.raw(",\"pls\":");
      w.num(c.pulseMs);
      w.raw(",\"pxn\":");
      w.num(c.pixelCount);
      w.raw(",\"pxt\":");
      w.escaped(c.pixelType);
      w.put('}');
    }
    w.raw("]}");
    w.finish();
    return w.ok ? w.pos : 0;
  }

  ////////////////////////////////////////////////////////////////////////
  // Persistent NVS storage ("dk_app" namespace)

  bool load() {
    AppConfig defaults;  // chip defaults
    *this = defaults;

    nvs_handle_t h;
    if (nvs_open(DK_APP_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
      return false;
    }
    size_t len = 0;
    esp_err_t err = nvs_get_str(h, DK_APP_NVS_KEY, NULL, &len);
    if (err != ESP_OK || len == 0 || len > DK_APP_JSON_MAX) {
      nvs_close(h);
      return false;
    }
    char buf[DK_APP_JSON_MAX + 1];
    size_t cap = sizeof(buf);
    err = nvs_get_str(h, DK_APP_NVS_KEY, buf, &cap);
    nvs_close(h);
    if (err != ESP_OK) {
      return false;
    }

    AppConfig tmp;
    tmp.setDefaults();
    char parseErr[160];
    bool pwdUpdated = false;
    if (!tmp.fromJson(buf, &pwdUpdated, parseErr, sizeof(parseErr))) {
      return false;
    }
    char validErr[512];
    if (!tmp.validate(validErr, sizeof(validErr))) {
      return false;
    }
    *this = tmp;
    return true;
  }

  bool save() const {
    char buf[DK_APP_JSON_MAX];
    size_t len = toJson(buf, sizeof(buf), true);
    if (len == 0 || len >= sizeof(buf)) {
      return false;
    }
    nvs_handle_t h;
    if (nvs_open(DK_APP_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
      return false;
    }
    esp_err_t err = nvs_set_str(h, DK_APP_NVS_KEY, buf);
    if (err == ESP_OK) {
      err = nvs_commit(h);
    }
    nvs_close(h);
    return err == ESP_OK;
  }

  bool erase() {
    nvs_handle_t h;
    if (nvs_open(DK_APP_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
      return false;
    }
    esp_err_t err = nvs_erase_all(h);
    if (err == ESP_OK) {
      err = nvs_commit(h);
    }
    nvs_close(h);
    return err == ESP_OK;
  }

  bool loadDirty() const {
    nvs_handle_t h;
    if (nvs_open(DK_APP_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
      return false;
    }
    uint8_t v = 0;
    esp_err_t err = nvs_get_u8(h, DK_APP_NVS_DIRTY_KEY, &v);
    nvs_close(h);
    return (err == ESP_OK && v != 0);
  }

  void setDirty(bool dirty = true) {
    nvs_handle_t h;
    if (nvs_open(DK_APP_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
      return;
    }
    nvs_set_u8(h, DK_APP_NVS_DIRTY_KEY, dirty ? 1 : 0);
    nvs_commit(h);
    nvs_close(h);
  }

  ////////////////////////////////////////////////////////////////////////
  // JSON overlay parser. Only keys present in the input are overwritten,
  // so POST /api/config can omit adminPassword to keep the existing value.

  bool fromJson(const char *json, bool *adminPwdUpdated = NULL, char *err = NULL, size_t errCap = 0) {
    const char *K_INVALID = "รูปแบบ JSON ไม่ถูกต้อง / Invalid JSON format";
    const char *K_TOOLONG = "ค่าข้อความยาวเกินกำหนด / String value is too long";
    const char *K_RANGE = "ค่าตัวเลขอยู่นอกช่วง / Number is out of range";

    if (adminPwdUpdated) *adminPwdUpdated = false;
    if (!json) return appSetErr(err, errCap, K_INVALID);

    AppJsonCursor c(json);
    if (!c.consume('{')) return appSetErr(err, errCap, K_INVALID);

    bool seenChannels = false;
    bool seenNumChannels = false;
    int channelCount = 0;
    long numVal = 0;
    bool boolVal = false;
    char key[32];
    bool overflow = false;

    c.ws();
    if (c.peek('}')) {
      c.next();
      c.ws();
      if (*c.p != '\0') return appSetErr(err, errCap, K_INVALID);
      return true;
    }

    for (;;) {
      overflow = false;
      if (!c.parseString(key, sizeof(key), &overflow) || overflow) {
        return appSetErr(err, errCap, overflow ? K_TOOLONG : K_INVALID);
      }
      if (!c.consume(':')) return appSetErr(err, errCap, K_INVALID);

      if (!strcmp(key, "deviceName")) {
        overflow = false;
        if (!c.parseString(deviceName, sizeof(deviceName), &overflow)) return appSetErr(err, errCap, K_INVALID);
        if (overflow) return appSetErr(err, errCap, K_TOOLONG);
      } else if (!strcmp(key, "hostName")) {
        overflow = false;
        if (!c.parseString(hostName, sizeof(hostName), &overflow)) return appSetErr(err, errCap, K_INVALID);
        if (overflow) return appSetErr(err, errCap, K_TOOLONG);
      } else if (!strcmp(key, "presetId")) {
        overflow = false;
        if (!c.parseString(presetId, sizeof(presetId), &overflow)) return appSetErr(err, errCap, K_INVALID);
        if (overflow) return appSetErr(err, errCap, K_TOOLONG);
      } else if (!strcmp(key, "adminPassword")) {
        overflow = false;
        if (!c.parseString(adminPassword, sizeof(adminPassword), &overflow)) return appSetErr(err, errCap, K_INVALID);
        if (overflow) return appSetErr(err, errCap, K_TOOLONG);
        if (adminPwdUpdated) *adminPwdUpdated = true;
      } else if (!strcmp(key, "statusLedPin") || !strcmp(key, "controlBtnPin") ||
                 !strcmp(key, "sda") || !strcmp(key, "scl")) {
        if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
        if (numVal < -1 || numVal > 127) return appSetErr(err, errCap, K_RANGE);
        if (!strcmp(key, "statusLedPin")) statusLedPin = (int8_t)numVal;
        else if (!strcmp(key, "controlBtnPin")) controlBtnPin = (int8_t)numVal;
        else if (!strcmp(key, "sda")) i2cSdaPin = (int8_t)numVal;
        else i2cSclPin = (int8_t)numVal;
      } else if (!strcmp(key, "recoverMin")) {
        if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
        if (numVal < 0 || numVal > 1440) return appSetErr(err, errCap, K_RANGE);
        autoRecoverMin = (uint16_t)numVal;
      } else if (!strcmp(key, "statusLedActiveLow")) {
        if (!c.parseBool(boolVal)) return appSetErr(err, errCap, K_INVALID);
        statusLedActiveLow = boolVal;
      } else if (!strcmp(key, "numChannels")) {
        if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
        if (numVal < 1 || numVal > DK_APP_MAX_CHANNELS) return appSetErr(err, errCap, K_RANGE);
        numChannels = (uint8_t)numVal;
        seenNumChannels = true;
      } else if (!strcmp(key, "channels")) {
        if (!c.consume('[')) return appSetErr(err, errCap, K_INVALID);
        for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) channels[i].reset();
        channelCount = 0;
        c.ws();
        if (!c.peek(']')) {
          for (;;) {
            if (channelCount >= DK_APP_MAX_CHANNELS) return appSetErr(err, errCap, K_RANGE);
            ChannelConfig ch;
            ch.reset();
            // parse one channel object
            if (!c.consume('{')) return appSetErr(err, errCap, K_INVALID);
            c.ws();
            if (!c.peek('}')) {
              for (;;) {
                char ck[24];
                overflow = false;
                if (!c.parseString(ck, sizeof(ck), &overflow) || overflow) {
                  return appSetErr(err, errCap, overflow ? K_TOOLONG : K_INVALID);
                }
                if (!c.consume(':')) return appSetErr(err, errCap, K_INVALID);

                if (!strcmp(ck, "enabled")) {
                  if (!c.parseBool(boolVal)) return appSetErr(err, errCap, K_INVALID);
                  ch.enabled = boolVal;
                } else if (!strcmp(ck, "name")) {
                  overflow = false;
                  if (!c.parseString(ch.name, sizeof(ch.name), &overflow)) return appSetErr(err, errCap, K_INVALID);
                  if (overflow) return appSetErr(err, errCap, K_TOOLONG);
                } else if (!strcmp(ck, "type")) {
                  c.ws();
                  if (c.peek('"')) {
                    char t[12];
                    overflow = false;
                    if (!c.parseString(t, sizeof(t), &overflow)) return appSetErr(err, errCap, K_INVALID);
                    if (overflow) return appSetErr(err, errCap, K_TOOLONG);
                    if (!strcasecmp(t, "switch")) ch.type = 0;
                    else if (!strcasecmp(t, "outlet")) ch.type = 1;
                    else if (!strcasecmp(t, "light") || !strcasecmp(t, "lightbulb")) ch.type = 2;
                    else if (!strcasecmp(t, "dimmer") || !strcasecmp(t, "pwm")) ch.type = 3;
                    else if (!strcasecmp(t, "pixel") || !strcasecmp(t, "ledstrip")) ch.type = 4;
                    else if (!strcasecmp(t, "fan")) ch.type = 5;
                    else if (!strcasecmp(t, "curtain") || !strcasecmp(t, "cover")) ch.type = 6;
                    else if (!strcasecmp(t, "garage") || !strcasecmp(t, "gate")) ch.type = 7;
                    else if (!strcasecmp(t, "contact")) ch.type = 8;
                    else if (!strcasecmp(t, "motion") || !strcasecmp(t, "presence")) ch.type = 9;
                    else if (!strcasecmp(t, "temp") || !strcasecmp(t, "climate")) ch.type = 10;
                    else return appSetErr(err, errCap, K_RANGE);
                  } else {
                    if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                    if (numVal < 0 || numVal > 10) return appSetErr(err, errCap, K_RANGE);
                    ch.type = (uint8_t)numVal;
                  }
                } else if (!strcmp(ck, "activeLow")) {
                  if (!c.parseBool(boolVal)) return appSetErr(err, errCap, K_INVALID);
                  ch.activeLow = boolVal;
                } else if (!strcmp(ck, "powerOnState")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < 0 || numVal > 2) return appSetErr(err, errCap, K_RANGE);
                  ch.powerOnState = (uint8_t)numVal;
                } else if (!strcmp(ck, "buttonMode")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < 0 || numVal > 1) return appSetErr(err, errCap, K_RANGE);
                  ch.buttonMode = (uint8_t)numVal;
                } else if (!strcmp(ck, "relayPin") || !strcmp(ck, "buttonPin")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < -1 || numVal > 127) return appSetErr(err, errCap, K_RANGE);
                  if (!strcmp(ck, "relayPin")) ch.relayPin = (int8_t)numVal;
                  else ch.buttonPin = (int8_t)numVal;
                } else if (!strcmp(ck, "sub")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < 0 || numVal > 255) return appSetErr(err, errCap, K_RANGE);
                  ch.subType = (uint8_t)numVal;
                } else if (!strcmp(ck, "aux")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < -1 || numVal > 127) return appSetErr(err, errCap, K_RANGE);
                  ch.auxPin = (int8_t)numVal;
                } else if (!strcmp(ck, "trv")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < 0 || numVal > 65535) return appSetErr(err, errCap, K_RANGE);
                  ch.travelSec = (uint16_t)numVal;
                } else if (!strcmp(ck, "pls")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < 0 || numVal > 65535) return appSetErr(err, errCap, K_RANGE);
                  ch.pulseMs = (uint16_t)numVal;
                } else if (!strcmp(ck, "pxn")) {
                  if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
                  if (numVal < 0 || numVal > 65535) return appSetErr(err, errCap, K_RANGE);
                  ch.pixelCount = (uint16_t)numVal;
                } else if (!strcmp(ck, "pxt")) {
                  overflow = false;
                  if (!c.parseString(ch.pixelType, sizeof(ch.pixelType), &overflow)) return appSetErr(err, errCap, K_INVALID);
                  if (overflow) return appSetErr(err, errCap, K_TOOLONG);
                } else {
                  if (!c.skipValue()) return appSetErr(err, errCap, K_INVALID);
                }

                c.ws();
                if (c.peek(',')) { c.next(); continue; }
                if (c.peek('}')) { c.next(); break; }
                return appSetErr(err, errCap, K_INVALID);
              }
            } else {
              c.next();  // consume '}'
            }

            channels[channelCount++] = ch;
            c.ws();
            if (c.peek(',')) { c.next(); continue; }
            if (c.peek(']')) { c.next(); break; }
            return appSetErr(err, errCap, K_INVALID);
          }
        } else {
          c.next();  // consume ']'
        }
        seenChannels = true;
      } else {
        if (!c.skipValue()) return appSetErr(err, errCap, K_INVALID);
      }

      c.ws();
      if (c.peek(',')) { c.next(); continue; }
      if (c.peek('}')) { c.next(); break; }
      return appSetErr(err, errCap, K_INVALID);
    }

    if (seenChannels) {
      if (channelCount < 1 || channelCount > DK_APP_MAX_CHANNELS) return appSetErr(err, errCap, K_RANGE);
      if (seenNumChannels) {
        if ((int)numChannels != channelCount) return appSetErr(err, errCap, K_RANGE);
      } else {
        numChannels = (uint8_t)channelCount;
      }
    }

    c.ws();
    if (*c.p != '\0') return appSetErr(err, errCap, K_INVALID);
    return true;
  }

  ////////////////////////////////////////////////////////////////////////
  // Chip-specific GPIO safety + whole-config validation

  static bool pinAllowed(int pin, bool output, char *reason, size_t reasonCap) {
    auto setReason = [&](const char *r) -> bool {
      if (reason && reasonCap) snprintf(reason, reasonCap, "%s", r);
      return false;
    };

    if (pin < 0) return setReason("GPIO number is negative");
    if (!appIsValidInputPin(pin)) return setReason("GPIO does not exist on this chip");

#if defined(CONFIG_IDF_TARGET_ESP32)
    if (pin >= 6 && pin <= 11) return setReason("SPI flash pin");
    if (pin == 1 || pin == 3) return setReason("UART0 pin reserved for serial");
#elif defined(CONFIG_IDF_TARGET_ESP32C3)
    if (pin >= 11 && pin <= 17) return setReason("SPI flash pin");
    if (pin == 18 || pin == 19) return setReason("USB Serial/JTAG pin reserved");
#elif defined(CONFIG_IDF_TARGET_ESP32S3)
    if (pin >= 26 && pin <= 32) return setReason("SPI flash/PSRAM pin");
#elif defined(CONFIG_IDF_TARGET_ESP32C6)
    if (pin >= 24 && pin <= 27) return setReason("SPI flash pin");
#endif

    if (output && !appIsValidOutputPin(pin)) {
      return setReason("input-only pin cannot be used as output");
    }
    return true;
  }

  bool validate(char *err = NULL, size_t errCap = 0) const {
    if (err && errCap) err[0] = '\0';

    size_t deviceNameLen = appUtf8Len(deviceName);
    if (deviceNameLen < 1 || deviceNameLen > DK_APP_DEVICE_NAME_CHARS) {
      return appSetErr(err, errCap, "ชื่ออุปกรณ์ต้องมี 1-32 ตัวอักษร / Device name must be 1-32 characters");
    }
    size_t hostNameLen = appUtf8Len(hostName);
    if (hostNameLen < 1 || hostNameLen > DK_APP_HOST_NAME_CHARS) {
      return appSetErr(err, errCap, "ชื่อโฮสต์ต้องมี 1-24 ตัวอักษร / Hostname must be 1-24 characters");
    }
    if (appUtf8Len(presetId) > DK_APP_PRESET_CHARS) {
      return appSetErr(err, errCap, "Preset ID ยาวเกินไป / Preset ID is too long");
    }
    if (strlen(adminPassword) > DK_APP_ADMIN_PWD_CHARS) {
      return appSetErr(err, errCap, "รหัสผ่านผู้ดูแลต้องไม่เกิน 32 ตัวอักษร / Admin password must be at most 32 characters");
    }
    if (numChannels < 1 || numChannels > DK_APP_MAX_CHANNELS) {
      return appSetErr(err, errCap, "จำนวนช่องต้องอยู่ระหว่าง 1-4 / Number of channels must be between 1 and 4");
    }
    if (autoRecoverMin > 1440) {
      return appSetErr(err, errCap, "เวลากู้คืนอัตโนมัติต้องอยู่ระหว่าง 0-1440 นาที / Auto-recover minutes must be 0-1440");
    }

    auto validPixelType = [](const char *p) -> bool {
      static const char *const allowed[] = {"GRB", "RGB", "GRBW", "RGBW", "GRBCW", "GRBCWX"};
      if (!p) return false;
      size_t n = 0;
      while (n < 9 && p[n] != '\0') n++;
      if (n >= 9) return false;
      for (size_t i = 0; i < sizeof(allowed) / sizeof(allowed[0]); i++) {
        if (strlen(allowed[i]) == n && !strncmp(p, allowed[i], n)) return true;
      }
      return false;
    };

    bool needI2c = false;
    bool seenSht3x = false;
    bool seenAht20 = false;
    int enabledCount = 0;

    // PASS 1: validate channel values, subtypes and I2C sensor exclusivity.
    for (int i = 0; i < numChannels; i++) {
      const ChannelConfig &c = channels[i];
      if (!c.enabled) continue;
      enabledCount++;

      size_t chNameLen = appUtf8Len(c.name);
      if (chNameLen < 1 || chNameLen > DK_APP_CHANNEL_NAME_CHARS) {
        return appSetErr(err, errCap, "ชื่อช่องที่ %d ต้องมี 1-24 ตัวอักษร / Channel %d name must be 1-24 characters", i + 1, i + 1);
      }
      if (c.type > 10) {
        return appSetErr(err, errCap, "ประเภทช่องที่ %d ไม่ถูกต้อง / Channel %d type is invalid", i + 1, i + 1);
      }
      if (c.powerOnState > 2) {
        return appSetErr(err, errCap, "สถานะเริ่มต้นช่องที่ %d ไม่ถูกต้อง / Channel %d power-on state is invalid", i + 1, i + 1);
      }
      if (c.buttonMode > 1) {
        return appSetErr(err, errCap, "โหมดปุ่มช่องที่ %d ไม่ถูกต้อง / Channel %d button mode is invalid", i + 1, i + 1);
      }
      bool subTypeOk;
      if (c.type == 10) {
        subTypeOk = (c.subType <= 4);
      } else if (c.type == 5) {
        subTypeOk = (c.subType <= 1);
      } else {
        subTypeOk = (c.subType == 0);
      }
      if (!subTypeOk) {
        return appSetErr(err, errCap, "ประเภทย่อยช่องที่ %d ไม่ถูกต้อง / Channel %d subtype is invalid", i + 1, i + 1);
      }
      if (c.pixelCount < 1 || c.pixelCount > 300) {
        return appSetErr(err, errCap, "จำนวนพิกเซลช่องที่ %d ต้องอยู่ระหว่าง 1-300 / Channel %d pixel count must be 1-300", i + 1, i + 1);
      }
      if (!validPixelType(c.pixelType)) {
        return appSetErr(err, errCap, "ชนิดพิกเซลช่องที่ %d ไม่ถูกต้อง / Channel %d pixel type is invalid", i + 1, i + 1);
      }
      if (c.travelSec < 3 || c.travelSec > 300) {
        return appSetErr(err, errCap, "เวลาการเคลื่อนที่ช่องที่ %d ต้องอยู่ระหว่าง 3-300 วินาที / Channel %d travel seconds must be 3-300", i + 1, i + 1);
      }
      if (c.pulseMs < 100 || c.pulseMs > 2000) {
        return appSetErr(err, errCap, "เวลาพัลส์ช่องที่ %d ต้องอยู่ระหว่าง 100-2000 มิลลิวินาที / Channel %d pulse ms must be 100-2000", i + 1, i + 1);
      }

      if (c.type == 10 && (c.subType == 3 || c.subType == 4)) {
        needI2c = true;
        if (c.subType == 3) {
          if (seenSht3x) {
            return appSetErr(err, errCap, "มีเซนเซอร์ SHT3x ซ้ำกันที่ที่อยู่ I2C 0x44 / Duplicate SHT3x sensor at I2C address 0x44");
          }
          seenSht3x = true;
        } else {
          if (seenAht20) {
            return appSetErr(err, errCap, "มีเซนเซอร์ AHT20 ซ้ำกันที่ที่อยู่ I2C 0x38 / Duplicate AHT20 sensor at I2C address 0x38");
          }
          seenAht20 = true;
        }
      }
    }

    if (enabledCount < 1) {
      return appSetErr(err, errCap, "ต้องเปิดใช้งานอย่างน้อย 1 ช่อง / At least one channel must be enabled");
    }

    // PASS 2: validate GPIO capabilities and ensure no pin is claimed twice.
    struct UsedPin {
      int pin;
      char role[64];
    };
    UsedPin used[20];
    int usedCount = 0;

    auto claimPin = [&](int pin, const char *role) -> bool {
      if (pin < 0) return true;
      for (int i = 0; i < usedCount; i++) {
        if (used[i].pin == pin) {
          return appSetErr(err, errCap, "GPIO %d ถูกใช้ซ้ำสำหรับ %s และ %s / GPIO %d is assigned to both %s and %s",
                      pin, used[i].role, role, pin, used[i].role, role);
        }
      }
      if (usedCount < 20) {
        used[usedCount].pin = pin;
        snprintf(used[usedCount].role, sizeof(used[usedCount].role), "%s", role);
        usedCount++;
      }
      return true;
    };

    char reason[64];
    if (statusLedPin < -1) {
      return appSetErr(err, errCap, "ขา Status LED ต้องเป็น -1 หรือ GPIO ที่ถูกต้อง / Status LED pin must be -1 or a valid GPIO");
    }
    if (statusLedPin >= 0) {
      if (!pinAllowed(statusLedPin, true, reason, sizeof(reason))) {
        return appSetErr(err, errCap, "ขา Status LED GPIO %d ใช้ไม่ได้: %s / Status LED GPIO %d is not allowed: %s",
                    statusLedPin, reason, statusLedPin, reason);
      }
      if (!claimPin(statusLedPin, "สถานะ LED / Status LED")) return false;
    }

    if (controlBtnPin < -1) {
      return appSetErr(err, errCap, "ขาปุ่มควบคุมต้องเป็น -1 หรือ GPIO ที่ถูกต้อง / Control button pin must be -1 or a valid GPIO");
    }
    if (controlBtnPin >= 0) {
      if (!pinAllowed(controlBtnPin, false, reason, sizeof(reason))) {
        return appSetErr(err, errCap, "ขาปุ่มควบคุม GPIO %d ใช้ไม่ได้: %s / Control button GPIO %d is not allowed: %s",
                    controlBtnPin, reason, controlBtnPin, reason);
      }
      if (!claimPin(controlBtnPin, "ปุ่มควบคุม / Control Button")) return false;
    }

    if (i2cSdaPin < -1 || i2cSclPin < -1) {
      return appSetErr(err, errCap, "ขา I2C ต้องเป็น -1 หรือ GPIO ที่ถูกต้อง / I2C pins must be -1 or valid GPIOs");
    }
    if (needI2c && (i2cSdaPin < 0 || i2cSclPin < 0)) {
      return appSetErr(err, errCap, "เซนเซอร์ SHT3x/AHT20 ต้องกำหนดขา I2C SDA และ SCL / SHT3x/AHT20 sensors require both I2C SDA and SCL pins");
    }
    if (i2cSdaPin >= 0) {
      if (!pinAllowed(i2cSdaPin, true, reason, sizeof(reason))) {
        return appSetErr(err, errCap, "ขา I2C SDA (GPIO %d) ใช้ไม่ได้: %s / I2C SDA GPIO %d is not allowed: %s",
                    i2cSdaPin, reason, i2cSdaPin, reason);
      }
      if (!claimPin(i2cSdaPin, "I2C SDA")) return false;
    }
    if (i2cSclPin >= 0) {
      if (!pinAllowed(i2cSclPin, true, reason, sizeof(reason))) {
        return appSetErr(err, errCap, "ขา I2C SCL (GPIO %d) ใช้ไม่ได้: %s / I2C SCL GPIO %d is not allowed: %s",
                    i2cSclPin, reason, i2cSclPin, reason);
      }
      if (!claimPin(i2cSclPin, "I2C SCL")) return false;
    }

    for (int i = 0; i < numChannels; i++) {
      const ChannelConfig &c = channels[i];
      if (!c.enabled) continue;
      char role[64];

      bool isI2cSensor = (c.type == 10 && (c.subType == 3 || c.subType == 4));
      bool isInputSensor = (c.type == 8 || c.type == 9);

      if (!isI2cSensor) {
        if (isInputSensor) {
          if (c.relayPin < 0) {
            return appSetErr(err, errCap, "ช่องเซนเซอร์ที่ %d ต้องกำหนดขาอินพุต / Channel %d sensor requires an input GPIO", i + 1, i + 1);
          }
          if (!pinAllowed(c.relayPin, false, reason, sizeof(reason))) {
            return appSetErr(err, errCap, "ขาอินพุตของช่องที่ %d (GPIO %d) ใช้ไม่ได้: %s / Channel %d sensor input GPIO %d is not allowed: %s",
                        i + 1, c.relayPin, reason, i + 1, c.relayPin, reason);
          }
          snprintf(role, sizeof(role), "อินพุตเซนเซอร์ช่อง %d / Sensor input ch %d", i + 1, i + 1);
          if (!claimPin(c.relayPin, role)) return false;
        } else {
          if (c.relayPin < 0) {
            return appSetErr(err, errCap, "ช่องที่ %d ต้องกำหนดขา Relay/Output / Channel %d requires a relay/output GPIO", i + 1, i + 1);
          }
          if (!pinAllowed(c.relayPin, true, reason, sizeof(reason))) {
            return appSetErr(err, errCap, "ขา Output ของช่องที่ %d (GPIO %d) ใช้ไม่ได้: %s / Channel %d output GPIO %d is not allowed: %s",
                        i + 1, c.relayPin, reason, i + 1, c.relayPin, reason);
          }
          snprintf(role, sizeof(role), "รีเลย์ช่อง %d / Relay ch %d", i + 1, i + 1);
          if (!claimPin(c.relayPin, role)) return false;
        }
      }

      if (c.type == 6) {
        if (c.auxPin < 0) {
          return appSetErr(err, errCap, "ช่องม่าน/ประตูที่ %d ต้องกำหนดขา Relay ปิด (auxPin) / Channel %d curtain requires a close relay (auxPin)", i + 1, i + 1);
        }
        if (!pinAllowed(c.auxPin, true, reason, sizeof(reason))) {
          return appSetErr(err, errCap, "ขา Relay ปิดของช่องที่ %d (GPIO %d) ใช้ไม่ได้: %s / Channel %d curtain close GPIO %d is not allowed: %s",
                      i + 1, c.auxPin, reason, i + 1, c.auxPin, reason);
        }
        snprintf(role, sizeof(role), "รีเลย์ปิดช่อง %d / Curtain close ch %d", i + 1, i + 1);
        if (!claimPin(c.auxPin, role)) return false;
      } else if (c.type == 7) {
        if (c.auxPin < -1) {
          return appSetErr(err, errCap, "ขา Reed สวิตช์ของช่องที่ %d ต้องเป็น -1 หรือ GPIO ที่ถูกต้อง / Channel %d reed switch pin must be -1 or a valid GPIO", i + 1, i + 1);
        }
        if (c.auxPin >= 0) {
          if (!pinAllowed(c.auxPin, false, reason, sizeof(reason))) {
            return appSetErr(err, errCap, "ขา Reed สวิตช์ของช่องที่ %d (GPIO %d) ใช้ไม่ได้: %s / Channel %d reed switch GPIO %d is not allowed: %s",
                        i + 1, c.auxPin, reason, i + 1, c.auxPin, reason);
          }
          snprintf(role, sizeof(role), "รีดสวิตช์ช่อง %d / Garage reed ch %d", i + 1, i + 1);
          if (!claimPin(c.auxPin, role)) return false;
        }
      }

      // Pure sensor channels (8..10) ignore/force buttonPin = -1.
      if (c.type <= 7) {
        if (c.buttonPin < -1) {
          return appSetErr(err, errCap, "ขาปุ่มผนังของช่องที่ %d ต้องเป็น -1 หรือ GPIO ที่ถูกต้อง / Channel %d button pin must be -1 or a valid GPIO", i + 1, i + 1);
        }
        if (c.buttonPin >= 0) {
          if (!pinAllowed(c.buttonPin, false, reason, sizeof(reason))) {
            return appSetErr(err, errCap, "ขาปุ่มผนังของช่องที่ %d (GPIO %d) ใช้ไม่ได้: %s / Channel %d button GPIO %d is not allowed: %s",
                        i + 1, c.buttonPin, reason, i + 1, c.buttonPin, reason);
          }
          snprintf(role, sizeof(role), "ปุ่มผนังช่อง %d / Button ch %d", i + 1, i + 1);
          if (!claimPin(c.buttonPin, role)) return false;
        }
      }
    }

    return true;
  }
};
