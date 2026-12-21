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

///////////////////////////////////////////////////////////////////////////////
// DomusKitApp - No-Code Universal HomeKit Firmware (v1)
//
//  * HAP TCP server on port 1201 (advertised automatically via mDNS _hap._tcp)
//  * Local Web Dashboard / OTA on port 80 (http://<device-ip>/)
//  * Improv Wi-Fi Serial v1 on USB Serial (ESP Web Tools) + DomusKit CLI
//  * Persistent no-code GPIO/channel config in NVS namespace "dk_app"
//  * Browser HTTP Web OTA with Magic Cookie verification + Auto-Rollback
///////////////////////////////////////////////////////////////////////////////

#include <WiFi.h>
#include <WebServer.h>
#include <DomusKit.h>
#include "SpanRollback.h"
#include "AppConfig.h"
#include "AppDevices.h"
#include "AppSensors.h"
#include "ImprovSerial.h"
#include "AppWebUI.h"

WebServer webServer(80);
AppConfig appCfg;
AppChannelControl *appChannelServices[DK_APP_MAX_CHANNELS] = {
  nullptr, nullptr, nullptr, nullptr
};
ImprovSerial improvSerial;

static bool sketchValidated = false;
static bool autoApLaunched = false;
static uint32_t autoRecoverDisconnectSinceMs = 0;

void setup() {
  Serial.begin(115200);

  // Load configuration from NVS ("dk_app"). Invalid/corrupt data falls back
  // to chip-specific built-in defaults (a working 1-channel Switch).
  bool loaded = appCfg.load();
  char err[192];
  if (!loaded) {
    appCfg.setDefaults();
    if (!appCfg.validate(err, sizeof(err))) {
      appCfg.setDefaults();
    }
    appCfg.save();
  } else if (!appCfg.validate(err, sizeof(err))) {
    LOG0("\n[Config] Stored config invalid: %s\n", err);
    appCfg.setDefaults();
    appCfg.save();
  }

  bool configDirty = appCfg.loadDirty();

  // DomusKit core setup
  domusKit.setPortNum(1201);              // HAP TCP server on port 1201
  domusKit.setNvsSaveDelay(2000);         // coalesce slider NVS writes (2 s debounce)
  domusKit.setSerialInputDisable(true);   // ImprovSerial owns Serial input
  domusKit.enableAutoSetupCode(true);     // unique per-device Setup Code + Setup ID
  domusKit.enableWatchdog(30);            // auto-reboot if firmware hangs
  domusKit.enableOTA(appCfg.adminPassword[0] ? appCfg.adminPassword : "domuskit-ota", true);
  domusKit.enableWebLog(30, "pool.ntp.org", "UTC-7", "hap-log");
  domusKit.setStatusCallback([](HS_STATUS status) {
    WebUI::handleStatusChange(status);
  });

  // Optional status LED (active-high or active-low) and control button
  if (appCfg.statusLedPin >= 0) {
    domusKit.setStatusDevice(new InvertedLED((int)appCfg.statusLedPin, appCfg.statusLedActiveLow));
  }
  if (appCfg.controlBtnPin >= 0) {
    domusKit.setControlPin((uint8_t)appCfg.controlBtnPin);
  }

  // Force HomeKit configuration number increment after a Web config change
  // so controllers re-read the rebuilt accessory database.
  if (configDirty) {
    domusKit.forceNewConfigNumber();
    appCfg.setDirty(false);
  }

  domusKit.begin(appCategoryForConfig(appCfg),
                 appCfg.deviceName,
                 appCfg.hostName,
                 appChipModelName());

  // Build HAP accessory database from the saved channel config
  buildAccessories(appCfg);

  // USB Improv Wi-Fi Serial (also forwards normal serial CLI lines) and Web UI
  improvSerial.begin();
  WebUI::init();

  LOG0("\nDomusKitApp ready: %s (%s)\n", appCfg.deviceName, appChipName());
}

void loop() {
  // Cooperative single-thread loop (no polling task / race conditions):
  // ImprovSerial consumes Serial first, then HTTP Web UI, then DomusKit HAP.
  improvSerial.poll();
  webServer.handleClient();
  domusKit.poll();
  WebUI::pollPending();
  pollAllChannels();

  // Smart Auto-Recover: if the device has Wi-Fi credentials but stays offline
  // longer than autoRecoverMin, flush pending NVS writes and reboot.
  if (appCfg.autoRecoverMin > 0) {
    HS_STATUS st = domusKit.getStatus().first;
    bool wifiProvisioned = (st != HS_WIFI_NEEDED && st != HS_AP_STARTED &&
                            st != HS_AP_CONNECTED && st < HS_ENTERING_CONFIG_MODE);
    if (WiFi.status() == WL_CONNECTED) {
      autoRecoverDisconnectSinceMs = 0;
    } else if (wifiProvisioned) {
      if (autoRecoverDisconnectSinceMs == 0) {
        autoRecoverDisconnectSinceMs = millis();
        if (autoRecoverDisconnectSinceMs == 0) autoRecoverDisconnectSinceMs = 1;
      }
      if ((uint32_t)(millis() - autoRecoverDisconnectSinceMs) >=
          (uint32_t)appCfg.autoRecoverMin * 60000UL) {
        LOG0("\n[AutoRecover] Wi-Fi offline timeout reached; flushing NVS and rebooting\n");
        autoRecoverDisconnectSinceMs = 0;
        domusKit.flushNvs();
        domusKit.processSerialCommand("R");
      }
    } else {
      autoRecoverDisconnectSinceMs = 0;
    }
  } else {
    autoRecoverDisconnectSinceMs = 0;
  }

  // Unprovisioned first boot: wait 8 s for Chrome Web Flasher / Improv Serial.
  // If no valid Improv packet arrives (e.g. USB wall charger), fall back to the
  // standalone DomusKit-Setup Captive Portal AP for phone setup.
  if (!autoApLaunched && millis() > 8000UL &&
      domusKit.getStatus().first == HS_WIFI_NEEDED &&
      !improvSerial.hasActivity()) {
    autoApLaunched = true;
    LOG0("\n[Setup] No USB Improv activity after 8 s. Starting Captive Portal AP...\n");
    WebUI::stopServer();
    domusKit.processSerialCommand("A");
  }

  // Auto-Rollback safety: mark this OTA slot valid only after 10 s of healthy
  // execution. A boot-looping firmware never reaches this point and the
  // bootloader automatically rolls back to the previous working firmware.
  if (!sketchValidated && millis() > 10000UL) {
    domusKit.markSketchOK();
    sketchValidated = true;
  }
}
