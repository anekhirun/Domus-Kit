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
// all 11 channel types, GPIO safety rules) and AppSensors pure decoders.
//
// Build (MinGW g++):
//   g++ -std=c++17 -DDK_HOST_TEST -DCONFIG_IDF_TARGET_ESP32 -Wall -Wextra
//       -Itools/v040_tests/stubs -Ifirmware/DomusKitApp
//       tools/v040_tests/test_v040.cpp -o test_v040.exe

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "AppConfig.h"
#include "AppSensors.h"

static int g_checks = 0;
static int g_failures = 0;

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

int main() {
  testV030BackwardCompatibility();
  testAllChannelTypesRoundTrip();
  testFourThaiChannelsCompactJson();
  testGpioValidator();
  testCrcFunctions();
  testDhtDecode();
  testDs18b20Decode();
  testSht3xDecode();
  testAht20Decode();

  printf("\n%d checks, %d failures\n", g_checks, g_failures);
  if (g_failures != 0) {
    printf("RESULT: FAIL\n");
    return 1;
  }
  printf("RESULT: PASS\n");
  return 0;
}
