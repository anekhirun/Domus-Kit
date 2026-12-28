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

// Host tests for DomusKitApp v0.4.0 AppConfig (backward-compatible JSON/NVS,
// all 11 channel types, GPIO safety rules), AppSensors pure decoders, and
// DomusKit core HS_Alarm (including 32-bit millis() rollover).
//
// Build (MinGW g++):
//   g++ -std=c++17 -DDK_HOST_TEST -DCONFIG_IDF_TARGET_ESP32 -Wall -Wextra
//       -Itools/v040_tests/stubs -Ifirmware/DomusKitApp
//       tools/v040_tests/test_v040.cpp -o test_v040.exe

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>
#include <string>

#include "AppConfig.h"
#include "AppSensors.h"
#include "AppCurtainLogic.h"
#include "AppBackup.h"
#include "../../src/Utils.h"

static int g_checks = 0;
static int g_failures = 0;

// Mocked millis() for HS_Alarm wrap-around tests (src/Utils.h).
static uint32_t g_fakeMillis = 0;

uint32_t millis() {
  return g_fakeMillis;
}

#define CHECK(cond)                                                     \
  do {                                                                  \
    g_checks++;                                                         \
    if (!(cond)) {                                                      \
      g_failures++;                                                     \
      printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);            \
    }                                                                   \
  } while (0)

static void checkNear(float actual, float expected, float eps, const char *what) {
  g_checks++;
  if (fabsf(actual - expected) > eps) {
    g_failures++;
    printf("FAIL %s: expected %.4f got %.4f\n", what, (double)expected, (double)actual);
  }
}

static bool contains(const char *haystack, const char *needle) {
  return haystack && needle && strstr(haystack, needle) != NULL;
}

static void clearNvs() {
  host_nvs::store().clear();
  host_nvs::handles().clear();
}

static const char *V030_JSON =
    "{\"v\":1,\"deviceName\":\"ห้องนั่งเล่น\",\"hostName\":\"living-room\","
    "\"presetId\":\"esp32_devkit\",\"statusLedPin\":2,\"statusLedActiveLow\":true,"
    "\"controlBtnPin\":0,\"adminPassword\":\"secret-ota\",\"numChannels\":2,"
    "\"channels\":["
    "{\"enabled\":true,\"name\":\"ไฟเพดาน\",\"type\":3,\"relayPin\":26,"
    "\"activeLow\":true,\"powerOnState\":2,\"buttonPin\":27,\"buttonMode\":1},"
    "{\"enabled\":false,\"name\":\"ปลั๊ก TV\",\"type\":1,\"relayPin\":25,"
    "\"activeLow\":false,\"powerOnState\":1,\"buttonPin\":-1,\"buttonMode\":0}]}";

static void testV030BackwardCompatibility() {
  clearNvs();
  host_nvs::store()["dk_app"]["cfg"] = V030_JSON;

  AppConfig cfg;
  cfg.setDefaults();
  CHECK(cfg.load());
  CHECK(strcmp(cfg.deviceName, "ห้องนั่งเล่น") == 0);
  CHECK(strcmp(cfg.hostName, "living-room") == 0);
  CHECK(strcmp(cfg.presetId, "esp32_devkit") == 0);
  CHECK(cfg.statusLedPin == 2);
  CHECK(cfg.statusLedActiveLow == true);
  CHECK(cfg.controlBtnPin == 0);
  CHECK(strcmp(cfg.adminPassword, "secret-ota") == 0);
  CHECK(cfg.numChannels == 2);

  CHECK(cfg.channels[0].enabled == true);
  CHECK(strcmp(cfg.channels[0].name, "ไฟเพดาน") == 0);
  CHECK(cfg.channels[0].type == 3);
  CHECK(cfg.channels[0].relayPin == 26);
  CHECK(cfg.channels[0].activeLow == true);
  CHECK(cfg.channels[0].powerOnState == 2);
  CHECK(cfg.channels[0].buttonPin == 27);
  CHECK(cfg.channels[0].buttonMode == 1);
  CHECK(cfg.channels[1].enabled == false);
  CHECK(strcmp(cfg.channels[1].name, "ปลั๊ก TV") == 0);
  CHECK(cfg.channels[1].type == 1);
  CHECK(cfg.channels[1].relayPin == 25);
  CHECK(cfg.channels[1].activeLow == false);
  CHECK(cfg.channels[1].powerOnState == 1);
  CHECK(cfg.channels[1].buttonPin == -1);
  CHECK(cfg.channels[1].buttonMode == 0);

  // v0.4.0 defaults applied on upgrade
  CHECK(cfg.i2cSdaPin == -1);
  CHECK(cfg.i2cSclPin == -1);
  CHECK(cfg.autoRecoverMin == 30);
  for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) {
    CHECK(cfg.channels[i].subType == 0);
    CHECK(cfg.channels[i].auxPin == -1);
    CHECK(cfg.channels[i].travelSec == 15);
    CHECK(cfg.channels[i].pulseMs == 500);
    CHECK(cfg.channels[i].pixelCount == 30);
    CHECK(strcmp(cfg.channels[i].pixelType, "GRB") == 0);
  }

  char err[256];
  CHECK(cfg.validate(err, sizeof(err)));

  // v0.3.0 JSON parsed directly as overlay also keeps defaults intact.
  AppConfig overlay;
  overlay.setDefaults();
  bool pwdUpdated = false;
  CHECK(overlay.fromJson(V030_JSON, &pwdUpdated, err, sizeof(err)));
  CHECK(pwdUpdated);
  CHECK(overlay.i2cSdaPin == -1);
  CHECK(overlay.i2cSclPin == -1);
  CHECK(overlay.autoRecoverMin == 30);
  CHECK(overlay.channels[0].subType == 0);
  CHECK(overlay.channels[0].auxPin == -1);
  CHECK(overlay.channels[0].travelSec == 15);
  CHECK(overlay.channels[0].pulseMs == 500);
  CHECK(overlay.channels[0].pixelCount == 30);
  CHECK(strcmp(overlay.channels[0].pixelType, "GRB") == 0);
  CHECK(overlay.validate(err, sizeof(err)));
}

static void configureChannelForType(AppConfig &cfg, uint8_t type) {
  cfg.setDefaults();
  strcpy(cfg.deviceName, "DomusKit ทดสอบ");
  strcpy(cfg.hostName, "domuskit-test");
  strcpy(cfg.presetId, "custom");
  cfg.statusLedPin = -1;
  cfg.statusLedActiveLow = false;
  cfg.controlBtnPin = -1;
  strcpy(cfg.adminPassword, "domuskit-ota");
  cfg.i2cSdaPin = -1;
  cfg.i2cSclPin = -1;
  cfg.autoRecoverMin = 30;
  cfg.numChannels = 1;
  for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) cfg.channels[i].reset();

  ChannelConfig &c = cfg.channels[0];
  c.enabled = true;
  strcpy(c.name, "ช่องทดสอบ");
  c.type = type;
  c.relayPin = 12;
  c.activeLow = false;
  c.powerOnState = 2;
  c.buttonPin = -1;
  c.buttonMode = 0;

  switch (type) {
    case 4:
      c.pixelCount = 60;
      strcpy(c.pixelType, "GRBCW");
      break;
    case 5:
      c.subType = 1;
      break;
    case 6:
      c.auxPin = 13;
      c.travelSec = 22;
      c.buttonPin = 14;
      break;
    case 7:
      c.auxPin = 15;
      c.travelSec = 18;
      c.pulseMs = 650;
      c.buttonPin = 14;
      break;
    case 8:
      c.relayPin = 34;
      c.activeLow = true;
      break;
    case 9:
      c.relayPin = 35;
      c.activeLow = false;
      break;
    case 10:
      c.subType = 2;
      c.relayPin = 16;
      break;
    default:
      break;
  }
}

static void testAllChannelTypesRoundTrip() {
  for (uint8_t type = 0; type <= 10; type++) {
    if (type == 10) continue;  // subTypes tested explicitly below
    AppConfig cfg;
    configureChannelForType(cfg, type);
    char err[256];
    if (!cfg.validate(err, sizeof(err))) {
      printf("type %u validate failed: %s\n", type, err);
    }
    CHECK(cfg.validate(err, sizeof(err)));

    char json[DK_APP_JSON_MAX + 1];
    size_t len = cfg.toJson(json, sizeof(json), true);
    CHECK(len > 0);
    CHECK(len < DK_APP_JSON_MAX);
    CHECK(contains(json, "\"sub\":"));
    CHECK(contains(json, "\"aux\":"));
    CHECK(contains(json, "\"trv\":"));
    CHECK(contains(json, "\"pls\":"));
    CHECK(contains(json, "\"pxn\":"));
    CHECK(contains(json, "\"pxt\":"));
    CHECK(contains(json, "\"sda\":"));
    CHECK(contains(json, "\"scl\":"));
    CHECK(contains(json, "\"recoverMin\":30"));

    AppConfig parsed;
    parsed.setDefaults();
    CHECK(parsed.fromJson(json, NULL, err, sizeof(err)));
    CHECK(parsed.validate(err, sizeof(err)));
    CHECK(parsed.numChannels == 1);
    CHECK(parsed.channels[0].type == type);
    CHECK(strcmp(parsed.channels[0].name, cfg.channels[0].name) == 0);
    CHECK(parsed.channels[0].relayPin == cfg.channels[0].relayPin);
    CHECK(parsed.channels[0].buttonPin == cfg.channels[0].buttonPin);
    CHECK(parsed.channels[0].activeLow == cfg.channels[0].activeLow);
    CHECK(parsed.channels[0].powerOnState == cfg.channels[0].powerOnState);
    CHECK(parsed.channels[0].subType == cfg.channels[0].subType);
    CHECK(parsed.channels[0].auxPin == cfg.channels[0].auxPin);
    CHECK(parsed.channels[0].travelSec == cfg.channels[0].travelSec);
    CHECK(parsed.channels[0].pulseMs == cfg.channels[0].pulseMs);
    CHECK(parsed.channels[0].pixelCount == cfg.channels[0].pixelCount);
    CHECK(strcmp(parsed.channels[0].pixelType, cfg.channels[0].pixelType) == 0);
    CHECK(parsed.i2cSdaPin == cfg.i2cSdaPin);
    CHECK(parsed.i2cSclPin == cfg.i2cSclPin);
    CHECK(parsed.autoRecoverMin == cfg.autoRecoverMin);
  }

  // All temperature/humidity sensor subTypes 0..4
  for (uint8_t sub = 0; sub <= 4; sub++) {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    ChannelConfig &c = cfg.channels[0];
    c.subType = sub;
    if (sub <= 2) {
      c.relayPin = 16;
    } else {
      c.relayPin = -1;
      cfg.i2cSdaPin = 21;
      cfg.i2cSclPin = 22;
    }
    char err[256];
    if (!cfg.validate(err, sizeof(err))) {
      printf("type 10 sub %u validate failed: %s\n", sub, err);
    }
    CHECK(cfg.validate(err, sizeof(err)));
    char json[DK_APP_JSON_MAX + 1];
    size_t len = cfg.toJson(json, sizeof(json), true);
    CHECK(len > 0 && len < DK_APP_JSON_MAX);
    AppConfig parsed;
    parsed.setDefaults();
    CHECK(parsed.fromJson(json, NULL, err, sizeof(err)));
    CHECK(parsed.validate(err, sizeof(err)));
    CHECK(parsed.channels[0].type == 10);
    CHECK(parsed.channels[0].subType == sub);
    CHECK(parsed.channels[0].relayPin == c.relayPin);
    CHECK(parsed.i2cSdaPin == cfg.i2cSdaPin);
    CHECK(parsed.i2cSclPin == cfg.i2cSclPin);
  }
}

static void testFourThaiChannelsCompactJson() {
  AppConfig cfg;
  cfg.setDefaults();
  strcpy(cfg.deviceName, "อุปกรณ์ทดสอบไฟในบ้าน");
  strcpy(cfg.hostName, "domuskit-thai");
  strcpy(cfg.presetId, "custom");
  cfg.statusLedPin = 2;
  cfg.controlBtnPin = 0;
  cfg.i2cSdaPin = 21;
  cfg.i2cSclPin = 22;
  cfg.autoRecoverMin = 45;
  cfg.numChannels = 4;
  for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) cfg.channels[i].reset();

  // 24 code point Thai name (3 bytes each) exercises worst-case UTF-8 storage.
  const char *thai24 = "ไฟไฟไฟไฟไฟไฟไฟไฟไฟไฟไฟไฟ";
  for (int i = 0; i < 4; i++) {
    ChannelConfig &c = cfg.channels[i];
    c.enabled = true;
    strcpy(c.name, thai24);
    c.relayPin = 12 + i;
    c.buttonPin = -1;
    c.buttonMode = 0;
  }
  cfg.channels[0].type = 3;
  cfg.channels[1].type = 4;
  strcpy(cfg.channels[1].pixelType, "GRBCWX");
  cfg.channels[1].pixelCount = 120;
  cfg.channels[2].type = 6;
  cfg.channels[2].auxPin = 15;
  cfg.channels[2].travelSec = 30;
  cfg.channels[3].type = 10;
  cfg.channels[3].subType = 3;
  cfg.channels[3].relayPin = -1;

  char err[256];
  if (!cfg.validate(err, sizeof(err))) printf("4ch validate failed: %s\n", err);
  CHECK(cfg.validate(err, sizeof(err)));

  char json[DK_APP_JSON_MAX + 1];
  size_t len = cfg.toJson(json, sizeof(json), true);
  CHECK(len > 0);
  CHECK(len < DK_APP_JSON_MAX);
  CHECK(len < 1536);  // short channel keys keep 4 channels under 1.5 KB

  AppConfig parsed;
  parsed.setDefaults();
  CHECK(parsed.fromJson(json, NULL, err, sizeof(err)));
  CHECK(parsed.validate(err, sizeof(err)));
  CHECK(parsed.numChannels == 4);
  CHECK(parsed.i2cSdaPin == 21);
  CHECK(parsed.i2cSclPin == 22);
  CHECK(parsed.autoRecoverMin == 45);
  for (int i = 0; i < 4; i++) {
    CHECK(strcmp(parsed.channels[i].name, thai24) == 0);
    CHECK(parsed.channels[i].enabled == true);
  }
  CHECK(parsed.channels[1].pixelCount == 120);
  CHECK(strcmp(parsed.channels[1].pixelType, "GRBCWX") == 0);
  CHECK(parsed.channels[2].auxPin == 15);
  CHECK(parsed.channels[2].travelSec == 30);
  CHECK(parsed.channels[3].type == 10);
  CHECK(parsed.channels[3].subType == 3);
}

static bool validSingle(AppConfig &cfg, char *err, size_t cap) {
  return cfg.validate(err, cap);
}

static void testGpioValidator() {
  char err[256];

  // ESP32 input-only pins 34..39 rejected where output drive is required.
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 0;  // DHT22
    cfg.channels[0].relayPin = 34;
    CHECK(!validSingle(cfg, err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 1;  // DHT11
    cfg.channels[0].relayPin = 39;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 2;  // DS18B20
    cfg.channels[0].relayPin = 35;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 3;  // SHT3x I2C
    cfg.channels[0].relayPin = -1;
    cfg.i2cSdaPin = 34;
    cfg.i2cSclPin = 22;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 4;  // AHT20 I2C
    cfg.channels[0].relayPin = -1;
    cfg.i2cSdaPin = 21;
    cfg.i2cSclPin = 39;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 3;
    cfg.channels[0].relayPin = -1;
    cfg.i2cSdaPin = -1;
    cfg.i2cSclPin = 22;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 0;
    cfg.channels[0].relayPin = -1;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 3;
    cfg.channels[0].relayPin = -1;
    cfg.i2cSdaPin = 21;
    cfg.i2cSclPin = 21;  // same pin for SDA/SCL collision
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 6);  // Curtain
    cfg.channels[0].auxPin = 34;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 6);
    cfg.channels[0].auxPin = -1;  // Close relay required
    CHECK(!cfg.validate(err, sizeof(err)));
  }

  // Input-only pins 34..39 allowed for real inputs.
  {
    AppConfig cfg;
    configureChannelForType(cfg, 8);  // Contact
    cfg.channels[0].relayPin = 34;
    CHECK(cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 9);  // Motion
    cfg.channels[0].relayPin = 36;
    CHECK(cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 7);  // Garage
    cfg.channels[0].relayPin = 12;
    cfg.channels[0].auxPin = 35;  // reed switch input
    CHECK(cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 0);  // Switch with input-only button
    cfg.channels[0].relayPin = 12;
    cfg.channels[0].buttonPin = 34;
    CHECK(cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 8);
    cfg.channels[0].relayPin = -1;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 8);
    cfg.channels[0].relayPin = 34;
    cfg.channels[0].buttonPin = 99;  // ignored on pure sensor types
    CHECK(cfg.validate(err, sizeof(err)));
  }

  // Pin collisions across global/channel assignments.
  {
    AppConfig cfg;
    configureChannelForType(cfg, 6);
    cfg.channels[0].relayPin = 12;
    cfg.channels[0].auxPin = 12;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 3;
    cfg.channels[0].relayPin = -1;
    cfg.i2cSdaPin = 21;
    cfg.i2cSclPin = 22;
    cfg.statusLedPin = 21;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 0);
    cfg.i2cSdaPin = 12;  // collides with relayPin even without I2C sensor
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 0);
    cfg.i2cSdaPin = 34;  // manually configured I2C SDA must be output-capable
    CHECK(!cfg.validate(err, sizeof(err)));
  }

  // Duplicate I2C sensor addresses rejected; SHT3x + AHT20 allowed on one bus.
  {
    AppConfig cfg;
    cfg.setDefaults();
    strcpy(cfg.presetId, "custom");
    cfg.statusLedPin = -1;
    cfg.controlBtnPin = -1;
    cfg.i2cSdaPin = 21;
    cfg.i2cSclPin = 22;
    cfg.numChannels = 2;
    for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) cfg.channels[i].reset();
    for (int i = 0; i < 2; i++) {
      cfg.channels[i].enabled = true;
      strcpy(cfg.channels[i].name, i == 0 ? "ในบ้าน" : "นอกบ้าน");
      cfg.channels[i].type = 10;
      cfg.channels[i].subType = 3;  // both SHT3x @ 0x44
      cfg.channels[i].relayPin = -1;
      cfg.channels[i].activeLow = false;
      cfg.channels[i].powerOnState = 2;
      cfg.channels[i].buttonPin = -1;
      cfg.channels[i].buttonMode = 0;
    }
    CHECK(!cfg.validate(err, sizeof(err)));

    cfg.channels[1].subType = 4;  // AHT20 @ 0x38 shares the bus
    CHECK(cfg.validate(err, sizeof(err)));

    cfg.channels[0].subType = 4;  // both AHT20
    cfg.channels[1].subType = 3;  // one each again
    CHECK(cfg.validate(err, sizeof(err)));
    cfg.channels[0].subType = 4;
    cfg.channels[1].subType = 4;
    CHECK(!cfg.validate(err, sizeof(err)));
  }

  // Range / enum validation.
  {
    AppConfig cfg;
    configureChannelForType(cfg, 4);
    strcpy(cfg.channels[0].pixelType, "WRONG");
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 4);
    cfg.channels[0].pixelCount = 0;
    CHECK(!cfg.validate(err, sizeof(err)));
    cfg.channels[0].pixelCount = 301;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 6);
    cfg.channels[0].travelSec = 2;
    CHECK(!cfg.validate(err, sizeof(err)));
    cfg.channels[0].travelSec = 301;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 7);
    cfg.channels[0].pulseMs = 99;
    CHECK(!cfg.validate(err, sizeof(err)));
    cfg.channels[0].pulseMs = 2001;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 0);
    cfg.autoRecoverMin = 1441;
    CHECK(!cfg.validate(err, sizeof(err)));
    cfg.autoRecoverMin = 0;
    CHECK(cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 5);
    cfg.channels[0].subType = 2;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 0);
    cfg.channels[0].subType = 1;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
  {
    AppConfig cfg;
    configureChannelForType(cfg, 10);
    cfg.channels[0].subType = 5;
    CHECK(!cfg.validate(err, sizeof(err)));
  }
}

static void testCrcFunctions() {
  const uint8_t ascii[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  CHECK(crc8Maxim(ascii, sizeof(ascii)) == 0xA1);

  const uint8_t sens1[] = {0xBE, 0xEF};
  const uint8_t sens2[] = {0x00, 0x00};
  CHECK(crc8Sensirion(sens1, sizeof(sens1)) == 0x92);
  CHECK(crc8Sensirion(sens2, sizeof(sens2)) == 0x81);
}

static void testDhtDecode() {
  float t = 0.0f, h = 0.0f;
  const uint8_t dht22Good[] = {0x02, 0x8C, 0x00, 0xEB, 0x79};
  CHECK(dhtDecodeBytes(dht22Good, sizeof(dht22Good), t, h, false));
  checkNear(t, 23.5f, 0.01f, "DHT22 temp");
  checkNear(h, 65.2f, 0.01f, "DHT22 humidity");

  const uint8_t dht22Neg[] = {0x01, 0xF4, 0x80, 0x65, 0xDA};
  CHECK(dhtDecodeBytes(dht22Neg, sizeof(dht22Neg), t, h, false));
  checkNear(t, -10.1f, 0.01f, "DHT22 neg temp");
  checkNear(h, 50.0f, 0.01f, "DHT22 neg humidity");

  const uint8_t dht22BadCrc[] = {0x02, 0x8C, 0x00, 0xEB, 0x00};
  CHECK(!dhtDecodeBytes(dht22BadCrc, sizeof(dht22BadCrc), t, h, false));

  const uint8_t dht22BadRange[] = {0x03, 0xE9, 0x00, 0xC8, 0xB4};
  CHECK(!dhtDecodeBytes(dht22BadRange, sizeof(dht22BadRange), t, h, false));

  const uint8_t dht11Good[] = {0x28, 0x00, 0x19, 0x00, 0x41};
  CHECK(dhtDecodeBytes(dht11Good, t, h, true));
  checkNear(t, 25.0f, 0.01f, "DHT11 temp");
  checkNear(h, 40.0f, 0.01f, "DHT11 humidity");

  CHECK(!dhtDecodeBytes(dht11Good, t, h, false));
  CHECK(!dhtDecodeBytes(NULL, 5, t, h, false));
}

static void testDs18b20Decode() {
  float t = 0.0f;
  const uint8_t sp85[] = {0x50, 0x05, 0x4B, 0x46, 0x7F, 0xFF, 0x0C, 0x10, 0x1C};
  CHECK(ds18b20DecodeScratchpad(sp85, sizeof(sp85), t));
  checkNear(t, 85.0f, 0.001f, "DS18B20 sentinel");

  const uint8_t sp25[] = {0x91, 0x01, 0x4B, 0x46, 0x7F, 0xFF, 0x0C, 0x10, 0x70};
  CHECK(ds18b20DecodeScratchpad(sp25, sizeof(sp25), t));
  checkNear(t, 25.0625f, 0.001f, "DS18B20 +25.0625");
  CHECK(ds18b20DecodeScratchpad(sp25, t));
  checkNear(t, 25.0625f, 0.001f, "DS18B20 overload");

  const uint8_t spNeg[] = {0x5E, 0xFF, 0x4B, 0x46, 0x7F, 0xFF, 0x0C, 0x10, 0x6A};
  CHECK(ds18b20DecodeScratchpad(spNeg, sizeof(spNeg), t));
  checkNear(t, -10.125f, 0.001f, "DS18B20 -10.125");

  uint8_t badCrc[9];
  memcpy(badCrc, sp25, sizeof(badCrc));
  badCrc[8] ^= 0x01;
  CHECK(!ds18b20DecodeScratchpad(badCrc, sizeof(badCrc), t));

  const uint8_t allZero[9] = {0};
  const uint8_t allFF[9] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
  CHECK(!ds18b20DecodeScratchpad(allZero, sizeof(allZero), t));
  CHECK(!ds18b20DecodeScratchpad(allFF, sizeof(allFF), t));
  CHECK(!ds18b20DecodeScratchpad(sp25, 8, t));
}

static void testSht3xDecode() {
  float t = 0.0f, h = 0.0f;
  const uint8_t good1[] = {0x66, 0x66, 0x93, 0x66, 0x66, 0x93};
  CHECK(sht3xDecodeBytes(good1, sizeof(good1), t, h));
  checkNear(t, 25.0f, 0.01f, "SHT3x temp 25");
  checkNear(h, 40.0f, 0.01f, "SHT3x RH 40");
  CHECK(sht3xDecodeBytes(good1, t, h));
  checkNear(t, 25.0f, 0.01f, "SHT3x overload temp");

  const uint8_t good2[] = {0x60, 0x3C, 0x6C, 0x5E, 0x58, 0xCC};
  CHECK(sht3xDecodeBytes(good2, sizeof(good2), t, h));
  checkNear(t, -45.0f + 175.0f * (24636.0f / 65535.0f), 0.01f, "SHT3x temp 2");
  checkNear(h, 100.0f * (24152.0f / 65535.0f), 0.01f, "SHT3x RH 2");

  uint8_t badT[] = {0x66, 0x66, 0x00, 0x66, 0x66, 0x93};
  CHECK(!sht3xDecodeBytes(badT, sizeof(badT), t, h));
  uint8_t badRh[] = {0x66, 0x66, 0x93, 0x66, 0x66, 0x00};
  CHECK(!sht3xDecodeBytes(badRh, sizeof(badRh), t, h));
  CHECK(!sht3xDecodeBytes(good1, 5, t, h));
}

static void testAht20Decode() {
  float t = 0.0f, h = 0.0f;
  const uint8_t good1[] = {0x08, 0x80, 0x00, 0x08, 0x00, 0x00, 0x51};
  CHECK(aht20DecodeBytes(good1, sizeof(good1), t, h));
  checkNear(t, 50.0f, 0.01f, "AHT20 temp 50");
  checkNear(h, 50.0f, 0.01f, "AHT20 RH 50");
  CHECK(aht20DecodeBytes(good1, t, h));
  checkNear(h, 50.0f, 0.01f, "AHT20 overload RH");

  const uint8_t good2[] = {0x08, 0x80, 0x00, 0x06, 0x66, 0x66, 0xB4};
  CHECK(aht20DecodeBytes(good2, sizeof(good2), t, h));
  checkNear(t, 30.0f, 0.01f, "AHT20 temp 30");
  checkNear(h, 50.0f, 0.01f, "AHT20 RH 50 #2");

  uint8_t badCrc[7];
  memcpy(badCrc, good1, sizeof(badCrc));
  badCrc[6] ^= 0x55;
  CHECK(!aht20DecodeBytes(badCrc, sizeof(badCrc), t, h));

  // Busy bit set with otherwise valid checksum.
  const uint8_t busy[] = {0x88, 0x80, 0x00, 0x08, 0x00, 0x00, 0xBD};
  CHECK(!aht20DecodeBytes(busy, sizeof(busy), t, h));
  CHECK(!aht20DecodeBytes(good1, 6, t, h));
}

struct FakeRelayPort : public CurtainRelayPort {
  bool openOn = false;
  bool closeOn = false;
  bool bothOnSeen = false;
  int openOnCount = 0;
  int closeOnCount = 0;
  std::vector<std::string> events;

  void writeOpenRelay(bool on) override {
    if (on && closeOn) bothOnSeen = true;
    if (on && !openOn) openOnCount++;
    openOn = on;
    events.push_back(on ? "O1" : "O0");
    if (openOn && closeOn) bothOnSeen = true;
  }

  void writeCloseRelay(bool on) override {
    if (on && openOn) bothOnSeen = true;
    if (on && !closeOn) closeOnCount++;
    closeOn = on;
    events.push_back(on ? "C1" : "C0");
    if (openOn && closeOn) bothOnSeen = true;
  }

  bool bothOff() const { return !openOn && !closeOn; }
};

static void testCurtainInterlockAndReversalDeadtime() {
  FakeRelayPort port;
  CurtainLogic logic;
  logic.begin(&port, 10, 0);  // 10 s full travel
  CHECK(port.bothOff());
  CHECK(logic.currentPosition() == 0);
  CHECK(logic.positionState() == CurtainLogic::STOPPED);

  logic.setTargetPosition(100, 0);
  logic.poll(0);
  CHECK(port.openOn && !port.closeOn);
  CHECK(logic.positionState() == CurtainLogic::GOING_TO_MAXIMUM);

  logic.poll(1000);
  CHECK(logic.currentPosition() == 10);

  // Reverse direction while opening: both relays off for a 350 ms dead-time.
  logic.setTargetPosition(0, 1000);
  CHECK(port.bothOff());
  CHECK(logic.state() == CurtainLogic::STATE_DEADTIME);
  CHECK(logic.positionState() == CurtainLogic::GOING_TO_MINIMUM);
  logic.poll(1349);
  CHECK(port.bothOff());
  CHECK(logic.state() == CurtainLogic::STATE_DEADTIME);
  logic.poll(1350);
  CHECK(!port.openOn && port.closeOn);
  CHECK(logic.state() == CurtainLogic::STATE_MOVING);
  CHECK(!port.bothOnSeen);

  // Low-level helper must always de-energize the opposite relay first.
  FakeRelayPort direct;
  CurtainLogic directLogic;
  directLogic.begin(&direct, 10, 0);
  directLogic.setMotorRelays(1);
  CHECK(direct.openOn && !direct.closeOn);
  direct.events.clear();
  directLogic.setMotorRelays(-1);
  CHECK(!direct.openOn && direct.closeOn);
  CHECK(!direct.bothOnSeen);
  CHECK(direct.events.size() == 2);
  if (direct.events.size() == 2) {
    CHECK(direct.events[0] == "O0");
    CHECK(direct.events[1] == "C1");
  }
  direct.events.clear();
  directLogic.setMotorRelays(1);
  CHECK(direct.openOn && !direct.closeOn);
  CHECK(!direct.bothOnSeen);
  CHECK(direct.events.size() == 2);
  if (direct.events.size() == 2) {
    CHECK(direct.events[0] == "C0");
    CHECK(direct.events[1] == "O1");
  }
}

static void testCurtainEndStopSettleAndIntermediateStop() {
  FakeRelayPort port;
  CurtainLogic logic;
  logic.begin(&port, 3, 0);  // 3 s full travel
  logic.setTargetPosition(100, 0);
  logic.poll(0);
  CHECK(port.openOn && !port.closeOn);
  logic.poll(1500);
  CHECK(logic.currentPosition() == 50);
  CHECK(logic.state() == CurtainLogic::STATE_MOVING);
  logic.poll(3000);
  CHECK(logic.currentPosition() == 100);
  CHECK(logic.state() == CurtainLogic::STATE_SETTLING);
  CHECK(port.openOn);  // end-stop settle margin keeps motor driven
  logic.poll(3499);
  CHECK(port.openOn);
  logic.poll(3500);
  CHECK(port.bothOff());
  CHECK(logic.state() == CurtainLogic::STATE_IDLE);
  CHECK(logic.positionState() == CurtainLogic::STOPPED);
  CHECK(logic.currentPosition() == 100);
  CHECK(logic.targetPosition() == 100);

  // Intermediate target stops immediately without the end-stop margin.
  FakeRelayPort port2;
  CurtainLogic logic2;
  logic2.begin(&port2, 10, 0);
  logic2.setTargetPosition(50, 0);
  logic2.poll(0);
  CHECK(port2.openOn);
  logic2.poll(5000);
  CHECK(logic2.currentPosition() == 50);
  CHECK(logic2.targetPosition() == 50);
  CHECK(logic2.state() == CurtainLogic::STATE_IDLE);
  CHECK(logic2.positionState() == CurtainLogic::STOPPED);
  CHECK(port2.bothOff());

  // Stopping mid-travel (web stop or TargetPosition == current interpolated %).
  FakeRelayPort port3;
  CurtainLogic logic3;
  logic3.begin(&port3, 10, 0);
  logic3.setTargetPosition(100, 0);
  logic3.poll(0);
  logic3.poll(2500);
  CHECK(logic3.currentPosition() == 25);
  logic3.setTargetPosition(25, 2500);  // equal to interpolated current position
  CHECK(port3.bothOff());
  CHECK(logic3.currentPosition() == 25);
  CHECK(logic3.targetPosition() == 25);
  CHECK(logic3.positionState() == CurtainLogic::STOPPED);
  CHECK(logic3.state() == CurtainLogic::STATE_IDLE);

  FakeRelayPort port4;
  CurtainLogic logic4;
  logic4.begin(&port4, 10, 100);
  logic4.setTargetPosition(0, 0);
  logic4.poll(0);
  logic4.poll(2500);
  CHECK(logic4.currentPosition() == 75);
  logic4.stop(2500);
  CHECK(port4.bothOff());
  CHECK(logic4.currentPosition() == 75);
  CHECK(logic4.targetPosition() == 75);
  CHECK(logic4.positionState() == CurtainLogic::STOPPED);
  CHECK(logic4.state() == CurtainLogic::STATE_IDLE);
}

static void testCurtainWallButtonSequence() {
  FakeRelayPort port;
  CurtainLogic logic;
  logic.begin(&port, 10, 0);

  logic.wallButton(0);  // stopped -> Open (100)
  logic.poll(0);
  CHECK(port.openOn && !port.closeOn);
  CHECK(logic.targetPosition() == 100);
  CHECK(logic.positionState() == CurtainLogic::GOING_TO_MAXIMUM);

  logic.poll(1000);  // 10%
  logic.wallButton(1000);  // moving -> Stop at interpolated position
  CHECK(port.bothOff());
  CHECK(logic.currentPosition() == 10);
  CHECK(logic.targetPosition() == 10);
  CHECK(logic.positionState() == CurtainLogic::STOPPED);
  CHECK(logic.state() == CurtainLogic::STATE_IDLE);

  // Next stopped press -> Close (0), with reversal dead-time from 1000 to 1350 ms.
  logic.wallButton(1100);
  CHECK(port.bothOff());
  CHECK(logic.state() == CurtainLogic::STATE_DEADTIME);
  CHECK(logic.targetPosition() == 0);
  logic.poll(1349);
  CHECK(port.bothOff());
  logic.poll(1350);
  CHECK(!port.openOn && port.closeOn);

  logic.poll(2000);
  logic.wallButton(2000);  // moving -> Stop
  CHECK(port.bothOff());
  CHECK(logic.positionState() == CurtainLogic::STOPPED);

  // Next stopped press -> Open (100) again, after reversal dead-time.
  logic.wallButton(2100);
  CHECK(port.bothOff());
  CHECK(logic.state() == CurtainLogic::STATE_DEADTIME);
  logic.poll(2349);
  CHECK(port.bothOff());
  logic.poll(2350);
  CHECK(port.openOn && !port.closeOn);
  CHECK(!port.bothOnSeen);
}

static void testCurtainRandomTransitionsNeverOverlap() {
  FakeRelayPort port;
  CurtainLogic logic;
  logic.begin(&port, 3, 50);
  uint32_t seed = 0x12345678UL;
  uint32_t now = 1;
  for (int step = 0; step < 5000; step++) {
    seed = seed * 1664525UL + 1013904223UL;
    now += (seed >> 24) % 200UL;
    int op = (int)((seed >> 16) % 10UL);
    if (op < 3) {
      logic.setTargetPosition((int)((seed >> 8) % 101UL), now);
    } else if (op == 3) {
      logic.stop(now);
    } else if (op == 4) {
      logic.wallButton(now);
    } else {
      logic.poll(now);
    }
    CHECK(!port.bothOnSeen);
    CHECK(!(port.openOn && port.closeOn));
    if (port.bothOnSeen) break;
  }
  CHECK(port.openOnCount > 0);
  CHECK(port.closeOnCount > 0);
}

static const char *BACKUP_SAMPLE_JSON =
    "{\"schema\":1,\"domusKitVersion\":\"0.3.0\",\"chip\":\"ESP32\","
    "\"setupCode\":\"12345678\",\"setupId\":\"A1B2\","
    "\"pairingData\":\"Accessory data:  QUJD\\nController data: REVG\\n\","
    "\"config\":{\"v\":1,\"deviceName\":\"ห้องนั่งเล่น\",\"hostName\":\"living-room\","
    "\"presetId\":\"custom\",\"statusLedPin\":-1,\"statusLedActiveLow\":false,"
    "\"controlBtnPin\":-1,\"sda\":-1,\"scl\":-1,\"recoverMin\":42,"
    "\"adminPassword\":\"pw123\",\"numChannels\":1,\"channels\":["
    "{\"enabled\":true,\"name\":\"ไฟทดสอบ\",\"type\":3,\"relayPin\":26,"
    "\"activeLow\":false,\"powerOnState\":2,\"buttonPin\":-1,\"buttonMode\":0}]}}";

static void testBackupJsonParsing() {
  AppBackupFields fields;
  char configOut[DK_APP_JSON_MAX];
  char pairingOut[512];
  char err[256];

  CHECK(appParseBackupJson(BACKUP_SAMPLE_JSON, fields, configOut, sizeof(configOut),
                           pairingOut, sizeof(pairingOut), err, sizeof(err)));
  CHECK(fields.hasConfig);
  CHECK(fields.hasSchema && fields.schema == 1);
  CHECK(fields.restorePairing == true);
  CHECK(fields.hasPairingData);
  CHECK(fields.hasSetupCode && strcmp(fields.setupCode, "12345678") == 0);
  CHECK(fields.hasSetupId && strcmp(fields.setupId, "A1B2") == 0);
  CHECK(strcmp(pairingOut, "Accessory data:  QUJD\nController data: REVG\n") == 0);
  CHECK(configOut[0] == '{');
  CHECK(contains(configOut, "\"adminPassword\":\"pw123\""));
  CHECK(contains(configOut, "ห้องนั่งเล่น"));

  AppConfig parsed;
  parsed.setDefaults();
  bool pwdUpdated = false;
  CHECK(parsed.fromJson(configOut, &pwdUpdated, err, sizeof(err)));
  CHECK(pwdUpdated);
  CHECK(parsed.validate(err, sizeof(err)));
  CHECK(parsed.autoRecoverMin == 42);
  CHECK(strcmp(parsed.adminPassword, "pw123") == 0);
  CHECK(strcmp(parsed.deviceName, "ห้องนั่งเล่น") == 0);
  CHECK(parsed.channels[0].type == 3);
  CHECK(parsed.channels[0].relayPin == 26);

  // restorePairing=false and unknown fields are accepted.
  const char *falseJson =
      "{\"schema\":1,\"restorePairing\":false,\"extra\":{\"a\":[1,2,true]},"
      "\"pairingData\":\"\",\"config\":{\"deviceName\":\"X\",\"hostName\":\"x\"}}";
  AppBackupFields fields2;
  CHECK(appParseBackupJson(falseJson, fields2, configOut, sizeof(configOut),
                           pairingOut, sizeof(pairingOut), err, sizeof(err)));
  CHECK(fields2.restorePairing == false);
  CHECK(!fields2.hasPairingData);
  CHECK(!fields2.hasSetupCode);
  CHECK(!fields2.hasSetupId);
  CHECK(strcmp(pairingOut, "") == 0);

  // Rejections: missing config, wrong schema, invalid setup code/ID, overflow.
  const char *noConfig = "{\"schema\":1,\"setupCode\":\"12345678\"}";
  AppBackupFields bad;
  CHECK(!appParseBackupJson(noConfig, bad, configOut, sizeof(configOut),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));
  CHECK(contains(err, "config"));

  const char *badSchema =
      "{\"schema\":2,\"config\":{\"deviceName\":\"A\",\"hostName\":\"a\"}}";
  CHECK(!appParseBackupJson(badSchema, bad, configOut, sizeof(configOut),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));

  const char *badCode =
      "{\"schema\":1,\"setupCode\":\"1234\",\"config\":{\"deviceName\":\"A\",\"hostName\":\"a\"}}";
  CHECK(!appParseBackupJson(badCode, bad, configOut, sizeof(configOut),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));

  const char *badId =
      "{\"schema\":1,\"setupId\":\"a1b2\",\"config\":{\"deviceName\":\"A\",\"hostName\":\"a\"}}";
  CHECK(!appParseBackupJson(badId, bad, configOut, sizeof(configOut),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));

  const char *trailing =
      "{\"schema\":1,\"config\":{\"deviceName\":\"A\",\"hostName\":\"a\"}} garbage";
  CHECK(!appParseBackupJson(trailing, bad, configOut, sizeof(configOut),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));

  char tiny[8];
  CHECK(!appParseBackupJson(BACKUP_SAMPLE_JSON, bad, tiny, sizeof(tiny),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));
  CHECK(!appParseBackupJson(BACKUP_SAMPLE_JSON, bad, configOut, sizeof(configOut),
                            tiny, sizeof(tiny), err, sizeof(err)));
  CHECK(!appParseBackupJson(NULL, bad, configOut, sizeof(configOut),
                            pairingOut, sizeof(pairingOut), err, sizeof(err)));
}

static void testHsAlarm() {
  // Default constructor: stopped, zero delay, never expires.
  g_fakeMillis = 0x00001000UL;
  HS_Alarm a;
  CHECK(!a.isStarted());
  CHECK(a.getDelayTime() == 0);
  CHECK(a.getRemainingTime() == 0);
  CHECK(!a.expired());
  CHECK(!a.isStarted());

  // Preset constructor: started with delay; expires once at the exact deadline.
  g_fakeMillis = 1000;
  HS_Alarm b(500);
  CHECK(b.isStarted());
  CHECK(b.getDelayTime() == 500);
  CHECK(b.getRemainingTime() == 500);
  g_fakeMillis = 1000 + 499;
  CHECK(b.getRemainingTime() == 1);
  CHECK(!b.expired());
  CHECK(b.isStarted());
  g_fakeMillis = 1000 + 500;
  CHECK(b.expired());
  CHECK(!b.isStarted());
  CHECK(b.getRemainingTime() == 0);
  CHECK(!b.expired());  // one-shot expiry

  // Preset constructor with _start=false: set() stores delay without starting.
  g_fakeMillis = 2000;
  HS_Alarm c(2500, false);
  CHECK(!c.isStarted());
  CHECK(c.getDelayTime() == 2500);
  CHECK(c.getRemainingTime() == 0);
  g_fakeMillis = 9999;
  CHECK(!c.expired());
  c.start();  // start() reuses the previously set delay from the current millis()
  CHECK(c.isStarted());
  CHECK(c.getRemainingTime() == 2500);
  g_fakeMillis = 9999 + 2499;
  CHECK(!c.expired());
  g_fakeMillis = 9999 + 2500;
  CHECK(c.expired());

  // stop() prevents expiry; start(dTime) replaces delay; set() stops; start() restarts.
  g_fakeMillis = 10000;
  HS_Alarm d;
  d.start(100);
  g_fakeMillis = 10050;
  CHECK(d.getRemainingTime() == 50);
  d.stop();
  CHECK(!d.isStarted());
  CHECK(d.getRemainingTime() == 0);
  g_fakeMillis = 20000;
  CHECK(!d.expired());
  CHECK(!d.isStarted());
  d.start(300);
  CHECK(d.isStarted());
  CHECK(d.getDelayTime() == 300);
  CHECK(d.getRemainingTime() == 300);
  g_fakeMillis = 20000 + 100;
  d.start();
  CHECK(d.getRemainingTime() == 300);
  d.set(75);
  CHECK(!d.isStarted());
  CHECK(d.getDelayTime() == 75);
  CHECK(d.getRemainingTime() == 0);
  g_fakeMillis = 50000;
  CHECK(!d.expired());
  d.start();
  CHECK(d.getRemainingTime() == 75);
  g_fakeMillis = 50000 + 74;
  CHECK(!d.expired());
  g_fakeMillis = 50000 + 75;
  CHECK(d.expired());

  // 32-bit millis() rollover: 0xFFFFFFF0 -> 0x00000020 is 48 ms elapsed.
  g_fakeMillis = 0xFFFFFFF0UL;
  HS_Alarm w(64);
  CHECK(w.isStarted());
  CHECK(w.getDelayTime() == 64);
  CHECK(w.getRemainingTime() == 64);
  g_fakeMillis = 0x00000020UL;
  CHECK(!w.expired());
  CHECK(w.isStarted());
  CHECK(w.getRemainingTime() == 16);
  g_fakeMillis = 0x0000002FUL;  // 63 ms elapsed across rollover
  CHECK(!w.expired());
  CHECK(w.getRemainingTime() == 1);
  g_fakeMillis = 0x00000030UL;  // 64 ms elapsed across rollover
  CHECK(w.expired());
  CHECK(!w.isStarted());
  CHECK(w.getRemainingTime() == 0);

  // Expiry exactly at 0x00000020 after a 48 ms delay spanning rollover.
  g_fakeMillis = 0xFFFFFFF0UL;
  HS_Alarm w2(48);
  CHECK(!w2.expired());
  g_fakeMillis = 0x00000020UL;
  CHECK(w2.expired());

  // A stopped alarm across rollover never expires.
  g_fakeMillis = 0xFFFFFFF0UL;
  HS_Alarm w3(10, false);
  g_fakeMillis = 0x00000020UL;
  CHECK(!w3.expired());
}

int main() {
  testHsAlarm();
  testV030BackwardCompatibility();
  testAllChannelTypesRoundTrip();
  testFourThaiChannelsCompactJson();
  testGpioValidator();
  testCrcFunctions();
  testDhtDecode();
  testDs18b20Decode();
  testSht3xDecode();
  testAht20Decode();
  testCurtainInterlockAndReversalDeadtime();
  testCurtainEndStopSettleAndIntermediateStop();
  testCurtainWallButtonSequence();
  testCurtainRandomTransitionsNeverOverlap();
  testBackupJsonParsing();

  printf("\n%d checks, %d failures\n", g_checks, g_failures);
  if (g_failures != 0) {
    printf("RESULT: FAIL\n");
    return 1;
  }
  printf("RESULT: PASS\n");
  return 0;
}
