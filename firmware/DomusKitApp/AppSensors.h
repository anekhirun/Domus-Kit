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

// DomusKitApp - zero-dependency, non-blocking environmental sensor drivers.
// Supported: DHT22/DHT11, DS18B20 (1-Wire), SHT3x (I2C 0x44/0x45), AHT20 (I2C 0x38).
// Only built-in Arduino-ESP32 headers (<Arduino.h>, <Wire.h>) are used.
// Pure decoder/CRC helpers are available under DK_HOST_TEST for host tests.

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

////////////////////////////////////////////////////////////////////////
// Pure math / CRC / byte-conversion helpers (host-testable)

// Dallas/Maxim 1-Wire CRC-8: polynomial 0x31 reflected (0x8C), init 0x00.
inline uint8_t crc8Maxim(const uint8_t *data, size_t len) {
  uint8_t crc = 0x00;
  if (!data) return crc;
  for (size_t i = 0; i < len; i++) {
    uint8_t in = data[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      uint8_t mix = (uint8_t)((crc ^ in) & 0x01);
      crc >>= 1;
      if (mix) crc ^= 0x8C;
      in >>= 1;
    }
  }
  return crc;
}

// Sensirion CRC-8: polynomial 0x31, init 0xFF, MSB-first, no final XOR.
inline uint8_t crc8Sensirion(const uint8_t *data, size_t len) {
  uint8_t crc = 0xFF;
  if (!data) return crc;
  for (size_t i = 0; i < len; i++) {
    crc ^= data[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      if (crc & 0x80) {
        crc = (uint8_t)((crc << 1) ^ 0x31);
      } else {
        crc = (uint8_t)(crc << 1);
      }
    }
  }
  return crc;
}

// Decode 5 DHT bytes: [RH_hi, RH_lo, T_hi, T_lo, checksum].
// dht11=false: DHT22 style (16-bit tenths, signed temperature).
// dht11=true:  DHT11 style (integer + tenths bytes).
inline bool dhtDecodeBytes(const uint8_t *b, size_t len, float &tempC, float &humidity, bool dht11 = false) {
  if (!b || len < 5) return false;
  uint8_t sum = (uint8_t)(b[0] + b[1] + b[2] + b[3]);
  if (sum != b[4]) return false;

  float t = 0.0f;
  float h = 0.0f;
  if (dht11) {
    h = (float)b[0] + (float)b[1] * 0.1f;
    t = (float)b[2] + (float)(b[3] & 0x7F) * 0.1f;
    if (b[3] & 0x80) t = -t;
  } else {
    uint16_t rawH = (uint16_t)(((uint16_t)b[0] << 8) | b[1]);
    uint16_t rawT = (uint16_t)(((uint16_t)(b[2] & 0x7F) << 8) | b[3]);
    t = (float)rawT * 0.1f;
    if (b[2] & 0x80) t = -t;
    h = (float)rawH * 0.1f;
  }

  if (!(t >= -40.0f && t <= 85.0f)) return false;
  if (!(h >= 0.0f && h <= 100.0f)) return false;
  tempC = t;
  humidity = h;
  return true;
}

inline bool dhtDecodeBytes(const uint8_t *b, float &tempC, float &humidity, bool dht11 = false) {
  return dhtDecodeBytes(b, 5, tempC, humidity, dht11);
}

// Decode a DS18B20 9-byte scratchpad (bytes 0..7 + Maxim CRC-8).
inline bool ds18b20DecodeScratchpad(const uint8_t *sp, size_t len, float &tempC) {
  if (!sp || len < 9) return false;
  bool allZero = true;
  bool allFF = true;
  for (size_t i = 0; i < 9; i++) {
    if (sp[i] != 0x00) allZero = false;
    if (sp[i] != 0xFF) allFF = false;
  }
  if (allZero || allFF) return false;  // disconnected / floating bus guard
  if (crc8Maxim(sp, 8) != sp[8]) return false;
  int16_t raw = (int16_t)((uint16_t)sp[0] | ((uint16_t)sp[1] << 8));
  tempC = (float)raw / 16.0f;
  return true;
}

inline bool ds18b20DecodeScratchpad(const uint8_t *sp, float &tempC) {
  return ds18b20DecodeScratchpad(sp, 9, tempC);
}

// Decode an SHT3x 6-byte measurement: T_MSB T_LSB CRC RH_MSB RH_LSB CRC.
inline bool sht3xDecodeBytes(const uint8_t *b, size_t len, float &tempC, float &humidity) {
  if (!b || len < 6) return false;
  if (crc8Sensirion(b, 2) != b[2]) return false;
  if (crc8Sensirion(b + 3, 2) != b[5]) return false;
  uint16_t rawT = (uint16_t)(((uint16_t)b[0] << 8) | b[1]);
  uint16_t rawH = (uint16_t)(((uint16_t)b[3] << 8) | b[4]);
  tempC = -45.0f + 175.0f * ((float)rawT / 65535.0f);
  humidity = 100.0f * ((float)rawH / 65535.0f);
  return true;
}

inline bool sht3xDecodeBytes(const uint8_t *b, float &tempC, float &humidity) {
  return sht3xDecodeBytes(b, 6, tempC, humidity);
}

// Decode an AHT20 7-byte response: status, 5 raw data bytes, Sensirion CRC.
inline bool aht20DecodeBytes(const uint8_t *b, size_t len, float &tempC, float &humidity) {
  if (!b || len < 7) return false;
  if (b[0] & 0x80) return false;  // busy bit still set
  if (crc8Sensirion(b, 6) != b[6]) return false;
  uint32_t rawH = ((uint32_t)b[1] << 12) | ((uint32_t)b[2] << 4) | ((uint32_t)b[3] >> 4);
  uint32_t rawT = (((uint32_t)b[3] & 0x0F) << 16) | ((uint32_t)b[4] << 8) | (uint32_t)b[5];
  humidity = ((float)rawH * 100.0f) / 1048576.0f;
  tempC = ((float)rawT * 200.0f) / 1048576.0f - 50.0f;
  return true;
}

inline bool aht20DecodeBytes(const uint8_t *b, float &tempC, float &humidity) {
  return aht20DecodeBytes(b, 7, tempC, humidity);
}

////////////////////////////////////////////////////////////////////////
// Hardware drivers (non-blocking state machines polled from loop())

#ifndef DK_HOST_TEST

#include <Arduino.h>
#include <Wire.h>

////////////////////////////////////////////////////////////////////////
// DHT22 / DHT11: non-blocking 20 ms start-low phase + timed edge capture.

class DhtReader {
 public:
  void begin(int dataPin, bool dht11 = false) {
    pin = dataPin;
    isDht11 = dht11;
    state = STATE_IDLE;
    temperatureC = 0.0f;
    humidity = 0.0f;
    valid = false;
    lastReadOk = false;
    errorCount = 0;
    if (pin >= 0) pinMode(pin, INPUT_PULLUP);
    nextAttemptMs = millis() + 1000UL;
  }

  void poll() {
    if (pin < 0) return;
    unsigned long now = millis();

    if (state == STATE_IDLE) {
      if ((int32_t)(now - nextAttemptMs) < 0) return;
      pinMode(pin, OUTPUT);
      digitalWrite(pin, LOW);
      lowStartMs = now;
      state = STATE_LOW;
      return;
    }

    // Start signal low period: DHT11 >= 18 ms (20 ms), DHT22 >= 1.2 ms (2 ms tick).
    unsigned long lowNeededMs = isDht11 ? 20UL : 2UL;
    if ((unsigned long)(now - lowStartMs) < lowNeededMs) return;

    pinMode(pin, INPUT_PULLUP);
    uint8_t bytes[5] = {0, 0, 0, 0, 0};
    bool ok = capture40Bytes(bytes);
    if (ok) {
      float t = 0.0f;
      float h = 0.0f;
      ok = dhtDecodeBytes(bytes, t, h, isDht11);
      if (ok) {
        temperatureC = t;
        humidity = h;
        valid = true;
      }
    }
    lastReadOk = ok;
    if (!ok) errorCount++;
    nextAttemptMs = millis() + 10000UL;  // minimum 10 s between reads
    state = STATE_IDLE;
  }

  float temperatureC = 0.0f;
  float humidity = 0.0f;
  bool valid = false;
  bool lastReadOk = false;
  uint8_t errorCount = 0;
  int getPin() const { return pin; }

 private:
  enum State : uint8_t { STATE_IDLE, STATE_LOW };

  int pin = -1;
  bool isDht11 = false;
  State state = STATE_IDLE;
  unsigned long lowStartMs = 0;
  unsigned long nextAttemptMs = 0;

  // Captures 40 bits MSB-first with strict 150 us per-edge timeouts.
  // Typical critical section is < 4.5 ms; an unplugged sensor fails in < 200 us.
  bool capture40Bytes(uint8_t *out) {
    struct IrqGuard {
      IrqGuard() { noInterrupts(); }
      ~IrqGuard() { interrupts(); }
    } guard;

    memset(out, 0, 5);
    const uint32_t EDGE_TIMEOUT_US = 150UL;
    const uint32_t TOTAL_TIMEOUT_US = 5000UL;
    uint32_t captureStart = micros();
    uint32_t t = captureStart;
    bool ok = true;

    auto timedOut = [&](uint32_t edgeStart) -> bool {
      uint32_t nowUs = micros();
      return (uint32_t)(nowUs - edgeStart) > EDGE_TIMEOUT_US ||
             (uint32_t)(nowUs - captureStart) > TOTAL_TIMEOUT_US;
    };

    // 1. Wait for sensor response LOW (host release -> sensor pulls LOW).
    while (digitalRead(pin) == HIGH) {
      if (timedOut(t)) {
        ok = false;
        break;
      }
    }
    // 2. Wait for 80 us response LOW to end.
    if (ok) {
      t = micros();
      while (digitalRead(pin) == LOW) {
        if (timedOut(t)) {
          ok = false;
          break;
        }
      }
    }
    // 3. Wait for 80 us response HIGH to end (start of bit 0 LOW).
    if (ok) {
      t = micros();
      while (digitalRead(pin) == HIGH) {
        if (timedOut(t)) {
          ok = false;
          break;
        }
      }
    }
    // 4. Capture 40 bits: 50 us LOW followed by HIGH (26-28 us = 0, 70 us = 1).
    for (uint8_t i = 0; ok && i < 40; i++) {
      t = micros();
      while (digitalRead(pin) == LOW) {
        if (timedOut(t)) {
          ok = false;
          break;
        }
      }
      if (!ok) break;
      t = micros();
      while (digitalRead(pin) == HIGH) {
        if (timedOut(t)) {
          ok = false;
          break;
        }
      }
      if (!ok) break;
      uint32_t highUs = (uint32_t)(micros() - t);
      if (highUs > 45UL) {
        out[i / 8] |= (uint8_t)(0x80 >> (i % 8));
      }
    }
    pinMode(pin, INPUT_PULLUP);
    return ok;
  }
};

////////////////////////////////////////////////////////////////////////
// DS18B20: 2-phase non-blocking 1-Wire state machine (convert 800 ms).

class Ds18b20Reader {
 public:
  void begin(int dataPin) {
    pin = dataPin;
    state = STATE_IDLE;
    temperatureC = 0.0f;
    valid = false;
    lastReadOk = false;
    sentinelPending = false;
    errorCount = 0;
    if (pin >= 0) pinMode(pin, INPUT_PULLUP);
    nextCycleMs = millis();
  }

  void setSampleInterval(uint32_t ms) {
    if (ms >= 100UL) sampleIntervalMs = ms;
  }

  void poll() {
    if (pin < 0) return;
    unsigned long now = millis();

    if (state == STATE_IDLE) {
      if ((int32_t)(now - nextCycleMs) < 0) return;
      if (!startConversion()) {
        lastReadOk = false;
        errorCount++;
        nextCycleMs = now + sampleIntervalMs;
        return;
      }
      convertStartMs = now;
      state = STATE_CONVERT;
      return;
    }

    // Conversion takes up to 750 ms for 12-bit resolution; wait 800 ms.
    if ((unsigned long)(now - convertStartMs) < 800UL) return;

    float t = 0.0f;
    uint16_t raw = 0;
    bool ok = readScratchpad(t, raw);
    if (ok) {
      // Ignore the first 85.0 C power-on-reset sentinel unless confirmed by
      // a second consecutive reading.
      if (raw == 0x0550 && !valid && !sentinelPending) {
        sentinelPending = true;
        lastReadOk = false;
      } else {
        sentinelPending = false;
        temperatureC = t;
        valid = true;
        lastReadOk = true;
      }
    } else {
      lastReadOk = false;
      errorCount++;
    }
    state = STATE_IDLE;
    nextCycleMs = millis() + sampleIntervalMs;
  }

  float temperatureC = 0.0f;
  bool valid = false;
  bool lastReadOk = false;
  uint8_t errorCount = 0;
  int getPin() const { return pin; }

 private:
  enum State : uint8_t { STATE_IDLE, STATE_CONVERT };

  int pin = -1;
  State state = STATE_IDLE;
  unsigned long convertStartMs = 0;
  unsigned long nextCycleMs = 0;
  uint32_t sampleIntervalMs = 1000UL;
  bool sentinelPending = false;

  bool startConversion() {
    if (!oneWireReset()) return false;
    oneWireWriteByte(0xCC);  // Skip ROM
    oneWireWriteByte(0x44);  // Convert T
    return true;
  }

  bool readScratchpad(float &tempC, uint16_t &raw) {
    if (!oneWireReset()) return false;
    oneWireWriteByte(0xCC);  // Skip ROM
    oneWireWriteByte(0xBE);  // Read Scratchpad
    uint8_t sp[9];
    for (uint8_t i = 0; i < 9; i++) {
      sp[i] = oneWireReadByte();
    }
    if (!ds18b20DecodeScratchpad(sp, 9, tempC)) return false;
    raw = (uint16_t)((uint16_t)sp[0] | ((uint16_t)sp[1] << 8));
    return true;
  }

  bool oneWireReset() {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    delayMicroseconds(480);
    noInterrupts();
    pinMode(pin, INPUT_PULLUP);
    delayMicroseconds(70);
    bool presence = (digitalRead(pin) == LOW);
    interrupts();
    delayMicroseconds(410);
    return presence;
  }

  void oneWireWriteBit(uint8_t bit) {
    noInterrupts();
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    if (bit) {
      delayMicroseconds(6);
      pinMode(pin, INPUT_PULLUP);
      delayMicroseconds(64);
    } else {
      delayMicroseconds(60);
      pinMode(pin, INPUT_PULLUP);
      delayMicroseconds(10);
    }
    interrupts();
  }

  void oneWireWriteByte(uint8_t value) {
    for (uint8_t i = 0; i < 8; i++) {
      oneWireWriteBit((uint8_t)(value & (1u << i)));
    }
  }

  uint8_t oneWireReadBit() {
    noInterrupts();
    pinMode(pin, OUTPUT);
    digitalWrite(pin, LOW);
    delayMicroseconds(3);
    pinMode(pin, INPUT_PULLUP);
    delayMicroseconds(9);
    uint8_t v = (digitalRead(pin) == HIGH) ? 1 : 0;
    interrupts();
    delayMicroseconds(55);
    return v;
  }

  uint8_t oneWireReadByte() {
    uint8_t value = 0;
    for (uint8_t i = 0; i < 8; i++) {
      if (oneWireReadBit()) value |= (uint8_t)(1u << i);
    }
    return value;
  }
};

////////////////////////////////////////////////////////////////////////
// Shared I2C bus initialization (100 kHz, bounded Wire timeout).

inline bool ensureI2cStarted(int sda, int scl) {
  if (sda < 0 || scl < 0) return false;
  static bool started = false;
  static int curSda = -1;
  static int curScl = -1;
  if (!started || curSda != sda || curScl != scl) {
    if (started) Wire.end();
    if (!Wire.begin(sda, scl)) {
      started = false;
      curSda = -1;
      curScl = -1;
      return false;
    }
    Wire.setClock(100000UL);
    Wire.setTimeOut(20);
    started = true;
    curSda = sda;
    curScl = scl;
  }
  return true;
}

////////////////////////////////////////////////////////////////////////
// I2C environmental sensor reader: SHT3x (0x44, fallback 0x45) / AHT20 (0x38).

class I2cEnvReader {
 public:
  enum class Type : uint8_t {
    SHT3x = 0,
    AHT20 = 1
  };

  void begin(int sda, int scl, Type type = Type::SHT3x) {
    sdaPin = sda;
    sclPin = scl;
    sensorType = type;
    address = (type == Type::AHT20) ? 0x38 : 0x44;
    state = STATE_IDLE;
    temperatureC = 0.0f;
    humidity = 0.0f;
    valid = false;
    lastReadOk = false;
    calibrationInitAttempted = false;
    errorCount = 0;
    nextCycleMs = millis();
    ensureI2cStarted(sdaPin, sclPin);
  }

  void beginSht3x(int sda, int scl) { begin(sda, scl, Type::SHT3x); }
  void beginAht20(int sda, int scl) { begin(sda, scl, Type::AHT20); }

  void setSampleInterval(uint32_t ms) {
    if (ms >= 100UL) intervalMs = ms;
  }

  void poll() {
    if (sdaPin < 0 || sclPin < 0) return;
    unsigned long now = millis();

    if (state == STATE_IDLE) {
      if ((int32_t)(now - nextCycleMs) < 0) return;
      if (!ensureI2cStarted(sdaPin, sclPin)) {
        failCycle();
        return;
      }
      if (sensorType == Type::SHT3x) {
        if (!sht3xSendMeasure()) {
          failCycle();
          return;
        }
        phaseStartMs = now;
        state = STATE_WAIT_MEASURE;
        return;
      }

      // AHT20: read status; initialize calibration once if needed.
      uint8_t status = 0;
      if (!aht20ReadStatus(status)) {
        failCycle();
        return;
      }
      if ((status & 0x08) == 0 && !calibrationInitAttempted) {
        if (!aht20SendInit()) {
          failCycle();
          return;
        }
        calibrationInitAttempted = true;
        phaseStartMs = now;
        state = STATE_WAIT_INIT;
        return;
      }
      if (!aht20SendMeasure()) {
        failCycle();
        return;
      }
      phaseStartMs = now;
      state = STATE_WAIT_MEASURE;
      return;
    }

    if (state == STATE_WAIT_INIT) {
      if ((unsigned long)(now - phaseStartMs) < 10UL) return;
      if (!ensureI2cStarted(sdaPin, sclPin) || !aht20SendMeasure()) {
        failCycle();
        return;
      }
      phaseStartMs = now;
      state = STATE_WAIT_MEASURE;
      return;
    }

    // STATE_WAIT_MEASURE: SHT3x max 15 ms (use 25 ms), AHT20 max 80 ms (use 90 ms).
    unsigned long waitMs = (sensorType == Type::SHT3x) ? 25UL : 90UL;
    if ((unsigned long)(now - phaseStartMs) < waitMs) return;
    if (!ensureI2cStarted(sdaPin, sclPin)) {
      failCycle();
      return;
    }

    float t = 0.0f;
    float h = 0.0f;
    bool ok = (sensorType == Type::SHT3x) ? sht3xRead(t, h) : aht20Read(t, h);
    if (ok) {
      temperatureC = t;
      humidity = h;
      valid = true;
      lastReadOk = true;
    } else {
      lastReadOk = false;
      errorCount++;
    }
    state = STATE_IDLE;
    nextCycleMs = millis() + intervalMs;
  }

  float temperatureC = 0.0f;
  float humidity = 0.0f;
  bool valid = false;
  bool lastReadOk = false;
  uint8_t errorCount = 0;
  uint8_t address = 0x44;
  Type getType() const { return sensorType; }

 private:
  enum State : uint8_t { STATE_IDLE, STATE_WAIT_INIT, STATE_WAIT_MEASURE };

  int sdaPin = -1;
  int sclPin = -1;
  Type sensorType = Type::SHT3x;
  State state = STATE_IDLE;
  unsigned long phaseStartMs = 0;
  unsigned long nextCycleMs = 0;
  uint32_t intervalMs = 2000UL;
  bool calibrationInitAttempted = false;

  void failCycle() {
    lastReadOk = false;
    errorCount++;
    state = STATE_IDLE;
    nextCycleMs = millis() + intervalMs;
  }

  bool wireReadBytes(uint8_t addr, uint8_t len, uint8_t *out) {
    if (!out || len == 0) return false;
    int n = (int)Wire.requestFrom((uint8_t)addr, (uint8_t)len);
    if (n != (int)len) return false;
    for (uint8_t i = 0; i < len; i++) {
      if (!Wire.available()) return false;
      out[i] = (uint8_t)Wire.read();
    }
    return true;
  }

  bool sht3xSendMeasure() {
    uint8_t first = (address == 0x45) ? 0x45 : 0x44;
    uint8_t second = (first == 0x44) ? 0x45 : 0x44;
    uint8_t candidates[2] = {first, second};
    for (uint8_t i = 0; i < 2; i++) {
      Wire.beginTransmission((uint8_t)candidates[i]);
      Wire.write((uint8_t)0x24);  // single shot, high repeatability, clock stretching disabled
      Wire.write((uint8_t)0x00);
      if (Wire.endTransmission() == 0) {
        address = candidates[i];
        return true;
      }
    }
    return false;
  }

  bool sht3xRead(float &t, float &h) {
    uint8_t b[6];
    if (!wireReadBytes(address, 6, b)) return false;
    return sht3xDecodeBytes(b, 6, t, h);
  }

  bool aht20ReadStatus(uint8_t &status) {
    Wire.beginTransmission((uint8_t)0x38);
    Wire.write((uint8_t)0x71);  // read status
    if (Wire.endTransmission() != 0) return false;
    uint8_t b = 0;
    if (!wireReadBytes(0x38, 1, &b)) return false;
    status = b;
    return true;
  }

  bool aht20SendInit() {
    Wire.beginTransmission((uint8_t)0x38);
    Wire.write((uint8_t)0xBE);  // initialize command
    Wire.write((uint8_t)0x08);
    Wire.write((uint8_t)0x00);
    return Wire.endTransmission() == 0;
  }

  bool aht20SendMeasure() {
    Wire.beginTransmission((uint8_t)0x38);
    Wire.write((uint8_t)0xAC);  // trigger measurement
    Wire.write((uint8_t)0x33);
    Wire.write((uint8_t)0x00);
    return Wire.endTransmission() == 0;
  }

  bool aht20Read(float &t, float &h) {
    uint8_t b[7];
    if (!wireReadBytes(0x38, 7, b)) return false;
    return aht20DecodeBytes(b, 7, t, h);
  }
};

#endif  // !DK_HOST_TEST
