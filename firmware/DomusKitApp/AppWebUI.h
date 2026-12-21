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

// DomusKitApp - bilingual mobile/desktop web dashboard, printable QR sticker,
// no-code hardware configuration, live control API and streaming HTTP OTA.

#pragma once

#include <Arduino.h>
#include <WebServer.h>
#include <Update.h>
#include <WiFi.h>
#include <sodium.h>
#include <esp_app_format.h>
#include <DomusKit.h>
#include "AppConfig.h"
#include "AppBackup.h"
#include "AppDevices.h"

extern WebServer webServer;
extern AppConfig appCfg;

namespace WebUI {

enum PendingAction : uint8_t {
  PENDING_NONE = 0,
  PENDING_REBOOT,
  PENDING_FACTORY_RESET,
  PENDING_START_AP
};

static PendingAction pendingAction = PENDING_NONE;
static uint32_t pendingAt = 0;
static bool webServerRunning = false;
static bool apPortalActive = false;

enum OtaErrorCode : uint8_t {
  OTA_OK = 0,
  OTA_ERR_AUTH,
  OTA_ERR_MAGIC,
  OTA_ERR_NOFILE,
  OTA_ERR_BEGIN,
  OTA_ERR_WRITE,
  OTA_ERR_END,
  OTA_ERR_ABORTED
};

static constexpr size_t OTA_MAGIC_OFFSET =
    sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t) + sizeof(esp_app_desc_t);
static constexpr size_t OTA_PREFIX_LEN = OTA_MAGIC_OFFSET + sizeof(SpanPartition);

static bool otaAuthorized = false;
static bool otaUpdateBegun = false;
static bool otaMagicChecked = false;
static bool otaUploadOk = false;
static bool otaReceived = false;
static OtaErrorCode otaErr = OTA_OK;
static uint8_t otaPrefix[OTA_PREFIX_LEN];
static size_t otaPrefixLen = 0;

static const char OTA_MAGIC_PADDED[sizeof(SpanPartition)] = DOMUSKIT_MAGIC_COOKIE;
static const char OTA_BAD_FILE_MSG[] =
    "ไฟล์ไม่ถูกต้อง กรุณาเลือกไฟล์ .ota.bin ของ DomusKit (ห้ามใช้ไฟล์ .factory.bin) / "
    "Invalid firmware image. Please upload a DomusKit .ota.bin file (not .factory.bin).";

static void resetOtaState() {
  if (otaUpdateBegun) {
    Update.abort();
  }
  otaAuthorized = false;
  otaUpdateBegun = false;
  otaMagicChecked = false;
  otaUploadOk = false;
  otaReceived = false;
  otaErr = OTA_OK;
  otaPrefixLen = 0;
}

static void scheduleAction(PendingAction action, uint32_t delayMs) {
  pendingAction = action;
  pendingAt = millis() + delayMs;
}

static void sendJson(int code, const String &payload) {
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(code, "application/json; charset=utf-8", payload);
}

static String errorJson(const char *code, const char *message) {
  String s;
  s.reserve(strlen(code) + strlen(message) + 48);
  s += "{\"ok\":false,\"error\":\"";
  s += code;
  s += "\",\"message\":\"";
  s += Utils::escapeJSONString(message);
  s += "\"}";
  return s;
}

////////////////////////////////////////////////////////////////////////
// Authentication helpers

static bool passwordMatches(const char *provided) {
  if (appCfg.adminPassword[0] == '\0') return true;
  const char *p = provided ? provided : "";
  uint8_t a[33] = {0};
  uint8_t b[33] = {0};
  size_t plen = strlen(p);
  size_t elen = strlen(appCfg.adminPassword);
  memcpy(a, p, plen < 32 ? plen : 32);
  memcpy(b, appCfg.adminPassword, elen < 32 ? elen : 32);
  bool same = (sodium_memcmp(a, b, sizeof(a)) == 0);
  return same && (plen == elen) && (plen <= 32);
}

static bool getJsonStringField(const char *json, const char *field, char *out, size_t outCap) {
  if (!json || !field || !out || outCap == 0) return false;
  AppJsonCursor c(json);
  if (!c.consume('{')) return false;
  char key[32];
  c.ws();
  if (c.peek('}')) return false;
  for (;;) {
    bool overflow = false;
    if (!c.parseString(key, sizeof(key), &overflow) || overflow) return false;
    if (!c.consume(':')) return false;
    if (!strcmp(key, field)) {
      c.ws();
      if (*c.p != '"') return false;
      overflow = false;
      return c.parseString(out, outCap, &overflow) && !overflow;
    }
    if (!c.skipValue()) return false;
    c.ws();
    if (c.peek(',')) {
      c.next();
      continue;
    }
    if (c.peek('}')) return false;
    return false;
  }
}

static String providedPassword(const String &body) {
  String pwd = webServer.header("X-Admin-Password");
  if (pwd.length() == 0 && webServer.hasArg("pwd")) {
    pwd = webServer.arg("pwd");
  }
  if (pwd.length() == 0 && body.length() > 0) {
    char buf[40];
    if (getJsonStringField(body.c_str(), "pwd", buf, sizeof(buf))) {
      pwd = buf;
    } else if (getJsonStringField(body.c_str(), "currentPassword", buf, sizeof(buf))) {
      pwd = buf;
    } else if (getJsonStringField(body.c_str(), "password", buf, sizeof(buf))) {
      pwd = buf;
    }
  }
  return pwd;
}

////////////////////////////////////////////////////////////////////////
// Handlers

static const char MAIN_PAGE[] PROGMEM = R"DKHTML(<!doctype html>
<html lang="th">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>DomusKit</title>
<style>
*{box-sizing:border-box}
html,body{margin:0;padding:0}
body{font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,'Noto Sans Thai','Leelawadee UI',Tahoma,sans-serif;background:linear-gradient(160deg,#eef2ff 0%,#f8fafc 42%,#ecfeff 100%);min-height:100vh;color:#0f172a;font-size:15px;line-height:1.45}
.wrap{max-width:760px;margin:0 auto;padding:18px 14px 40px}
.top{display:flex;align-items:center;justify-content:space-between;gap:10px;margin-bottom:16px}
.brand{display:flex;align-items:center;gap:11px}
.logo{width:42px;height:42px;border-radius:13px;background:linear-gradient(135deg,#2563eb,#06b6d4);display:flex;align-items:center;justify-content:center;color:#fff;font-weight:900;font-size:22px;box-shadow:0 8px 20px rgba(37,99,235,.28)}
.title{font-size:20px;font-weight:900;letter-spacing:-.02em;line-height:1.1}
.sub{font-size:12px;color:#64748b;font-weight:600;margin-top:2px}
.lang{display:flex;gap:2px;align-items:center;background:#fff;border:1px solid #e2e8f0;border-radius:999px;padding:4px;font-size:13px;color:#94a3b8;box-shadow:0 4px 12px rgba(15,23,42,.05)}
.lang button{border:0;background:transparent;color:#64748b;font:inherit;font-weight:700;padding:5px 11px;border-radius:999px;cursor:pointer}
.lang button.on{background:#2563eb;color:#fff}
.card{background:rgba(255,255,255,.94);border:1px solid #e2e8f0;border-radius:20px;box-shadow:0 12px 30px rgba(15,23,42,.07);padding:18px;margin-bottom:14px}
h2{font-size:17px;margin:0 0 13px;letter-spacing:-.01em;display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap}
.card-head{display:flex;align-items:center;justify-content:space-between;gap:8px;margin-bottom:12px;flex-wrap:wrap}
.card-head h2{margin:0}
.badge{display:inline-flex;align-items:center;border-radius:999px;padding:4px 10px;font-size:12px;font-weight:800;background:#f1f5f9;color:#475569;white-space:nowrap}
.badge.ok{background:#dcfce7;color:#166534}
.badge.warn{background:#fef3c7;color:#92400e}
.badge.info{background:#dbeafe;color:#1e40af}
label{display:block;font-size:12.5px;font-weight:700;color:#334155;margin:8px 0 5px}
input,select{width:100%;font-size:15px;padding:10px 12px;border:1px solid #cbd5e1;border-radius:11px;background:#fff;color:#0f172a;outline:none;font-family:inherit}
input[type=checkbox]{width:auto;padding:0;margin:0 6px 0 0;vertical-align:middle;accent-color:#2563eb}
input[type=color]{width:42px;height:36px;padding:2px;border-radius:10px;cursor:pointer;flex:0 0 auto}
input:focus,select:focus{border-color:#2563eb;box-shadow:0 0 0 3px rgba(37,99,235,.15)}
label.check{display:flex;align-items:center;margin-top:27px;font-size:13px;font-weight:600;color:#334155}
label.check.inline{margin:0;font-weight:600}
label.field{min-width:0}
.grid2{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:10px 12px}
.grid2 label{min-width:0}
.hint{font-size:12px;color:#64748b;line-height:1.45;margin-top:8px}
.btn{display:inline-flex;align-items:center;justify-content:center;gap:6px;border:0;border-radius:12px;font:inherit;font-weight:800;font-size:14px;padding:12px 16px;cursor:pointer;background:#2563eb;color:#fff;text-decoration:none;box-shadow:0 6px 16px rgba(37,99,235,.22);transition:transform .05s ease,filter .15s ease}
.btn:hover{filter:brightness(1.04)}
.btn:active{transform:translateY(1px)}
.btn:disabled{opacity:.55;cursor:not-allowed}
.btn.secondary{background:#f8fafc;color:#0f172a;border:1px solid #e2e8f0;box-shadow:none}
.btn.danger{color:#b91c1c;border-color:#fecaca;background:#fff5f5}
.btn.small{padding:9px 12px;font-size:13px}
.btnrow{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px;align-items:center}
.stats{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;margin-top:12px}
.stat{background:#f8fafc;border:1px solid #e2e8f0;border-radius:12px;padding:9px 11px;display:flex;flex-direction:column;gap:2px;min-width:0}
.stat .k{font-size:11px;color:#64748b;font-weight:700;letter-spacing:.01em}
.stat .v{font-size:13px;font-weight:700;overflow-wrap:anywhere}
.channels{display:flex;flex-direction:column;gap:9px}
.livech{display:flex;align-items:center;justify-content:space-between;gap:10px;background:#f8fafc;border:1px solid #e2e8f0;border-radius:14px;padding:10px 12px;flex-wrap:wrap}
.liveinfo{min-width:120px;flex:1}
.lname{font-weight:800;font-size:15px;overflow-wrap:anywhere}
.ltype{font-size:11.5px;color:#64748b;font-weight:600}
.livectrl{display:flex;align-items:center;gap:8px;flex-wrap:wrap;justify-content:flex-end}
.toggle{border:0;border-radius:999px;font:inherit;font-weight:800;font-size:12.5px;padding:7px 13px;min-width:58px;cursor:pointer;color:#fff;background:#16a34a}
.toggle.off{background:#64748b}
.toggle.mid{background:#d97706}
.chslider{width:120px;padding:0;border:0;background:transparent;accent-color:#2563eb}
.pct{font-size:12px;font-weight:800;color:#475569;min-width:36px;text-align:right;font-variant-numeric:tabular-nums}
.sensorval{font-size:14px;font-weight:800;color:#0f172a;font-variant-numeric:tabular-nums}
.dot{width:11px;height:11px;border-radius:50%;display:inline-block;flex:0 0 auto}
.dot.ok{background:#16a34a;box-shadow:0 0 0 3px rgba(22,163,74,.15)}
.dot.err{background:#dc2626;box-shadow:0 0 0 3px rgba(220,38,38,.15)}
.empty{color:#64748b;font-size:13px;padding:8px 2px}
.pairgrid{display:grid;grid-template-columns:190px 1fr;gap:16px;align-items:center}
.qrbox{width:190px;height:190px;border:1px solid #e2e8f0;border-radius:16px;background:#fff;display:flex;align-items:center;justify-content:center;padding:8px;overflow:hidden}
.qrbox svg{width:100%;height:100%;display:block}
.qrph{font-size:12px;color:#64748b;text-align:center;padding:8px}
.qrbox svg{width:100%;height:100%}
.deviceName{font-size:18px;font-weight:900;line-height:1.25;overflow-wrap:anywhere}
.code{font-size:29px;font-weight:900;letter-spacing:3px;margin:7px 0 3px;font-variant-numeric:tabular-nums}
.meta{font-size:12.5px;color:#475569;margin-bottom:2px}
.chcard{border:1px solid #e2e8f0;border-radius:14px;padding:12px;margin-top:10px;background:#fbfdff}
.chhead{display:flex;align-items:center;justify-content:space-between;gap:8px;margin-bottom:2px;font-size:13.5px;flex-wrap:wrap}
.chhead label.check{margin-top:0}
.msg{font-size:13px;margin-top:10px;min-height:18px;overflow-wrap:anywhere}
.msg.ok{color:#166534;font-weight:700}
.msg.err{color:#b91c1c;font-weight:700}
.toast{position:fixed;left:50%;bottom:22px;transform:translate(-50%,20px);background:#0f172a;color:#fff;padding:11px 16px;border-radius:12px;font-size:13px;font-weight:700;max-width:90vw;text-align:center;opacity:0;pointer-events:none;transition:opacity .2s,transform .2s;z-index:99;box-shadow:0 10px 30px rgba(15,23,42,.3)}
.toast.show{opacity:1;transform:translate(-50%,0)}
.toast.err{background:#b91c1c}
.progress{height:10px;background:#e2e8f0;border-radius:999px;overflow:hidden;margin-top:10px}
.progress>div{height:100%;width:0;background:linear-gradient(90deg,#2563eb,#06b6d4);border-radius:999px;transition:width .15s ease}
.footer{text-align:center;font-size:11.5px;color:#64748b;padding:4px 0 10px}
details.card>summary{cursor:pointer;font-size:17px;font-weight:800;letter-spacing:-.01em;list-style:none;display:flex;align-items:center;justify-content:space-between;gap:8px}
details.card>summary::-webkit-details-marker{display:none}
details.card>summary::after{content:'▾';font-size:14px;color:#64748b;transition:transform .15s ease}
details.card[open]>summary::after{transform:rotate(180deg)}
.logs{margin-top:10px;border:1px solid #e2e8f0;border-radius:12px;background:#f8fafc;max-height:260px;overflow:auto;padding:6px}
.logrow{display:flex;gap:8px;padding:5px 6px;border-bottom:1px solid #e8edf5;font-size:12px;align-items:flex-start}
.logrow:last-child{border-bottom:0}
.logt{color:#64748b;font-weight:700;white-space:nowrap;font-variant-numeric:tabular-nums}
.logm{color:#1e293b;white-space:pre-wrap;overflow-wrap:anywhere;font-family:ui-monospace,SFMono-Regular,Consolas,monospace}
.otabox{border-top:1px solid #e2e8f0;margin-top:14px;padding-top:12px}
.onlinerow{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap;margin-top:8px}
.lang-th .en{display:none!important}
.lang-en .th{display:none!important}
@media (max-width:560px){.pairgrid{grid-template-columns:1fr;justify-items:center;text-align:center}.pairgrid .pairinfo{width:100%}.grid2{grid-template-columns:1fr}label.check{margin-top:4px}.stats{grid-template-columns:1fr}.wrap{padding:14px 10px 30px}.chslider{width:96px}.livectrl{justify-content:flex-start}}
</style>
</head>
<body class="lang-th">
<div class="wrap">
  <header class="top">
    <div class="brand">
      <div class="logo">D</div>
      <div>
        <div class="title">DomusKit</div>
        <div class="sub"><span id="chipBadge">ESP32</span> · FW <span id="fwBadge">-</span></div>
      </div>
    </div>
    <div class="lang">
      <button id="btnTh" type="button" onclick="setLang('th')">ไทย</button>
      <button id="btnEn" type="button" onclick="setLang('en')">EN</button>
    </div>
  </header>

  <div id="toast" class="toast"></div>

  <section class="card">
    <div class="card-head">
      <h2><span class="th">ควบคุมและสถานะ</span><span class="en">Control &amp; Status</span></h2>
      <span id="pairBadge" class="badge">-</span>
    </div>
    <div class="channels" id="liveChannels"><div class="empty"><span class="th">กำลังโหลด...</span><span class="en">Loading...</span></div></div>
    <div class="stats">
      <div class="stat"><span class="k">Wi-Fi</span><span class="v" id="stWifi">-</span></div>
      <div class="stat"><span class="k"><span class="th">ที่อยู่ IP</span><span class="en">IP address</span></span><span class="v" id="stIp">-</span></div>
      <div class="stat"><span class="k"><span class="th">เวลาเปิดเครื่อง</span><span class="en">Uptime</span></span><span class="v" id="stUp">-</span></div>
      <div class="stat"><span class="k"><span class="th">หน่วยความจำว่าง</span><span class="en">Free heap</span></span><span class="v" id="stHeap">-</span></div>
      <div class="stat" style="grid-column:1/-1"><span class="k">HomeKit</span><span class="v" id="stPair">-</span></div>
    </div>
    <div class="btnrow">
      <button class="btn secondary" type="button" onclick="pairWindow()">
        <span class="th">แชร์เข้าแอปอื่น (เปิดหน้าต่างจับคู่ 3 นาที)</span>
        <span class="en">Open Pairing Window (3 min)</span>
      </button>
    </div>
  </section>

  <section class="card">
    <h2><span class="th">จับคู่กับ Apple Home</span><span class="en">Pair with Apple Home</span></h2>
    <div class="pairgrid">
      <div class="qrbox" id="qrBox"><div class="qrph"><span class="th">กำลังสร้าง QR...</span><span class="en">Generating QR...</span></div></div>
      <div class="pairinfo">
        <div class="deviceName" id="qrDevName">-</div>
        <div class="hint">
          <span class="th">สแกน QR ด้วยแอป Home หรือกรอกโค้ด 8 หลัก</span>
          <span class="en">Scan with the Home app or enter the 8-digit code</span>
        </div>
        <div class="code" id="qrCode">---</div>
        <div class="meta"><span class="th">Setup ID</span><span class="en">Setup ID</span>: <b id="qrId">----</b></div>
        <div class="btnrow">
          <a class="btn" id="printLink" href="/qr" target="_blank" rel="noopener">
            <span class="th">พิมพ์สติกเกอร์ QR</span><span class="en">Print QR Label</span>
          </a>
        </div>
      </div>
    </div>
  </section>

  <section class="card">
    <h2><span class="th">รหัสผ่านผู้ดูแล / OTA</span><span class="en">Admin / OTA Password</span></h2>
    <label><span class="th">รหัสผ่านปัจจุบัน (ใช้ยืนยันการบันทึก, OTA, สำรองข้อมูล และคำสั่งสำคัญ)</span><span class="en">Current password (used for config save, OTA, backup and protected actions)</span></label>
    <input id="adminPwd" type="password" maxlength="32" autocomplete="off" placeholder="domuskit-ota">
    <div class="hint" id="pwdState"><span class="th">ค่าเริ่มต้นจากโรงงาน: domuskit-ota</span><span class="en">Factory default: domuskit-ota</span></div>
    <div class="btnrow">
      <button class="btn secondary small" id="pwdBtn" type="button" onclick="showPwd()"><span class="th">แสดง</span><span class="en">Show</span></button>
      <button class="btn secondary small" type="button" onclick="doAction('unpair')">
        <span class="th">ล้างการจับคู่ HomeKit (Unpair)</span><span class="en">Unpair HomeKit</span>
      </button>
      <button class="btn secondary small" type="button" onclick="doAction('start_ap')">
        <span class="th">เปิด Captive Portal (Setup AP)</span><span class="en">Start Captive Portal (Setup AP)</span>
      </button>
      <button class="btn danger small" type="button" onclick="doAction('factory_reset')">
        <span class="th">Factory Reset</span><span class="en">Factory Reset</span>
      </button>
    </div>
  </section>

  <section class="card">
    <h2><span class="th">ตั้งค่าฮาร์ดแวร์ (No-Code)</span><span class="en">Hardware Configuration (No-Code)</span></h2>
    <div class="hint">
      <span class="th">เลือกเทมเพลตบอร์ดที่เหมาะสมกับชิปของคุณ แล้วแก้ไขขา GPIO ได้ตามต้องการ ฟิลด์จะเปลี่ยนตามประเภทช่องที่เลือก</span>
      <span class="en">Pick a board preset suitable for your chip, then adjust GPIO pins if needed. Fields adapt to the selected channel type</span>
    </div>
    <label><span class="th">เทมเพลตบอร์ด (Preset)</span><span class="en">Board Preset Template</span></label>
    <select id="presetSel" onchange="applyPreset()">
      <option value="esp32_devkit">ESP32 DevKit (1 Switch) — ESP32</option>
      <option value="esp32c3_supermini">ESP32-C3 SuperMini (1 Switch) — ESP32-C3</option>
      <option value="sonoff_basic">Sonoff Basic / Mini (1 Switch) — ESP32 / ESP32-C3</option>
      <option value="relay_4ch">4-Channel Relay Board (4 Switches) — ESP32</option>
      <option value="pwm_dimmer">PWM LED Dimmer (1 Dimmer) — All chips</option>
      <option value="rgb_pixel">Addressable RGB/RGBCW Pixel Strip — All chips</option>
      <option value="smart_fan">Smart Fan (PWM or Relay) — All chips</option>
      <option value="curtain_2relay">Motorized Curtain (2 Relays) — All chips</option>
      <option value="garage_door">Garage Door / Gate (Pulse + Reed) — All chips</option>
      <option value="env_sensor_dht22">Temperature / Humidity (DHT22) — All chips</option>
      <option value="env_sensor_i2c">Temperature / Humidity (SHT3x I2C) — All chips</option>
      <option value="custom">Custom — กำหนดขาเอง / Custom pins</option>
    </select>
    <div class="grid2">
      <label><span class="th">ชื่ออุปกรณ์ (Device Name)</span><span class="en">Device Name</span><input id="cfgDevName" maxlength="32"></label>
      <label><span class="th">ชื่อโฮสต์ (Hostname)</span><span class="en">Hostname</span><input id="cfgHostName" maxlength="24"></label>
      <label><span class="th">ขา Status LED (-1 = ปิด)</span><span class="en">Status LED GPIO (-1 = off)</span><input id="cfgLedPin" type="number" min="-1" max="48"></label>
      <label class="check"><input id="cfgLedLow" type="checkbox"> <span class="th">Status LED Active-Low</span><span class="en">Status LED Active-Low</span></label>
      <label><span class="th">ขาปุ่มควบคุม (-1 = ปิด)</span><span class="en">Control Button GPIO (-1 = off)</span><input id="cfgCtrlPin" type="number" min="-1" max="48"></label>
      <label><span class="th">จำนวนช่อง (1-4)</span><span class="en">Number of Channels (1-4)</span><input id="cfgNumCh" type="number" min="1" max="4" onchange="renderChannelEditors(true)"></label>
      <label><span class="th">I2C SDA GPIO (-1 = ปิด)</span><span class="en">I2C SDA GPIO (-1 = off)</span><input id="cfgSda" type="number" min="-1" max="48"></label>
      <label><span class="th">I2C SCL GPIO (-1 = ปิด)</span><span class="en">I2C SCL GPIO (-1 = off)</span><input id="cfgScl" type="number" min="-1" max="48"></label>
      <label><span class="th">Auto-Recover Wi-Fi ออฟไลน์ (นาที, 0=ปิด)</span><span class="en">Auto-Recover offline Wi-Fi (min, 0=off)</span><input id="cfgRecover" type="number" min="0" max="1440"></label>
    </div>
    <div id="channelEditors"></div>
    <div class="grid2">
      <label><span class="th">รหัสผ่านผู้ดูแลใหม่ (เว้นว่าง = ไม่เปลี่ยน)</span><span class="en">New admin password (blank = keep)</span><input id="cfgNewPwd" type="password" maxlength="32" autocomplete="new-password"></label>
      <label class="check"><input id="cfgClearPwd" type="checkbox"> <span class="th">ล้างรหัสผ่าน (ปิดการป้องกัน)</span><span class="en">Clear password (disable protection)</span></label>
    </div>
    <div class="hint">
      <span class="th">การบันทึกจะเก็บลง NVS และรีบูตเพื่อสร้างฐานข้อมูล HomeKit ใหม่ (ข้อมูลจับคู่ยังอยู่)</span>
      <span class="en">Saving writes NVS and reboots to rebuild the HomeKit database (pairing data is kept)</span>
    </div>
    <div class="btnrow">
      <button class="btn" type="button" onclick="saveConfig()">
        <span class="th">บันทึกและรีบูต</span><span class="en">Save &amp; Reboot</span>
      </button>
    </div>
    <div id="cfgMsg" class="msg"></div>
  </section>

  <section class="card">
    <h2><span class="th">สำรอง / กู้คืน / โคลนบอร์ด</span><span class="en">Backup / Restore / Clone</span></h2>
    <div class="hint">
      <span class="th">ดาวน์โหลดการตั้งค่าทั้งหมดและข้อมูลการจับคู่ HomeKit เป็นไฟล์ JSON เพื่อกู้คืนหรือโคลนไปยังบอร์ดเครื่องอื่น</span>
      <span class="en">Download all settings and HomeKit pairing data as JSON to restore or clone onto another board</span>
    </div>
    <div class="btnrow">
      <button class="btn" id="backupBtn" type="button" onclick="downloadBackup()">
        <span class="th">ดาวน์โหลดไฟล์สำรองข้อมูล (.json)</span>
        <span class="en">Download Full Backup (.json)</span>
      </button>
    </div>
    <div class="otabox">
      <label><span class="th">กู้คืน / โคลนบอร์ดจากไฟล์ (.json)</span><span class="en">Restore or Clone from File (.json)</span></label>
      <input id="restoreFile" type="file" accept=".json,application/json">
      <label class="check" style="margin-top:10px"><input id="restorePairing" type="checkbox" checked> <span class="th">รวมข้อมูลจับคู่ HomeKit (Clone)</span><span class="en">Include HomeKit Pairing (Clone)</span></label>
      <div class="btnrow">
        <button class="btn secondary" id="restoreBtn" type="button" onclick="restoreBackup()">
          <span class="th">กู้คืน / โคลนบอร์ดจากไฟล์</span>
          <span class="en">Restore or Clone from File</span>
        </button>
      </div>
      <div id="restoreMsg" class="msg"></div>
    </div>
  </section>

  <section class="card">
    <h2><span class="th">อัปเดตเฟิร์มแวร์ผ่านเว็บ (Web OTA)</span><span class="en">Web Firmware Update (OTA)</span></h2>
    <div class="hint">
      <span class="th">เลือกไฟล์ .ota.bin ของ DomusKit (ห้ามใช้ไฟล์ .factory.bin) ระบบตรวจ Magic Cookie และ Auto-Rollback</span>
      <span class="en">Choose a DomusKit .ota.bin file (not .factory.bin). Magic Cookie and Auto-Rollback protected</span>
    </div>
    <label><span class="th">ไฟล์เฟิร์มแวร์ (.bin)</span><span class="en">Firmware file (.bin)</span></label>
    <input id="otaFile" type="file" accept=".bin,application/octet-stream">
    <div class="progress"><div id="otaBar"></div></div>
    <div id="otaMsg" class="msg"></div>
    <div class="btnrow">
      <button class="btn" id="otaBtn" type="button" onclick="uploadOta()">
        <span class="th">อัปโหลดเฟิร์มแวร์</span><span class="en">Upload Firmware</span>
      </button>
    </div>
    <div class="otabox">
      <div class="onlinerow">
        <b><span class="th">อัปเดตออนไลน์จาก GitHub Pages</span><span class="en">Online Update from GitHub Pages</span></b>
        <span id="otaOnlineBadge" class="badge">-</span>
      </div>
      <div id="otaOnlineMsg" class="hint"><span class="th">กำลังเตรียมตรวจสอบเวอร์ชันออนไลน์...</span><span class="en">Preparing online version check...</span></div>
      <div class="btnrow">
        <button class="btn secondary small" id="checkOnlineBtn" type="button" onclick="checkOnlineUpdate(true)">
          <span class="th">เช็กเวอร์ชันใหม่</span><span class="en">Check Online Update</span>
        </button>
        <button class="btn" id="onlineOtaBtn" type="button" style="display:none" onclick="startOnlineUpdate()">
          <span class="th">อัปเดตออนไลน์ 1 คลิก</span><span class="en">1-Click Online Update</span>
        </button>
      </div>
    </div>
  </section>

  <details class="card" id="diagCard" ontoggle="if(this.open)refreshLogs()">
    <summary><span><span class="th">บันทึกเหตุการณ์ &amp; สุขภาพระบบ</span><span class="en">Diagnostics &amp; Logs</span></span></summary>
    <div class="stats">
      <div class="stat"><span class="k"><span class="th">เวลาเปิดเครื่อง</span><span class="en">Uptime</span></span><span class="v" id="diagUp">-</span></div>
      <div class="stat"><span class="k"><span class="th">หน่วยความจำต่ำสุดที่เหลือ</span><span class="en">Min free heap</span></span><span class="v" id="diagMinHeap">-</span></div>
      <div class="stat"><span class="k"><span class="th">หน่วยความจำว่างปัจจุบัน</span><span class="en">Free heap</span></span><span class="v" id="diagFreeHeap">-</span></div>
      <div class="stat"><span class="k">Auto-Recover</span><span class="v" id="diagRecover">-</span></div>
      <div class="stat" style="grid-column:1/-1"><span class="k"><span class="th">สาเหตุการรีบูต</span><span class="en">Reset reason</span></span><span class="v" id="diagReset">-</span></div>
    </div>
    <div class="btnrow">
      <button class="btn secondary small" type="button" onclick="refreshLogs()">
        <span class="th">รีเฟรชบันทึก</span><span class="en">Refresh Logs</span>
      </button>
    </div>
    <div id="logList" class="logs"><div class="empty"><span class="th">กำลังโหลดบันทึก...</span><span class="en">Loading logs...</span></div></div>
  </details>

  <div class="footer">DomusKit · No-Code Universal HomeKit Firmware</div>
</div>

<script>
var lang='th';
var CHIP='';
var liveStatus=null;
var appCfg=null;
var channelEditors=0;
var qrLoaded=false;
var lastQrKey='';
var statusBusy=false;
var toastTimer=null;
var onlineManifest=null;
var onlineChecked=false;
var otaBusy=false;

function $(id){return document.getElementById(id);}
function T(th,en){return lang==='th'?th:en;}
function escHtml(s){return String(s==null?'':s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;').replace(/'/g,'&#39;');}
function opt(v,label,cur){return '<option value="'+v+'"'+(Number(cur)===v?' selected':'')+'>'+label+'</option>';}
function clamp(n,a,b){n=parseInt(n,10);if(isNaN(n))n=a;if(n<a)n=a;if(n>b)n=b;return n;}
function readInt(id,def){var el=$(id);if(!el)return def;var v=parseInt(el.value,10);return isNaN(v)?def:v;}

function hsvToRgb(h,s,v){
  h=((Number(h)||0)%360+360)%360;
  s=Math.max(0,Math.min(100,Number(s)||0))/100;
  v=Math.max(0,Math.min(100,Number(v)||0))/100;
  var c=v*s, x=c*(1-Math.abs((h/60)%2-1)), m=v-c, r=0, g=0, b=0;
  if(h<60){r=c;g=x;} else if(h<120){r=x;g=c;} else if(h<180){g=c;b=x;}
  else if(h<240){g=x;b=c;} else if(h<300){r=x;b=c;} else {r=c;b=x;}
  return [Math.round((r+m)*255),Math.round((g+m)*255),Math.round((b+m)*255)];
}
function hsvToHex(h,s,v){
  var a=hsvToRgb(h,s,v);
  function p(n){var x=n.toString(16);return x.length<2?'0'+x:x;}
  return '#'+p(a[0])+p(a[1])+p(a[2]);
}
function hexToRgb(hex){
  var m=/^#?([0-9a-f]{6})$/i.exec(String(hex||''));
  if(!m)return [255,255,255];
  var n=parseInt(m[1],16);
  return [(n>>16)&255,(n>>8)&255,n&255];
}
function rgbToHsv(r,g,b){
  r=r/255; g=g/255; b=b/255;
  var mx=Math.max(r,g,b), mn=Math.min(r,g,b), d=mx-mn, h=0;
  if(d>0){
    if(mx===r)h=60*(((g-b)/d)%6);
    else if(mx===g)h=60*((b-r)/d+2);
    else h=60*((r-g)/d+4);
  }
  if(h<0)h+=360;
  return {h:Math.round(h),s:Math.round((mx===0?0:d/mx)*100),v:Math.round(mx*100)};
}
function cmpSemver(a,b){
  function parts(v){
    return String(v||'0').replace(/^v/i,'').split(/[.\-+]/).map(function(x){var n=parseInt(x,10);return isNaN(n)?0:n;});
  }
  var pa=parts(a), pb=parts(b), len=Math.max(pa.length,pb.length);
  for(var i=0;i<len;i++){var x=pa[i]||0,y=pb[i]||0;if(x>y)return 1;if(x<y)return -1;}
  return 0;
}

function setLang(l){
  lang=(l==='en')?'en':'th';
  document.body.className=(document.body.className.replace(/\blang-(th|en)\b/g,'').replace(/\s+/g,' ').trim()+' lang-'+lang).trim();
  var th=$('btnTh'),en=$('btnEn');
  if(th)th.className=(lang==='th')?'on':'';
  if(en)en.className=(lang==='en')?'on':'';
  try{localStorage.setItem('dk_lang',lang);}catch(e){}
  if(liveStatus)renderLiveChannels(liveStatus.channels||[]);
  if(liveStatus)updateStatusTexts(liveStatus);
  if(appCfg&&$('channelEditors'))renderChannelEditors(true);
  if(onlineManifest)renderOnlineInfo(onlineManifest);
  if($('logList'))refreshLogs();
}

function showToast(msg,isErr){
  var t=$('toast');
  if(!t)return;
  t.textContent=msg;
  t.className='toast show'+(isErr?' err':'');
  if(toastTimer)clearTimeout(toastTimer);
  toastTimer=setTimeout(function(){t.className='toast';},3200);
}

function initPwd(){
  var v=null;
  try{v=sessionStorage.getItem('dk_admin_pwd');}catch(e){}
  var el=$('adminPwd');
  el.value=(v!==null&&v!==undefined)?v:'domuskit-ota';
  el.addEventListener('input',function(){
    try{sessionStorage.setItem('dk_admin_pwd',el.value);}catch(e){}
  });
}
function getAdminPwd(){var el=$('adminPwd');return el?el.value:'';}
function showPwd(){
  var el=$('adminPwd');
  el.type=(el.type==='password')?'text':'password';
  var b=$('pwdBtn');
  b.innerHTML=(el.type==='password')?'<span class="th">แสดง</span><span class="en">Show</span>':'<span class="th">ซ่อน</span><span class="en">Hide</span>';
}

function fmtCode(c){
  if(!c||c.length!==8)return c||'---';
  return c.slice(0,3)+'-'+c.slice(3,5)+'-'+c.slice(5);
}
function fmtUptime(s){
  s=Math.floor(Number(s)||0);
  var d=Math.floor(s/86400);s%=86400;
  var h=Math.floor(s/3600);s%=3600;
  var m=Math.floor(s/60);s%=60;
  function p(v){return (v<10?'0':'')+v;}
  return (d>0?d+'d ':'')+p(h)+':'+p(m)+':'+p(s);
}
function loadQr(){
  fetch('/api/qr',{cache:'no-store'}).then(function(r){if(!r.ok)throw new Error('qr');return r.text();}).then(function(svg){
    if(svg.indexOf('<svg')>=0){$('qrBox').innerHTML=svg;qrLoaded=true;}
  }).catch(function(){});
}

function updateStatusTexts(d){
  var pb=$('pairBadge');
  if(pb){
    if(d.paired){pb.textContent=T('จับคู่แล้ว','Paired')+' ('+d.controllers+')';pb.className='badge ok';}
    else{pb.textContent=T('ยังไม่จับคู่','Unpaired');pb.className='badge warn';}
    if(d.pairingWindow){pb.textContent+=' · '+T('เปิดรับจับคู่','Pairing open');pb.className='badge info';}
  }
  if($('stPair'))$('stPair').textContent=d.paired?(T('จับคู่แล้ว','Paired')+' · '+d.controllers+' '+T('คอนโทรลเลอร์','controller(s)')):T('ยังไม่จับคู่','Not paired');
  if($('stWifi'))$('stWifi').textContent=d.wifiConnected?(d.wifiSsid+' ('+d.wifiRssi+' dBm)'):T('ยังไม่เชื่อมต่อ','Not connected');
  if($('stIp'))$('stIp').textContent=d.ip||'-';
  if($('stUp'))$('stUp').textContent=fmtUptime(d.uptime);
  if($('stHeap'))$('stHeap').textContent=Math.round((Number(d.freeHeap)||0)/1024)+' KB';
  if($('diagUp'))$('diagUp').textContent=fmtUptime(d.uptime);
  if($('diagMinHeap'))$('diagMinHeap').textContent=Math.round((Number(d.minHeap)||0)/1024)+' KB';
  if($('diagFreeHeap'))$('diagFreeHeap').textContent=Math.round((Number(d.freeHeap)||0)/1024)+' KB';
  if($('diagReset'))$('diagReset').textContent=d.resetReason||'-';
  if($('diagRecover'))$('diagRecover').textContent=(Number(d.recoverMin)||0)+' min';
}

function toggleBtnHtml(idx,c){
  return '<button type="button" class="toggle '+(c.on?'on':'off')+'" onclick="toggleChannel('+idx+','+(c.on?'false':'true')+')">'+(c.on?T('เปิด','ON'):T('ปิด','OFF'))+'</button>';
}
function sliderHtml(idx,val,oninput,onchange,labelId,labelText){
  return '<input class="chslider" type="range" min="0" max="100" step="1" value="'+val+'" oninput="'+oninput+'" onchange="'+onchange+';this.blur()"><span class="pct" id="'+labelId+'">'+labelText+'</span>';
}
function curtainBadgeText(ms){
  if(ms===1)return T('กำลังเปิด','Opening');
  if(ms===0)return T('กำลังปิด','Closing');
  return T('หยุด','Stopped');
}
function doorBadgeText(ds){
  if(ds===0)return T('เปิด','Open');
  if(ds===2)return T('กำลังเปิด','Opening');
  if(ds===3)return T('กำลังปิด','Closing');
  if(ds===4)return T('หยุด','Stopped');
  return T('ปิด','Closed');
}

function renderLiveChannels(chs){
  var box=$('liveChannels');
  if(!box)return;
  var ae=document.activeElement;
  if(ae&&box.contains(ae)&&ae.tagName==='INPUT')return;
  if(!chs.length){box.innerHTML='<div class="empty">'+T('ยังไม่มีช่องที่เปิดใช้งาน','No enabled channels')+'</div>';return;}
  var names=['Switch','Outlet','Light','Dimmer','Pixel Strip','Fan','Curtain','Garage Door','Contact Sensor','Motion Sensor','Temp / Humidity'];
  var html='';
  for(var i=0;i<chs.length;i++){
    var c=chs[i], idx=c.index, t=Number(c.type)||0;
    html+='<div class="livech"><div class="liveinfo"><div class="lname">'+escHtml(c.name)+'</div><div class="ltype">'+escHtml(names[t]||'Switch')+'</div></div><div class="livectrl">';
    if(t===3){
      var b3=clamp(c.brightness,0,100);
      html+=sliderHtml(idx,b3,'brightInput('+idx+',this)','brightCommit('+idx+',this.value)','bpct'+idx,b3+'%');
      html+=toggleBtnHtml(idx,c);
    }else if(t===4){
      var h4=Number(c.hue)||0, s4=clamp(c.sat,0,100), b4=clamp(c.brightness,0,100);
      html+='<input class="colorpick" type="color" value="'+hsvToHex(h4,s4,100)+'" onchange="pixelColorCommit('+idx+',this.value);this.blur()" title="'+T('เลือกสี','Pick color')+'">';
      html+=sliderHtml(idx,b4,'brightInput('+idx+',this)','pixelBrightCommit('+idx+',this.value)','bpct'+idx,b4+'%');
      var pxt=String(c.pxt||'').toUpperCase();
      if(pxt.indexOf('W')>=0&&pxt.indexOf('C')>=0){
        var ct4=clamp(c.ct||250,140,500);
        html+='<input class="chslider" type="range" min="140" max="500" step="1" value="'+ct4+'" oninput="ctInput('+idx+',this)" onchange="pixelCtCommit('+idx+',this.value);this.blur()"><span class="pct" id="ctpct'+idx+'">'+ct4+'</span>';
      }
      html+=toggleBtnHtml(idx,c);
    }else if(t===5){
      if(Number(c.sub)===0){
        var sp5=clamp(c.brightness,0,100);
        html+='<input class="chslider" type="range" min="0" max="100" step="1" value="'+sp5+'" oninput="brightInput('+idx+',this)" onchange="fanSpeedCommit('+idx+',this.value);this.blur()"><span class="pct" id="bpct'+idx+'">'+sp5+'%</span>';
      }
      html+=toggleBtnHtml(idx,c);
    }else if(t===6){
      html+='<button type="button" class="toggle on" onclick="curtainCmd('+idx+',\'open\')">'+T('เปิด','Open')+'</button>';
      html+='<button type="button" class="toggle mid" onclick="curtainCmd('+idx+',\'stop\')">'+T('หยุด','Stop')+'</button>';
      html+='<button type="button" class="toggle off" onclick="curtainCmd('+idx+',\'close\')">'+T('ปิด','Close')+'</button>';
      var pos6=clamp(c.pos,0,100), ms6=Number(c.moveState);
      html+='<input class="chslider" type="range" min="0" max="100" step="1" value="'+pos6+'" oninput="posInput('+idx+',this)" onchange="curtainPosCommit('+idx+',this.value);this.blur()"><span class="pct" id="pospct'+idx+'">'+pos6+'%</span>';
      html+='<span class="badge '+(ms6===2?'ok':'info')+'" id="move'+idx+'">'+curtainBadgeText(ms6)+'</span>';
    }else if(t===7){
      var ds7=Number(c.doorState);
      html+='<button type="button" class="toggle on" onclick="garageCmd('+idx+',\'open\')">'+T('สั่งเปิด','Open')+'</button>';
      html+='<button type="button" class="toggle off" onclick="garageCmd('+idx+',\'close\')">'+T('สั่งปิด','Close')+'</button>';
      html+='<span class="badge '+(ds7===1||ds7===0?'ok':(ds7===4?'warn':'info'))+'" id="door'+idx+'">'+doorBadgeText(ds7)+'</span>';
    }else if(t===8){
      var closed8=!!c.sensorDetected;
      html+='<span class="badge '+(closed8?'ok':'warn')+'" id="contact'+idx+'">'+(closed8?T('ปิดสนิท','Closed'):T('เปิดอยู่','Open'))+'</span>';
    }else if(t===9){
      var motion9=!!c.sensorDetected;
      html+='<span class="badge '+(motion9?'info':'ok')+'" id="motion'+idx+'">'+(motion9?T('พบความเคลื่อนไหว','Motion'):T('ปกติ','Clear'))+'</span>';
    }else if(t===10){
      var ok10=!!c.sensorOk, txt10='--';
      if(c.sensorValid){
        txt10=Number(c.tempC||0).toFixed(1)+' °C';
        if(c.hasHumidity)txt10+=' · '+Number(c.humidity||0).toFixed(1)+' %RH';
      }
      html+='<span class="dot '+(ok10?'ok':'err')+'" title="'+escHtml(ok10?T('เซนเซอร์ปกติ','Sensor OK'):T('เซนเซอร์ผิดปกติ','Sensor error'))+'"></span><span class="sensorval" id="env'+idx+'">'+txt10+'</span>';
    }else{
      html+=toggleBtnHtml(idx,c);
    }
    html+='</div></div>';
  }
  box.innerHTML=html;
}

function brightInput(idx,el){var p=$('bpct'+idx);if(p)p.textContent=el.value+'%';}
function ctInput(idx,el){var p=$('ctpct'+idx);if(p)p.textContent=el.value;}
function posInput(idx,el){var p=$('pospct'+idx);if(p)p.textContent=el.value+'%';}
function brightCommit(idx,val){val=clamp(val,0,100);sendControl({channel:idx,on:val>0,brightness:val});}
function pixelColorCommit(idx,hex){
  var rgb=hexToRgb(hex), hsv=rgbToHsv(rgb[0],rgb[1],rgb[2]);
  sendControl({channel:idx,hue:hsv.h,sat:hsv.s});
}
function pixelBrightCommit(idx,val){val=clamp(val,0,100);sendControl({channel:idx,on:val>0,brightness:val});}
function pixelCtCommit(idx,val){val=clamp(val,140,500);sendControl({channel:idx,colorTemp:val});}
function fanSpeedCommit(idx,val){val=clamp(val,0,100);sendControl({channel:idx,on:val>0,brightness:val});}
function curtainCmd(idx,cmd){sendControl({channel:idx,command:cmd});}
function curtainPosCommit(idx,val){val=clamp(val,0,100);sendControl({channel:idx,targetPos:val});}
function garageCmd(idx,cmd){sendControl({channel:idx,command:cmd});}
function toggleChannel(idx,on){sendControl({channel:idx,on:on});}
function sendControl(payload){
  fetch('/api/control',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)}).then(function(r){return r.json();}).then(function(d){
    if(d&&!d.ok){showToast((d&&d.message)||T('สั่งงานไม่สำเร็จ','Control failed'),true);}
    refreshStatus();
  }).catch(function(){showToast(T('เชื่อมต่ออุปกรณ์ไม่ได้','Device unreachable'),true);});
}

function refreshStatus(){
  if(statusBusy)return;
  statusBusy=true;
  fetch('/api/status',{cache:'no-store'}).then(function(r){return r.json();}).then(function(d){
    statusBusy=false;
    if(!d||!d.ok)return;
    liveStatus=d;
    CHIP=d.chip||CHIP;
    if($('chipBadge'))$('chipBadge').textContent=d.chip||'ESP32';
    if($('fwBadge'))$('fwBadge').textContent=d.version||'-';
    updateStatusTexts(d);
    if($('qrDevName'))$('qrDevName').textContent=d.deviceName||'';
    if($('qrCode'))$('qrCode').textContent=fmtCode(d.setupCode||'');
    if($('qrId'))$('qrId').textContent=d.setupId||'----';
    var key=(d.setupCode||'')+'|'+(d.setupId||'');
    if(d.setupCode&&(!qrLoaded||key!==lastQrKey)){lastQrKey=key;loadQr();}
    renderLiveChannels(d.channels||[]);
    if(!onlineChecked&&d.version){onlineChecked=true;checkOnlineUpdate(false);}
  }).catch(function(){
    statusBusy=false;
    var pb=$('pairBadge');
    if(pb){pb.textContent=T('ออฟไลน์ / กำลังรีบูต...','Offline / rebooting...');pb.className='badge warn';}
  });
}

function pairWindow(){
  fetch('/api/action',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({action:'pair_window'})})
  .then(function(r){return r.json();}).then(function(d){
    if(d&&d.ok){showToast(d.message||T('เปิดหน้าต่างจับคู่ 3 นาทีแล้ว','Pairing window opened for 3 minutes'));setTimeout(refreshStatus,400);}
    else{showToast((d&&d.message)||T('ไม่สำเร็จ','Failed'),true);}
  }).catch(function(){showToast(T('เชื่อมต่ออุปกรณ์ไม่ได้','Device unreachable'),true);});
}

function doAction(action){
  var q;
  if(action==='factory_reset')q=T('ยืนยัน FACTORY RESET?\nข้อมูลการตั้งค่าและการจับคู่ทั้งหมดจะถูกลบ','Confirm FACTORY RESET?\nAll settings, pairing data and Wi-Fi credentials will be erased.');
  else if(action==='unpair')q=T('ล้างการจับคู่ HomeKit ทั้งหมด?','Unpair all HomeKit controllers?');
  else if(action==='start_ap')q=T('เปิด Setup Access Point (Captive Portal)?\nอุปกรณ์จะตัดการเชื่อมต่อ Wi-Fi ปัจจุบันและรีบูต','Start Setup Access Point (Captive Portal)?\nThe device will leave the current Wi-Fi and reboot.');
  else q=T('ยืนยันคำสั่งนี้?','Confirm this action?');
  if(!confirm(q))return;
  var headers={'Content-Type':'application/json'};
  var pwd=getAdminPwd();
  if(pwd)headers['X-Admin-Password']=pwd;
  fetch('/api/action',{method:'POST',headers:headers,body:JSON.stringify({action:action})})
  .then(function(r){return r.json();}).then(function(d){
    if(!d||!d.ok){showToast((d&&d.message)||T('ไม่สำเร็จ','Failed'),true);return;}
    showToast(d.message||T('สำเร็จ','Done'));
    if(action==='factory_reset'||action==='start_ap'){setTimeout(function(){location.reload();},8000);}
    else refreshStatus();
  }).catch(function(){showToast(T('เชื่อมต่ออุปกรณ์ไม่ได้','Device unreachable'),true);});
}

function normalizeChannel(c,i){
  var d={enabled:false,name:'Switch '+(i+1),type:0,relayPin:-1,activeLow:false,powerOnState:2,buttonPin:-1,buttonMode:0,sub:0,aux:-1,trv:15,pls:500,pxn:30,pxt:'GRB'};
  if(!c)c={};
  for(var k in d){
    if(Object.prototype.hasOwnProperty.call(d,k)&&(c[k]===undefined||c[k]===null))c[k]=d[k];
  }
  return c;
}

function syncChannelsFromDom(){
  if(!appCfg)return;
  for(var i=0;i<channelEditors;i++){
    if(!$('ch'+i+'en'))continue;
    var t=clamp($('ch'+i+'type').value,0,10);
    var sub=0;
    if(t===5&&$('ch'+i+'subfan'))sub=clamp($('ch'+i+'subfan').value,0,1);
    else if(t===10&&$('ch'+i+'subenv'))sub=clamp($('ch'+i+'subenv').value,0,4);
    var prev=appCfg.channels[i]||{};
    appCfg.channels[i]={
      enabled:$('ch'+i+'en').checked,
      name:$('ch'+i+'name').value,
      type:t,
      relayPin:readInt('ch'+i+'pin',-1),
      activeLow:$('ch'+i+'low')?$('ch'+i+'low').checked:false,
      powerOnState:readInt('ch'+i+'pwr',2),
      buttonPin:readInt('ch'+i+'btn',-1),
      buttonMode:readInt('ch'+i+'bmode',0),
      sub:sub,
      aux:readInt('ch'+i+'aux',-1),
      trv:readInt('ch'+i+'trv',15),
      pls:readInt('ch'+i+'pls',500),
      pxn:readInt('ch'+i+'pxn',30),
      pxt:$('ch'+i+'pxt')?$('ch'+i+'pxt').value:(prev.pxt||'GRB')
    };
  }
}

function updateChannelFields(i){
  var typeEl=$('ch'+i+'type');
  if(!typeEl)return;
  var t=clamp(typeEl.value,0,10);
  var sub=0;
  if(t===5&&$('ch'+i+'subfan'))sub=clamp($('ch'+i+'subfan').value,0,1);
  else if(t===10&&$('ch'+i+'subenv'))sub=clamp($('ch'+i+'subenv').value,0,4);
  var isI2c=(t===10&&(sub===3||sub===4));
  function show(f,on){var el=$('ch'+i+'f_'+f);if(el)el.style.display=on?'':'none';}
  show('relay',t===10?!isI2c:true);
  show('low',t<=9&&t!==4);
  show('pwr',t<=5);
  show('btn',t<=7);
  show('bmode',t<=7);
  show('subfan',t===5);
  show('subenv',t===10);
  show('pxn',t===4);
  show('pxt',t===4);
  show('aux',t===6||t===7);
  show('trv',t===6||t===7);
  show('pls',t===7);
  var lowLbl=$('ch'+i+'lowLbl');
  if(lowLbl){
    if(t===8)lowLbl.textContent=T('Active-Low (LOW = ปิดสนิท/Closed)','Active-Low (LOW = Closed)');
    else if(t===9)lowLbl.textContent=T('Active-Low (LOW = ตรวจพบ/Motion)','Active-Low (LOW = Motion)');
    else lowLbl.textContent=T('Active-Low (LOW = เปิด/ON)','Active-Low (LOW = ON)');
  }
  var auxLbl=$('ch'+i+'auxLbl');
  if(auxLbl){
    auxLbl.textContent=(t===6)?T('ขา Relay ปิด (auxPin)','Close Relay GPIO (auxPin)'):T('ขา Reed สวิตช์ประตูปิด (-1 = ไม่มี)','Closed Reed Switch GPIO (-1 = none)');
  }
  var relLbl=$('ch'+i+'relayLbl');
  if(relLbl){
    if(t===4)relLbl.textContent=T('ขา Data ของแถบ Pixel','Pixel Data GPIO');
    else if(t===6)relLbl.textContent=T('ขา Relay เปิด (Open)','Open Relay GPIO');
    else if(t===7)relLbl.textContent=T('ขา Relay พัลส์สั่งเปิด/ปิด','Trigger Pulse Relay GPIO');
    else if(t===8||t===9)relLbl.textContent=T('ขาอินพุตเซนเซอร์','Sensor Input GPIO');
    else if(t===10)relLbl.textContent=T('ขา Data เซนเซอร์ (DHT / DS18B20)','Sensor Data GPIO (DHT / DS18B20)');
    else relLbl.textContent=T('ขา GPIO หลัก (Relay / PWM)','Main GPIO (Relay / PWM)');
  }
}

function renderChannelEditors(doSync){
  if(doSync)syncChannelsFromDom();
  if(!appCfg)return;
  var n=clamp($('cfgNumCh').value,1,4);
  $('cfgNumCh').value=n;
  appCfg.numChannels=n;
  var html='';
  var ptypes=['GRB','RGB','GRBW','RGBW','GRBCW','GRBCWX'];
  for(var i=0;i<n;i++){
    var c=normalizeChannel(appCfg.channels[i],i);
    appCfg.channels[i]=c;
    var fanSub=Math.min(Number(c.sub)||0,1);
    var envSub=Math.min(Math.max(Number(c.sub)||0,0),4);
    html+='<div class="chcard"><div class="chhead"><b>'+T('ช่องที่ ','Channel ')+(i+1)+'</b><label class="check inline"><input type="checkbox" id="ch'+i+'en" '+(c.enabled?'checked':'')+'> '+T('เปิดใช้งาน','Enabled')+'</label></div><div class="grid2">';
    html+='<label>'+T('ชื่อช่อง','Channel name')+'<input id="ch'+i+'name" maxlength="24" value="'+escHtml(c.name||'')+'"></label>';
    html+='<label>'+T('ประเภท','Type')+'<select id="ch'+i+'type" onchange="updateChannelFields('+i+')">'+opt(0,'Switch',c.type)+opt(1,'Outlet',c.type)+opt(2,'Light',c.type)+opt(3,'Dimmer (PWM)',c.type)+opt(4,'RGB / RGBCW Pixel',c.type)+opt(5,'Smart Fan',c.type)+opt(6,T('ม่าน / มอเตอร์ (Curtain)','Curtain / Blind'),c.type)+opt(7,T('ประตูโรงรถ / ไม้กั้น (Garage)','Garage Door / Gate'),c.type)+opt(8,T('เซนเซอร์ประตู (Contact)','Contact Sensor'),c.type)+opt(9,T('เซนเซอร์การเคลื่อนไหว (Motion)','Motion Sensor'),c.type)+opt(10,T('อุณหภูมิ / ความชื้น (Temp/Humidity)','Temperature / Humidity'),c.type)+'</select></label>';
    html+='<label id="ch'+i+'f_relay"><span id="ch'+i+'relayLbl">'+T('ขา GPIO หลัก (Relay / PWM)','Main GPIO (Relay / PWM)')+'</span><input id="ch'+i+'pin" type="number" min="-1" max="48" value="'+(c.relayPin===undefined?-1:c.relayPin)+'"></label>';
    html+='<label id="ch'+i+'f_low" class="check"><input type="checkbox" id="ch'+i+'low" '+(c.activeLow?'checked':'')+'> <span id="ch'+i+'lowLbl">'+T('Active-Low (LOW = เปิด/ON)','Active-Low (LOW = ON)')+'</span></label>';
    html+='<label id="ch'+i+'f_pwr">'+T('สถานะเมื่อเปิดเครื่อง','Power-On State')+'<select id="ch'+i+'pwr">'+opt(0,T('ปิดเสมอ','Always Off'),c.powerOnState)+opt(1,T('เปิดเสมอ','Always On'),c.powerOnState)+opt(2,T('จำสถานะล่าสุด','Restore Last State'),c.powerOnState)+'</select></label>';
    html+='<label id="ch'+i+'f_btn">'+T('ขาปุ่มผนัง (-1 = ไม่มี)','Wall Button GPIO (-1 = none)')+'<input id="ch'+i+'btn" type="number" min="-1" max="48" value="'+(c.buttonPin===undefined?-1:c.buttonPin)+'"></label>';
    html+='<label id="ch'+i+'f_bmode">'+T('โหมดปุ่ม','Button Mode')+'<select id="ch'+i+'bmode">'+opt(0,T('ปุ่มกดชั่วขณะ (SpanButton)','Momentary Push Button (SpanButton)'),c.buttonMode)+opt(1,T('สวิตช์โยกติดล็อก (SpanToggle)','Wall Rocker Toggle (SpanToggle)'),c.buttonMode)+'</select></label>';
    html+='<label id="ch'+i+'f_subfan">'+T('โหมดพัดลม','Fan Mode')+'<select id="ch'+i+'subfan" onchange="updateChannelFields('+i+')">'+opt(0,T('PWM ปรับความเร็ว 0-100%','PWM Speed 0-100%'),fanSub)+opt(1,T('รีเลย์ เปิด/ปิด','On/Off Relay'),fanSub)+'</select></label>';
    html+='<label id="ch'+i+'f_subenv">'+T('ชนิดเซนเซอร์','Sensor Type')+'<select id="ch'+i+'subenv" onchange="updateChannelFields('+i+')">'+opt(0,'DHT22',envSub)+opt(1,'DHT11',envSub)+opt(2,'DS18B20 (1-Wire)',envSub)+opt(3,'SHT3x (I2C 0x44)',envSub)+opt(4,'AHT20 (I2C 0x38)',envSub)+'</select></label>';
    html+='<label id="ch'+i+'f_pxn">'+T('จำนวนพิกเซล (1-300)','Pixel Count (1-300)')+'<input id="ch'+i+'pxn" type="number" min="1" max="300" value="'+(c.pxn||30)+'"></label>';
    var pxtSel='';
    for(var k=0;k<ptypes.length;k++){
      pxtSel+='<option value="'+ptypes[k]+'"'+(String(c.pxt||'GRB')===ptypes[k]?' selected':'')+'>'+ptypes[k]+'</option>';
    }
    html+='<label id="ch'+i+'f_pxt">'+T('ชนิดพิกเซล','Pixel Type')+'<select id="ch'+i+'pxt">'+pxtSel+'</select></label>';
    html+='<label id="ch'+i+'f_aux"><span id="ch'+i+'auxLbl">'+T('ขา Relay ปิด (auxPin)','Close Relay GPIO (auxPin)')+'</span><input id="ch'+i+'aux" type="number" min="-1" max="48" value="'+(c.aux===undefined?-1:c.aux)+'"></label>';
    html+='<label id="ch'+i+'f_trv">'+T('เวลาเคลื่อนที่ (วินาที 3-300)','Travel Time (sec 3-300)')+'<input id="ch'+i+'trv" type="number" min="3" max="300" value="'+(c.trv||15)+'"></label>';
    html+='<label id="ch'+i+'f_pls">'+T('ความยาวพัลส์ (ms 100-2000)','Pulse Width (ms 100-2000)')+'<input id="ch'+i+'pls" type="number" min="100" max="2000" value="'+(c.pls||500)+'"></label>';
    html+='</div></div>';
  }
  $('channelEditors').innerHTML=html;
  channelEditors=n;
  for(var j=0;j<n;j++)updateChannelFields(j);
}

function loadConfig(){
  fetch('/api/config',{cache:'no-store'}).then(function(r){return r.json();}).then(function(d){
    if(!d||!d.ok)throw new Error('cfg');
    appCfg=d.config;
    if(d.chip)CHIP=d.chip;
    if(!appCfg.channels)appCfg.channels=[];
    while(appCfg.channels.length<4){
      appCfg.channels.push({enabled:false,name:'Switch '+(appCfg.channels.length+1),type:0,relayPin:-1,activeLow:false,powerOnState:2,buttonPin:-1,buttonMode:0,sub:0,aux:-1,trv:15,pls:500,pxn:30,pxt:'GRB'});
    }
    for(var i=0;i<appCfg.channels.length;i++)normalizeChannel(appCfg.channels[i],i);
    var sel=$('presetSel');
    var found=false;
    for(var p=0;p<sel.options.length;p++){if(sel.options[p].value===appCfg.presetId){sel.value=appCfg.presetId;found=true;break;}}
    if(!found)sel.value='custom';
    $('cfgDevName').value=appCfg.deviceName||'';
    $('cfgHostName').value=appCfg.hostName||'';
    $('cfgLedPin').value=(appCfg.statusLedPin===undefined?-1:appCfg.statusLedPin);
    $('cfgLedLow').checked=!!appCfg.statusLedActiveLow;
    $('cfgCtrlPin').value=(appCfg.controlBtnPin===undefined?-1:appCfg.controlBtnPin);
    $('cfgNumCh').value=appCfg.numChannels||1;
    $('cfgSda').value=(appCfg.sda===undefined?-1:appCfg.sda);
    $('cfgScl').value=(appCfg.scl===undefined?-1:appCfg.scl);
    $('cfgRecover').value=(appCfg.recoverMin===undefined?30:appCfg.recoverMin);
    $('cfgNewPwd').value='';
    $('cfgClearPwd').checked=false;
    channelEditors=0;
    renderChannelEditors(false);
    var ps=$('pwdState');
    if(ps){
      var baseTh='ค่าเริ่มต้นจากโรงงาน: domuskit-ota',baseEn='Factory default: domuskit-ota';
      ps.innerHTML=d.hasPassword?('<span class="th">เปิดใช้รหัสผ่านอยู่ ('+baseTh+')</span><span class="en">Password protection enabled ('+baseEn+')</span>'):('<span class="th">ไม่ได้ตั้งรหัสผ่าน</span><span class="en">No password set</span>');
    }
  }).catch(function(){
    $('cfgMsg').className='msg err';
    $('cfgMsg').textContent=T('โหลดการตั้งค่าไม่ได้ กำลังลองใหม่...','Cannot load configuration, retrying...');
    setTimeout(loadConfig,4000);
  });
}

function collectConfig(){
  syncChannelsFromDom();
  if(!appCfg)return appCfg;
  appCfg.deviceName=$('cfgDevName').value.trim();
  appCfg.hostName=$('cfgHostName').value.trim();
  appCfg.presetId=$('presetSel').value;
  appCfg.statusLedPin=clamp($('cfgLedPin').value,-1,48);
  appCfg.statusLedActiveLow=$('cfgLedLow').checked;
  appCfg.controlBtnPin=clamp($('cfgCtrlPin').value,-1,48);
  appCfg.numChannels=clamp($('cfgNumCh').value,1,4);
  appCfg.sda=clamp($('cfgSda').value,-1,48);
  appCfg.scl=clamp($('cfgScl').value,-1,48);
  appCfg.recoverMin=clamp($('cfgRecover').value,0,1440);
  return appCfg;
}

function emptyCh(name,extras){
  var c={enabled:true,name:name,type:0,relayPin:-1,activeLow:false,powerOnState:2,buttonPin:-1,buttonMode:0,sub:0,aux:-1,trv:15,pls:500,pxn:30,pxt:'GRB'};
  if(extras){for(var k in extras)if(Object.prototype.hasOwnProperty.call(extras,k))c[k]=extras[k];}
  return c;
}

function presetPins(){
  var maps={
    'ESP32':{out:[26,25,33,32],btn:[27,14,16,17],i2c:[21,22],led:2,ledLow:false,ctrl:0},
    'ESP32-C3':{out:[4,5,6,7],btn:[1,2,3,10],i2c:[8,9],led:-1,ledLow:false,ctrl:0},
    'ESP32-S3':{out:[4,5,6,7],btn:[15,16,17,18],i2c:[8,9],led:-1,ledLow:false,ctrl:0},
    'ESP32-C6':{out:[4,5,6,7],btn:[10,11,12,13],i2c:[8,9],led:-1,ledLow:false,ctrl:0}
  };
  return maps[CHIP]||maps['ESP32'];
}

function applyPreset(){
  if(!appCfg)return;
  var id=$('presetSel').value;
  if(id==='custom'){appCfg.presetId='custom';return;}
  collectConfig();
  var m=presetPins();
  var p=null;
  if(id==='esp32_devkit'){
    if(CHIP==='ESP32')p={led:2,low:false,ctrl:0,n:1,ch:[emptyCh('Switch 1',{relayPin:26,buttonPin:27})]};
    else p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:1,ch:[emptyCh('Switch 1',{relayPin:m.out[0],buttonPin:m.btn[0]})]};
  }else if(id==='esp32c3_supermini'){
    if(CHIP==='ESP32-C3')p={led:8,low:true,ctrl:9,n:1,ch:[emptyCh('Switch 1',{relayPin:4,buttonPin:5})]};
    else p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:1,ch:[emptyCh('Switch 1',{relayPin:m.out[0],buttonPin:m.btn[0]})]};
  }else if(id==='sonoff_basic'){
    if(CHIP==='ESP32')p={led:13,low:true,ctrl:0,n:1,ch:[emptyCh('Relay 1',{relayPin:12,buttonPin:-1})]};
    else p={led:-1,low:false,ctrl:m.ctrl,n:1,ch:[emptyCh('Relay 1',{relayPin:m.out[0],buttonPin:-1})]};
  }else if(id==='relay_4ch'){
    if(CHIP==='ESP32'){
      p={led:2,low:false,ctrl:0,n:4,ch:[
        emptyCh('Switch 1',{relayPin:26,activeLow:true,buttonPin:14}),
        emptyCh('Switch 2',{relayPin:25,activeLow:true,buttonPin:27}),
        emptyCh('Switch 3',{relayPin:33,activeLow:true,buttonPin:16}),
        emptyCh('Switch 4',{relayPin:32,activeLow:true,buttonPin:17})
      ]};
    }else{
      p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:4,ch:[]};
      for(var r=0;r<4;r++)p.ch.push(emptyCh('Switch '+(r+1),{relayPin:m.out[r],activeLow:true,buttonPin:m.btn[r]}));
    }
  }else if(id==='pwm_dimmer'){
    var pin=(CHIP==='ESP32')?25:4;
    var ctrl=(CHIP==='ESP32-C3'||CHIP==='ESP32-C6')?9:0;
    p={led:-1,low:false,ctrl:ctrl,n:1,ch:[emptyCh('Dimmer',{type:3,relayPin:pin,buttonPin:-1})]};
  }else if(id==='rgb_pixel'){
    var dataPin=(CHIP==='ESP32')?23:m.out[0];
    p={led:-1,low:false,ctrl:m.ctrl,n:1,ch:[emptyCh('LED Strip',{type:4,relayPin:dataPin,pxn:30,pxt:'GRBCW'})]};
  }else if(id==='smart_fan'){
    p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:1,ch:[emptyCh('Smart Fan',{type:5,sub:0,relayPin:m.out[0],buttonPin:m.btn[0]})]};
  }else if(id==='curtain_2relay'){
    p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:1,ch:[emptyCh('Curtain',{type:6,relayPin:m.out[0],aux:m.out[1],trv:15,buttonPin:m.btn[0]})]};
  }else if(id==='garage_door'){
    p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:1,ch:[emptyCh('Garage Door',{type:7,relayPin:m.out[0],aux:m.btn[0],trv:15,pls:500,buttonPin:m.btn[1]})]};
  }else if(id==='env_sensor_dht22'){
    p={led:m.led,low:m.ledLow,ctrl:m.ctrl,n:1,ch:[emptyCh('Temp / Humidity',{type:10,sub:0,relayPin:m.out[0],buttonPin:-1})]};
  }else if(id==='env_sensor_i2c'){
    p={led:m.led,low:m.ledLow,ctrl:m.ctrl,sda:m.i2c[0],scl:m.i2c[1],n:1,ch:[emptyCh('Temp / Humidity',{type:10,sub:3,relayPin:-1,buttonPin:-1})]};
  }
  if(!p)return;
  appCfg.presetId=id;
  $('cfgLedPin').value=p.led;
  $('cfgLedLow').checked=!!p.low;
  $('cfgCtrlPin').value=p.ctrl;
  $('cfgSda').value=(p.sda===undefined?-1:p.sda);
  $('cfgScl').value=(p.scl===undefined?-1:p.scl);
  $('cfgNumCh').value=p.n;
  appCfg.statusLedPin=p.led;
  appCfg.statusLedActiveLow=!!p.low;
  appCfg.controlBtnPin=p.ctrl;
  appCfg.sda=$('cfgSda').value;
  appCfg.scl=$('cfgScl').value;
  for(var i=0;i<4;i++){
    appCfg.channels[i]=(i<p.ch.length)?p.ch[i]:emptyCh('Switch '+(i+1),{enabled:false});
  }
  renderChannelEditors(false);
  showToast(T('เติมค่าตามเทมเพลตแล้ว กดบันทึกเพื่อใช้งาน','Preset applied. Click Save to apply.'));
}

function saveConfig(){
  if(!appCfg)return;
  var c=collectConfig();
  var payload={
    deviceName:c.deviceName,
    hostName:c.hostName,
    presetId:c.presetId,
    statusLedPin:c.statusLedPin,
    statusLedActiveLow:!!c.statusLedActiveLow,
    controlBtnPin:c.controlBtnPin,
    numChannels:c.numChannels,
    sda:c.sda,
    scl:c.scl,
    recoverMin:c.recoverMin,
    channels:c.channels.slice(0,c.numChannels).map(function(ch){
      return {
        enabled:!!ch.enabled,
        name:ch.name,
        type:parseInt(ch.type,10)||0,
        relayPin:parseInt(ch.relayPin,10),
        activeLow:!!ch.activeLow,
        powerOnState:parseInt(ch.powerOnState,10)||0,
        buttonPin:parseInt(ch.buttonPin,10),
        buttonMode:parseInt(ch.buttonMode,10)||0,
        sub:parseInt(ch.sub,10)||0,
        aux:parseInt(ch.aux,10),
        trv:parseInt(ch.trv,10)||15,
        pls:parseInt(ch.pls,10)||500,
        pxn:parseInt(ch.pxn,10)||30,
        pxt:ch.pxt||'GRB'
      };
    })
  };
  payload.channels.forEach(function(ch){
    if(isNaN(ch.relayPin))ch.relayPin=-1;
    if(isNaN(ch.buttonPin))ch.buttonPin=-1;
    if(isNaN(ch.aux))ch.aux=-1;
  });
  var newPwd=$('cfgNewPwd').value;
  if($('cfgClearPwd').checked)payload.adminPassword='';
  else if(newPwd.length>0)payload.adminPassword=newPwd;
  var msg=$('cfgMsg');
  msg.className='msg';
  msg.textContent=T('กำลังบันทึก...','Saving...');
  fetch('/api/config',{method:'POST',headers:{'Content-Type':'application/json','X-Admin-Password':getAdminPwd()},body:JSON.stringify(payload)})
  .then(function(r){return r.json().then(function(d){return {status:r.status,data:d};});})
  .then(function(res){
    if(res.status>=200&&res.status<300&&res.data&&res.data.ok){
      msg.className='msg ok';
      msg.textContent=(res.data.message||T('บันทึกแล้ว','Saved'));
      showToast(T('บันทึกการตั้งค่าแล้ว กำลังรีบูต...','Settings saved. Rebooting...'));
      if($('cfgClearPwd').checked){$('adminPwd').value='';}
      else if(newPwd.length>0){$('adminPwd').value=newPwd;}
      setTimeout(function(){location.reload();},9000);
    }else{
      msg.className='msg err';
      msg.textContent=(res.data&&res.data.message)?res.data.message:T('บันทึกไม่สำเร็จ','Save failed');
      showToast(msg.textContent,true);
    }
  }).catch(function(){
    msg.className='msg err';
    msg.textContent=T('เชื่อมต่ออุปกรณ์ไม่ได้','Device unreachable');
  });
}

function downloadBackup(){
  var headers={};
  var pwd=getAdminPwd();
  if(pwd)headers['X-Admin-Password']=pwd;
  fetch('/api/backup',{cache:'no-store',headers:headers}).then(function(r){
    if(!r.ok)return r.json().then(function(d){throw new Error((d&&d.message)||T('ดาวน์โหลดไม่สำเร็จ','Download failed'));});
    return r.blob();
  }).then(function(blob){
    var host=(appCfg&&appCfg.hostName)||(liveStatus&&liveStatus.hostName)||'domuskit';
    var a=document.createElement('a');
    var url=URL.createObjectURL(blob);
    a.href=url;
    a.download='domuskit-backup-'+host+'.json';
    document.body.appendChild(a);
    a.click();
    document.body.removeChild(a);
    setTimeout(function(){URL.revokeObjectURL(url);},2000);
    showToast(T('ดาวน์โหลดไฟล์สำรองข้อมูลแล้ว','Backup downloaded'));
  }).catch(function(e){showToast(e.message||T('ดาวน์โหลดไม่สำเร็จ','Download failed'),true);});
}

function restoreBackup(){
  var fileEl=$('restoreFile'), msg=$('restoreMsg');
  var file=fileEl&&fileEl.files?fileEl.files[0]:null;
  if(!file){msg.className='msg err';msg.textContent=T('กรุณาเลือกไฟล์สำรองข้อมูล .json','Please choose a .json backup file');return;}
  if(!confirm(T('กู้คืน/โคลนการตั้งค่าจากไฟล์และรีบูตอุปกรณ์?','Restore/clone settings from file and reboot the device?')))return;
  msg.className='msg';
  msg.textContent=T('กำลังอ่านไฟล์...','Reading file...');
  var reader=new FileReader();
  reader.onload=function(){
    var obj;
    try{obj=JSON.parse(String(reader.result));}
    catch(e){msg.className='msg err';msg.textContent=T('ไฟล์ JSON ไม่ถูกต้อง','Invalid JSON file');showToast(msg.textContent,true);return;}
    obj.restorePairing=$('restorePairing').checked;
    msg.textContent=T('กำลังกู้คืน...','Restoring...');
    fetch('/api/restore',{method:'POST',headers:{'Content-Type':'application/json','X-Admin-Password':getAdminPwd()},body:JSON.stringify(obj)})
    .then(function(r){return r.json().then(function(d){return {status:r.status,data:d};});})
    .then(function(res){
      if(res.status>=200&&res.status<300&&res.data&&res.data.ok){
        msg.className='msg ok';
        msg.textContent=(res.data.message||T('กู้คืนข้อมูลแล้ว กำลังรีบูต...','Restored. Rebooting...'));
        showToast(T('กู้คืนข้อมูลสำเร็จ กำลังรีบูต...','Restore complete. Rebooting...'));
        setTimeout(function(){location.reload();},9000);
      }else{
        msg.className='msg err';
        msg.textContent=(res.data&&res.data.message)?res.data.message:T('กู้คืนไม่สำเร็จ','Restore failed');
        showToast(msg.textContent,true);
      }
    }).catch(function(){
      msg.className='msg err';
      msg.textContent=T('เชื่อมต่ออุปกรณ์ไม่ได้','Device unreachable');
      showToast(msg.textContent,true);
    });
  };
  reader.onerror=function(){msg.className='msg err';msg.textContent=T('อ่านไฟล์ไม่ได้','Cannot read file');};
  reader.readAsText(file);
}

function setOtaBusy(busy){
  otaBusy=!!busy;
  if($('otaBtn'))$('otaBtn').disabled=busy;
  if($('onlineOtaBtn'))$('onlineOtaBtn').disabled=busy;
  if($('checkOnlineBtn'))$('checkOnlineBtn').disabled=busy;
}

function uploadOta(){
  if(otaBusy)return;
  var file=$('otaFile').files[0];
  var msg=$('otaMsg');
  if(!file){msg.className='msg err';msg.textContent=T('กรุณาเลือกไฟล์ .ota.bin','Please choose a .ota.bin file');return;}
  if(!confirm(T('อัปเดตเฟิร์มแวร์และรีบูตอุปกรณ์?','Upload firmware and reboot the device?')))return;
  uploadOtaBlob(file,file.name,0);
}

function uploadOtaBlob(blob,filename,startPct){
  var msg=$('otaMsg'), bar=$('otaBar');
  startPct=clamp(startPct||0,0,100);
  var span=100-startPct;
  var fd=new FormData();
  fd.append('firmware',blob,filename);
  var xhr=new XMLHttpRequest();
  xhr.open('POST','/ota',true);
  xhr.setRequestHeader('X-Admin-Password',getAdminPwd());
  setOtaBusy(true);
  bar.style.width=startPct+'%';
  msg.className='msg';
  msg.textContent=T('กำลังอัปโหลด...','Uploading...');
  xhr.upload.onprogress=function(e){
    if(e.lengthComputable){
      var p=Math.round(startPct+(e.loaded/e.total)*span);
      bar.style.width=p+'%';
      msg.textContent=T('กำลังแฟลช ','Flashing ')+p+'%';
    }
  };
  xhr.onload=function(){
    var data=null;
    try{data=JSON.parse(xhr.responseText);}catch(e){}
    if(xhr.status>=200&&xhr.status<300&&data&&data.ok){
      bar.style.width='100%';
      msg.className='msg ok';
      msg.textContent=T('อัปเดตสำเร็จ กำลังรีบูต...','Update successful. Rebooting...');
      showToast(T('อัปเดตเฟิร์มแวร์สำเร็จ','Firmware updated'));
    }else{
      setOtaBusy(false);
      msg.className='msg err';
      msg.textContent=(data&&data.message)?data.message:T('อัปโหลดไม่สำเร็จ','Upload failed');
      showToast(msg.textContent,true);
    }
  };
  xhr.onerror=function(){
    setOtaBusy(false);
    msg.className='msg err';
    msg.textContent=T('การเชื่อมต่อล้มเหลว','Connection failed');
    showToast(msg.textContent,true);
  };
  xhr.send(fd);
}

function renderOnlineInfo(m){
  var info=$('otaOnlineMsg'), badge=$('otaOnlineBadge'), btn=$('onlineOtaBtn');
  if(!info||!badge||!btn)return;
  var cur=(liveStatus&&liveStatus.version)||'';
  var cmp=cmpSemver(m.version,cur);
  if(cmp>0){
    info.innerHTML='<span class="th">พบเวอร์ชันใหม่ <b>v'+escHtml(m.version)+'</b> (อุปกรณ์เครื่องนี้ v'+escHtml(cur)+')</span><span class="en">New version <b>v'+escHtml(m.version)+'</b> available (this device v'+escHtml(cur)+')</span>';
    badge.className='badge warn';
    badge.textContent=T('มีอัปเดต v'+m.version,'Update v'+m.version);
  }else if(cmp===0){
    info.innerHTML='<span class="th">อุปกรณ์เป็นเวอร์ชันล่าสุดแล้ว (v'+escHtml(cur)+') · สามารถอัปเดตออนไลน์ซ้ำได้</span><span class="en">Device is up to date (v'+escHtml(cur)+') · online reinstall available</span>';
    badge.className='badge ok';
    badge.textContent=T('ล่าสุด','Up to date');
  }else{
    info.innerHTML='<span class="th">อุปกรณ์ใหม่กว่า manifest ออนไลน์ (อุปกรณ์ v'+escHtml(cur)+', ออนไลน์ v'+escHtml(m.version)+')</span><span class="en">Device is newer than online manifest (device v'+escHtml(cur)+', online v'+escHtml(m.version)+')</span>';
    badge.className='badge info';
    badge.textContent=T('ใหม่กว่า','Newer');
  }
  btn.style.display='';
  btn.innerHTML='<span class="th">อัปเดตออนไลน์ 1 คลิก'+(cmp>0?' (v'+escHtml(m.version)+')':'')+'</span><span class="en">1-Click Online Update'+(cmp>0?' (v'+escHtml(m.version)+')':'')+'</span>';
}

function checkOnlineUpdate(manual){
  var info=$('otaOnlineMsg'), badge=$('otaOnlineBadge'), btn=$('onlineOtaBtn');
  if(manual&&info){info.textContent=T('กำลังเช็กเวอร์ชัน...','Checking version...');}
  fetch('https://anekhirun.github.io/Domus-Kit/manifest.json?t='+Date.now(),{cache:'no-store'})
  .then(function(r){if(!r.ok)throw new Error('HTTP '+r.status);return r.json();})
  .then(function(m){
    if(!m||!m.version)throw new Error('bad manifest');
    onlineManifest=m;
    renderOnlineInfo(m);
  }).catch(function(){
    onlineManifest=null;
    if(info)info.innerHTML='<span class="th">ตรวจสอบออนไลน์ไม่ได้ (อาจออฟไลน์)</span><span class="en">Cannot check online (offline?)</span>';
    if(badge){badge.className='badge';badge.textContent='-';}
    if(btn)btn.style.display='none';
    if(manual)showToast(T('ตรวจสอบออนไลน์ไม่ได้','Online check failed'),true);
  });
}

function startOnlineUpdate(){
  if(otaBusy)return;
  var slug=(liveStatus&&liveStatus.chipSlug)||'';
  if(!slug){
    if(CHIP.indexOf('C3')>=0)slug='esp32c3';
    else if(CHIP.indexOf('S3')>=0)slug='esp32s3';
    else if(CHIP.indexOf('C6')>=0)slug='esp32c6';
    else slug='esp32';
  }
  var ver=(onlineManifest&&onlineManifest.version)?(' v'+onlineManifest.version):'';
  if(!confirm(T('ดาวน์โหลดและอัปเดตเฟิร์มแวร์ออนไลน์'+ver+' และรีบูตอุปกรณ์?','Download and flash online firmware'+ver+' and reboot the device?')))return;
  var url='https://anekhirun.github.io/Domus-Kit/firmware/domuskit-'+slug+'.ota.bin';
  var msg=$('otaMsg'), bar=$('otaBar');
  setOtaBusy(true);
  bar.style.width='0%';
  msg.className='msg';
  msg.textContent=T('กำลังดาวน์โหลดเฟิร์มแวร์...','Downloading firmware...');
  var xhr=new XMLHttpRequest();
  xhr.open('GET',url,true);
  xhr.responseType='arraybuffer';
  xhr.onprogress=function(e){
    if(e.lengthComputable){
      var pct=e.total>0?Math.round((e.loaded/e.total)*100):0;
      bar.style.width=Math.round(pct*0.5)+'%';
      msg.textContent=T('กำลังดาวน์โหลด ','Downloading ')+pct+'%';
    }
  };
  xhr.onload=function(){
    if(xhr.status>=200&&xhr.status<300&&xhr.response){
      var blob=new Blob([xhr.response],{type:'application/octet-stream'});
      uploadOtaBlob(blob,'domuskit-'+slug+'.ota.bin',50);
    }else{
      setOtaBusy(false);
      msg.className='msg err';
      msg.textContent=T('ไม่พบไฟล์เฟิร์มแวร์ออนไลน์ (HTTP '+xhr.status+')','Online firmware not found (HTTP '+xhr.status+')');
      showToast(msg.textContent,true);
    }
  };
  xhr.onerror=function(){
    setOtaBusy(false);
    msg.className='msg err';
    msg.textContent=T('ดาวน์โหลดไม่สำเร็จ (ออฟไลน์?)','Download failed (offline?)');
    showToast(msg.textContent,true);
  };
  xhr.send();
}

function refreshLogs(){
  fetch('/api/logs',{cache:'no-store'}).then(function(r){return r.json();}).then(function(d){
    if(!d||!d.ok)return;
    if($('diagUp'))$('diagUp').textContent=fmtUptime(d.uptime!==undefined?d.uptime:d.uptimeSec);
    if($('diagMinHeap'))$('diagMinHeap').textContent=Math.round((Number(d.minHeap)||0)/1024)+' KB';
    if($('diagFreeHeap'))$('diagFreeHeap').textContent=Math.round((Number(d.freeHeap)||0)/1024)+' KB';
    if($('diagReset'))$('diagReset').textContent=d.resetReason||'-';
    var box=$('logList');
    if(!box)return;
    var logs=d.logs||[];
    if(!logs.length){box.innerHTML='<div class="empty">'+T('ยังไม่มีบันทึก','No log entries yet')+'</div>';return;}
    var html='';
    for(var i=0;i<logs.length&&i<30;i++){
      var e=logs[i];
      html+='<div class="logrow"><span class="logt">+'+fmtUptime(e.uptimeSec)+'</span><span class="logm">'+escHtml(e.message||'')+'</span></div>';
    }
    box.innerHTML=html;
  }).catch(function(){});
}

(function(){
  var l=null;
  try{l=localStorage.getItem('dk_lang');}catch(e){}
  if(l!=='th'&&l!=='en')l=((navigator.language||'en').toLowerCase().indexOf('th')===0)?'th':'en';
  setLang(l);
  initPwd();
  refreshStatus();
  loadConfig();
  refreshLogs();
  setInterval(refreshStatus,3000);
  setInterval(refreshLogs,15000);
})();
</script>
</body>
</html>
)DKHTML";

static void handleRoot() {
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send_P(200, "text/html; charset=utf-8", MAIN_PAGE);
}

static void handleNotFound() {
  sendJson(404, errorJson("not_found", "ไม่พบหน้านี้ / Not found"));
}

static void handleQrSvg() {
  String svg = domusKit.getQRSvg(180);
  if (svg.length() == 0) {
    sendJson(404, errorJson("qr_not_ready", "QR ยังไม่พร้อม กรุณารอสักครู่ / QR code is not ready yet"));
    return;
  }
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(200, "image/svg+xml; charset=utf-8", svg);
}

static void handleStatus() {
  int controllers = 0;
  for (auto it = domusKit.controllerListBegin(); it != domusKit.controllerListEnd(); ++it) {
    controllers++;
  }
  bool paired = controllers > 0;
  bool windowOpen = domusKit.getAdditionalPairing();
  const char *setupCode = domusKit.getSetupCode();
  const char *setupId = domusKit.getQRID();
  bool wifi = (WiFi.status() == WL_CONNECTED);

  String j;
  j.reserve(1500);
  j += "{\"ok\":true,\"deviceName\":\"";
  j += Utils::escapeJSONString(appCfg.deviceName);
  j += "\",\"hostName\":\"";
  j += Utils::escapeJSONString(appCfg.hostName);
  j += "\",\"chip\":\"";
  j += Utils::escapeJSONString(appChipName());
  j += "\",\"chipSlug\":\"";
  j += Utils::escapeJSONString(appChipSlug());
  j += "\",\"version\":\"";
  j += Utils::escapeJSONString(DOMUSKIT_VERSION);
  j += "\",\"wifiConnected\":";
  j += (wifi ? "true" : "false");
  j += ",\"wifiSsid\":\"";
  j += Utils::escapeJSONString(wifi ? WiFi.SSID().c_str() : "");
  j += "\",\"wifiRssi\":";
  j += String(wifi ? (int)WiFi.RSSI() : 0);
  j += ",\"ip\":\"";
  j += Utils::escapeJSONString(WiFi.localIP().toString().c_str());
  j += "\",\"uptime\":";
  j += String((unsigned long)(millis() / 1000));
  j += ",\"freeHeap\":";
  j += String((unsigned long)ESP.getFreeHeap());
  j += ",\"minHeap\":";
  j += String((unsigned long)ESP.getMinFreeHeap());
  j += ",\"resetReason\":\"";
  j += Utils::escapeJSONString(Utils::resetReason());
  j += "\",\"recoverMin\":";
  j += String((int)appCfg.autoRecoverMin);
  j += ",\"paired\":";
  j += (paired ? "true" : "false");
  j += ",\"controllers\":";
  j += String(controllers);
  j += ",\"pairingWindow\":";
  j += (windowOpen ? "true" : "false");
  j += ",\"hasPassword\":";
  j += (appCfg.adminPassword[0] ? "true" : "false");
  j += ",\"setupCode\":\"";
  j += Utils::escapeJSONString(setupCode ? setupCode : "");
  j += "\",\"setupId\":\"";
  j += Utils::escapeJSONString(setupId ? setupId : "");
  j += "\",\"channels\":[";

  bool firstCh = true;
  for (int i = 0; i < appCfg.numChannels; i++) {
    AppChannelControl *ctrl = getChannelControl(i);
    if (!ctrl) continue;
    if (!firstCh) j += ',';
    firstCh = false;
    j += "{\"index\":";
    j += String(i);
    j += ",\"name\":\"";
    j += Utils::escapeJSONString(ctrl->name);
    j += "\",\"type\":";
    j += String((int)ctrl->type);
    ctrl->appendStatusJson(j);
    j += "}";
  }
  j += "]}";
  sendJson(200, j);
}

static void webLogJsonSink(const char *chunk, void *ctx) {
  if (!chunk || !ctx) return;
  String *out = static_cast<String *>(ctx);
  out->concat(chunk);
}

static void handleLogs() {
  String raw;
  raw.reserve(2048);
  domusKit.getWebLogJSON(webLogJsonSink, &raw);

  String j;
  j.reserve(raw.length() + 320);
  j += "{\"ok\":true,\"uptime\":";
  j += String((unsigned long)(millis() / 1000));
  j += ",\"uptimeSec\":";
  j += String((unsigned long)(millis() / 1000));
  j += ",\"minHeap\":";
  j += String((unsigned long)ESP.getMinFreeHeap());
  j += ",\"freeHeap\":";
  j += String((unsigned long)ESP.getFreeHeap());
  j += ",\"resetReason\":\"";
  j += Utils::escapeJSONString(Utils::resetReason());
  j += "\"";
  int idx = raw.indexOf("\"logs\":");
  if (idx >= 0) {
    j += ",";
    j += raw.substring(idx);
  } else {
    j += ",\"logs\":[]}";
  }
  sendJson(200, j);
}

static void handleBackup() {
  String emptyBody;
  String pwd = providedPassword(emptyBody);
  if (!passwordMatches(pwd.c_str())) {
    sendJson(401, errorJson("unauthorized", "รหัสผ่านไม่ถูกต้อง / Invalid password"));
    return;
  }

  char cfgBuf[DK_APP_JSON_MAX];
  size_t n = appCfg.toJson(cfgBuf, sizeof(cfgBuf), true);
  if (n == 0) {
    sendJson(500, errorJson("config_too_large", "การตั้งค่ามีขนาดใหญ่เกินไป / Configuration is too large"));
    return;
  }
  String pairing = domusKit.exportPairingData();
  const char *setupCode = domusKit.getSetupCode();
  const char *setupId = domusKit.getQRID();

  String j;
  j.reserve(n + pairing.length() + 460);
  j += "{\"schema\":1,\"domusKitVersion\":\"";
  j += Utils::escapeJSONString(DOMUSKIT_VERSION);
  j += "\",\"chip\":\"";
  j += Utils::escapeJSONString(appChipName());
  j += "\",\"setupCode\":\"";
  j += Utils::escapeJSONString(setupCode ? setupCode : "");
  j += "\",\"setupId\":\"";
  j += Utils::escapeJSONString(setupId ? setupId : "");
  j += "\",\"pairingData\":\"";
  j += Utils::escapeJSONString(pairing.c_str());
  j += "\",\"config\":";
  j += cfgBuf;
  j += "}";

  webServer.sendHeader("Content-Disposition", "attachment; filename=\"domuskit-backup.json\"");
  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(200, "application/json; charset=utf-8", j);
}

static void handleRestore() {
  String body = webServer.arg("plain");
  String pwd = providedPassword(body);
  if (!passwordMatches(pwd.c_str())) {
    sendJson(401, errorJson("unauthorized", "รหัสผ่านไม่ถูกต้อง / Invalid password"));
    return;
  }
  if (body.length() == 0) {
    sendJson(400, errorJson("bad_request", "ไม่พบไฟล์สำรองข้อมูล / Missing backup file"));
    return;
  }
  if (body.length() > DK_APP_BACKUP_MAX_BYTES) {
    sendJson(400, errorJson("backup_too_large", "ไฟล์สำรองข้อมูลมีขนาดใหญ่เกินไป / Backup file is too large"));
    return;
  }

  char *configJson = (char *)malloc(DK_APP_JSON_MAX);
  char *pairing = (char *)malloc(DK_APP_PAIRING_DATA_MAX);
  if (!configJson || !pairing) {
    free(configJson);
    free(pairing);
    sendJson(500, errorJson("out_of_memory", "หน่วยความจำไม่เพียงพอ / Out of memory"));
    return;
  }

  AppBackupFields meta;
  char err[512];
  if (!appParseBackupJson(body.c_str(), meta, configJson, DK_APP_JSON_MAX,
                          pairing, DK_APP_PAIRING_DATA_MAX, err, sizeof(err))) {
    free(configJson);
    free(pairing);
    sendJson(400, errorJson("invalid_backup", err));
    return;
  }

  AppConfig tempCfg;
  tempCfg.setDefaults();
  if (!tempCfg.fromJson(configJson, NULL, err, sizeof(err))) {
    free(configJson);
    free(pairing);
    sendJson(400, errorJson("invalid_config", err));
    return;
  }
  if (!tempCfg.validate(err, sizeof(err))) {
    free(configJson);
    free(pairing);
    sendJson(400, errorJson("invalid_config", err));
    return;
  }

  if (meta.restorePairing && meta.hasPairingData && pairing[0] != '\0') {
    if (!domusKit.importPairingData(pairing, false)) {
      free(configJson);
      free(pairing);
      sendJson(400, errorJson("invalid_pairing", "ข้อมูลการจับคู่ไม่ถูกต้อง / Invalid pairing data"));
      return;
    }
    if (meta.hasSetupCode || meta.hasSetupId) {
      if (!domusKit.syncPairingSetup(meta.hasSetupCode ? meta.setupCode : NULL,
                                     meta.hasSetupId ? meta.setupId : NULL)) {
        free(configJson);
        free(pairing);
        sendJson(400, errorJson("invalid_setup", "Setup Code หรือ Setup ID ไม่ถูกต้อง / Invalid Setup Code or Setup ID"));
        return;
      }
    }
  }
  free(configJson);
  free(pairing);

  appCfg = tempCfg;
  if (!appCfg.save()) {
    sendJson(500, errorJson("save_failed", "บันทึกลง NVS ไม่สำเร็จ / Failed to save configuration to NVS"));
    return;
  }
  appCfg.setDirty(true);
  LOG0("\n[Web] Backup restored. Rebooting...\n");
  scheduleAction(PENDING_REBOOT, 800);
  sendJson(200, "{\"ok\":true,\"reboot\":true,\"message\":\"กู้คืนข้อมูลแล้ว กำลังรีสตาร์ท... / Restored. Rebooting...\"}");
}

static void handleGetConfig() {
  char buf[DK_APP_JSON_MAX];
  size_t n = appCfg.toJson(buf, sizeof(buf), false);
  if (n == 0) {
    sendJson(500, errorJson("config_too_large", "การตั้งค่ามีขนาดใหญ่เกินไป / Configuration is too large"));
    return;
  }
  String j;
  j.reserve(n + 160);
  j += "{\"ok\":true,\"chip\":\"";
  j += Utils::escapeJSONString(appChipName());
  j += "\",\"version\":\"";
  j += Utils::escapeJSONString(DOMUSKIT_VERSION);
  j += "\",\"hasPassword\":";
  j += (appCfg.adminPassword[0] ? "true" : "false");
  j += ",\"config\":";
  j += buf;
  j += "}";
  sendJson(200, j);
}

static void handlePostConfig() {
  String body = webServer.arg("plain");
  if (body.length() == 0) {
    sendJson(400, errorJson("bad_request", "ไม่พบข้อมูลการตั้งค่า / Missing configuration body"));
    return;
  }
  if (appCfg.adminPassword[0] != '\0') {
    String pwd = providedPassword(body);
    if (!passwordMatches(pwd.c_str())) {
      sendJson(401, errorJson("unauthorized", "รหัสผ่านไม่ถูกต้อง / Invalid password"));
      return;
    }
  }

  AppConfig next = appCfg;
  bool pwdUpdated = false;
  char err[512];
  if (!next.fromJson(body.c_str(), &pwdUpdated, err, sizeof(err))) {
    sendJson(400, errorJson("invalid_config", err));
    return;
  }
  if (!next.validate(err, sizeof(err))) {
    sendJson(400, errorJson("invalid_config", err));
    return;
  }
  if (!next.save()) {
    sendJson(500, errorJson("save_failed", "บันทึกลง NVS ไม่สำเร็จ / Failed to save configuration to NVS"));
    return;
  }
  appCfg = next;
  appCfg.setDirty(true);
  LOG0("\n[Web] Configuration saved. Rebooting...\n");
  scheduleAction(PENDING_REBOOT, 1000);
  sendJson(200, "{\"ok\":true,\"reboot\":true,\"message\":\"บันทึกแล้ว กำลังรีสตาร์ท... / Saved. Rebooting...\"}");
}

static bool parseControlRequest(const char *json, long &channel, bool &hasCh,
                                AppChannelCommand &cmd) {
  hasCh = false;
  AppJsonCursor c(json);
  if (!c.consume('{')) return false;
  c.ws();
  if (c.peek('}')) {
    c.next();
  } else {
    for (;;) {
      char key[24];
      bool overflow = false;
      if (!c.parseString(key, sizeof(key), &overflow) || overflow) return false;
      if (!c.consume(':')) return false;
      long numVal = 0;
      if (!strcmp(key, "channel")) {
        if (!c.parseLong(channel)) return false;
        hasCh = true;
      } else if (!strcmp(key, "on")) {
        if (!c.parseBool(cmd.on)) return false;
        cmd.hasOn = true;
      } else if (!strcmp(key, "brightness")) {
        if (!c.parseLong(numVal)) return false;
        cmd.brightness = (int)numVal;
        cmd.hasBrightness = true;
      } else if (!strcmp(key, "hue")) {
        if (!c.parseLong(numVal)) return false;
        cmd.hue = (int)numVal;
        cmd.hasHue = true;
      } else if (!strcmp(key, "sat")) {
        if (!c.parseLong(numVal)) return false;
        cmd.sat = (int)numVal;
        cmd.hasSat = true;
      } else if (!strcmp(key, "colorTemp")) {
        if (!c.parseLong(numVal)) return false;
        cmd.colorTemp = (int)numVal;
        cmd.hasColorTemp = true;
      } else if (!strcmp(key, "targetPos")) {
        if (!c.parseLong(numVal)) return false;
        cmd.targetPos = (int)numVal;
        cmd.hasTargetPos = true;
      } else if (!strcmp(key, "command")) {
        overflow = false;
        if (!c.parseString(cmd.command, sizeof(cmd.command), &overflow) || overflow) return false;
      } else {
        if (!c.skipValue()) return false;
      }
      c.ws();
      if (c.peek(',')) {
        c.next();
        continue;
      }
      if (c.peek('}')) {
        c.next();
        break;
      }
      return false;
    }
  }
  c.ws();
  return *c.p == '\0';
}

static void handleControl() {
  String body = webServer.arg("plain");
  long channel = -1;
  bool hasCh = false;
  AppChannelCommand cmd;
  if (body.length() == 0 || !parseControlRequest(body.c_str(), channel, hasCh, cmd)) {
    sendJson(400, errorJson("bad_request", "ข้อมูลควบคุมไม่ถูกต้อง / Invalid control request"));
    return;
  }
  if (!hasCh || channel < 0 || channel >= appCfg.numChannels) {
    sendJson(400, errorJson("invalid_channel", "ไม่พบช่องที่ระบุ / Channel not found"));
    return;
  }
  AppChannelControl *ctrl = getChannelControl((int)channel);
  if (!ctrl) {
    sendJson(400, errorJson("invalid_channel", "ช่องนี้ไม่ได้เปิดใช้งาน / Channel is not enabled"));
    return;
  }
  if (!cmd.hasAny()) {
    sendJson(400, errorJson("bad_request", "ต้องระบุคำสั่งควบคุม / Must provide a control parameter"));
    return;
  }
  if (!ctrl->control(cmd)) {
    sendJson(400, errorJson("unsupported_control", "ช่องนี้ไม่รองรับคำสั่งดังกล่าว / Unsupported control for this channel"));
    return;
  }

  String j;
  j.reserve(360);
  j += "{\"ok\":true,\"channel\":";
  j += String((long)channel);
  ctrl->appendStatusJson(j);
  j += "}";
  sendJson(200, j);
}

static void handleAction() {
  String body = webServer.arg("plain");
  char action[24];
  if (body.length() == 0 || !getJsonStringField(body.c_str(), "action", action, sizeof(action))) {
    sendJson(400, errorJson("bad_request", "ไม่พบคำสั่ง / Missing action"));
    return;
  }

  bool protectedAction = (strcmp(action, "pair_window") != 0 && strcmp(action, "close_pairing") != 0);
  if (protectedAction && appCfg.adminPassword[0] != '\0') {
    String pwd = providedPassword(body);
    if (!passwordMatches(pwd.c_str())) {
      sendJson(401, errorJson("unauthorized", "รหัสผ่านไม่ถูกต้อง / Invalid password"));
      return;
    }
  }

  if (!strcmp(action, "pair_window")) {
    domusKit.setAdditionalPairing(true, 180, true);
    sendJson(200, "{\"ok\":true,\"action\":\"pair_window\",\"seconds\":180,\"message\":\"เปิดหน้าต่างจับคู่ 3 นาทีแล้ว / Pairing window opened for 3 minutes\"}");
  } else if (!strcmp(action, "close_pairing")) {
    domusKit.setAdditionalPairing(false, 0, true);
    sendJson(200, "{\"ok\":true,\"action\":\"close_pairing\",\"message\":\"ปิดหน้าต่างจับคู่แล้ว / Pairing window closed\"}");
  } else if (!strcmp(action, "unpair")) {
    domusKit.processSerialCommand("U");
    sendJson(200, "{\"ok\":true,\"action\":\"unpair\",\"message\":\"ล้างข้อมูลจับคู่ HomeKit แล้ว / HomeKit pairing data removed\"}");
  } else if (!strcmp(action, "reboot")) {
    scheduleAction(PENDING_REBOOT, 500);
    sendJson(200, "{\"ok\":true,\"action\":\"reboot\",\"message\":\"กำลังรีบูต... / Rebooting...\"}");
  } else if (!strcmp(action, "factory_reset")) {
    scheduleAction(PENDING_FACTORY_RESET, 800);
    sendJson(200, "{\"ok\":true,\"action\":\"factory_reset\",\"message\":\"ล้างข้อมูลทั้งหมดและรีบูต... / Factory reset and rebooting...\"}");
  } else if (!strcmp(action, "start_ap")) {
    scheduleAction(PENDING_START_AP, 500);
    sendJson(200, "{\"ok\":true,\"action\":\"start_ap\",\"message\":\"กำลังเปิด Setup Access Point... / Starting Setup Access Point...\"}");
  } else {
    sendJson(400, errorJson("unknown_action", "ไม่รู้จักคำสั่งนี้ / Unknown action"));
  }
}

static String formatSetupCode(const char *code) {
  if (!code || strlen(code) != 8) return String("---");
  String s;
  s.reserve(10);
  s += code[0];
  s += code[1];
  s += code[2];
  s += '-';
  s += code[3];
  s += code[4];
  s += '-';
  s += code[5];
  s += code[6];
  s += code[7];
  return s;
}

static void handlePrintLabel() {
  String svg = domusKit.getQRSvg(180);
  String code = formatSetupCode(domusKit.getSetupCode());
  String html;
  html.reserve(svg.length() + 2600);

  html += "<!doctype html><html lang=\"th\"><head><meta charset=\"utf-8\">";
  html += "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">";
  html += "<title>DomusKit QR Label</title><style>";
  html += "*{box-sizing:border-box}";
  html += "body{margin:0;font-family:-apple-system,BlinkMacSystemFont,'Segoe UI',Roboto,'Noto Sans Thai','Leelawadee UI',Tahoma,sans-serif;background:#eef2ff;color:#0f172a;min-height:100vh;display:flex;flex-direction:column;align-items:center;justify-content:center;gap:16px;padding:20px}";
  html += ".toolbar{display:flex;gap:8px;flex-wrap:wrap;justify-content:center}";
  html += ".toolbar button,.toolbar a{border:0;border-radius:12px;padding:11px 18px;font:inherit;font-weight:800;font-size:14px;cursor:pointer;background:#2563eb;color:#fff;text-decoration:none}";
  html += ".toolbar a{background:#fff;color:#0f172a;border:1px solid #cbd5e1}";
  html += ".label{width:360px;max-width:100%;background:#fff;border:2px solid #0f172a;border-radius:24px;padding:18px 20px 15px;text-align:center;box-shadow:0 18px 40px rgba(15,23,42,.14)}";
  html += ".hdr{display:flex;align-items:center;justify-content:space-between;gap:10px;text-align:left}";
  html += ".homebadge{display:flex;align-items:center;gap:8px;font-weight:900;font-size:14px}";
  html += ".homebadge svg{width:27px;height:27px;flex:0 0 auto}";
  html += ".model{font-size:10.5px;color:#64748b;font-weight:800;letter-spacing:.04em;text-align:right}";
  html += ".name{font-size:18px;font-weight:900;margin:9px 0 1px;overflow-wrap:anywhere}";
  html += ".hint{font-size:11.5px;color:#475569;margin-bottom:2px}";
  html += ".qr{width:190px;height:190px;margin:6px auto 3px;display:flex;align-items:center;justify-content:center}";
  html += ".qr svg{width:100%;height:100%;display:block}";
  html += ".code{font-size:27px;font-weight:900;letter-spacing:3px;font-variant-numeric:tabular-nums;margin:3px 0 2px}";
  html += ".meta{display:flex;justify-content:space-between;gap:8px;font-size:10.5px;color:#475569;border-top:1px solid #e2e8f0;padding-top:8px;margin-top:6px;font-weight:600}";
  html += ".err{color:#b91c1c;font-weight:800;padding:36px 0}";
  html += "@media print{body{background:#fff;display:block;padding:0;min-height:0}.toolbar{display:none!important}.label{width:90mm;max-width:90mm;border:2px solid #111;border-radius:16px;box-shadow:none;margin:0 auto;padding:5mm}.qr{width:48mm;height:48mm}.code{font-size:24pt}}";
  html += "</style></head><body>";
  html += "<div class=\"toolbar\"><button type=\"button\" onclick=\"window.print()\">พิมพ์ / Print</button><a href=\"/\">← กลับ / Back</a></div>";
  html += "<div class=\"label\">";
  html += "<div class=\"hdr\"><div class=\"homebadge\">";
  html += "<svg viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"#0f172a\" stroke-width=\"1.8\" stroke-linecap=\"round\" stroke-linejoin=\"round\"><path d=\"M3 10.5L12 3l9 7.5\"/><path d=\"M5 9.5V21h5v-6h4v6h5V9.5\"/></svg>";
  html += "<span>Apple Home</span></div>";
  html += "<div class=\"model\">DOMUSKIT · ";
  html += Utils::escapeHTML(appChipName());
  html += "</div></div>";
  html += "<div class=\"name\">";
  html += Utils::escapeHTML(appCfg.deviceName);
  html += "</div>";
  html += "<div class=\"hint\">สแกนเพื่อเพิ่มอุปกรณ์ · Scan to add accessory</div>";
  html += "<div class=\"qr\">";
  if (svg.length() > 0) {
    html += svg;
  } else {
    html += "<div class=\"err\">QR ยังไม่พร้อม / QR not ready</div>";
  }
  html += "</div>";
  html += "<div class=\"code\">";
  html += code;
  html += "</div>";
  html += "<div class=\"meta\"><span>Setup ID: ";
  html += Utils::escapeHTML(domusKit.getQRID());
  html += "</span><span>v";
  html += Utils::escapeHTML(DOMUSKIT_VERSION);
  html += "</span></div>";
  html += "</div></body></html>";

  webServer.sendHeader("Cache-Control", "no-store");
  webServer.send(200, "text/html; charset=utf-8", html);
}

static void handleOtaUpload() {
  HTTPUpload &upload = webServer.upload();

  if (upload.status == UPLOAD_FILE_START) {
    resetOtaState();
    String pwd = webServer.header("X-Admin-Password");
    if (pwd.length() == 0 && webServer.hasArg("pwd")) {
      pwd = webServer.arg("pwd");
    }
    otaAuthorized = passwordMatches(pwd.c_str());
    if (!otaAuthorized) {
      otaErr = OTA_ERR_AUTH;
      return;
    }
    otaReceived = true;
    return;
  }

  if (upload.status == UPLOAD_FILE_WRITE) {
    if (!otaAuthorized || otaErr != OTA_OK) return;
    const uint8_t *data = upload.buf;
    size_t len = upload.currentSize;
    if (len == 0) return;
    otaReceived = true;

    size_t offset = 0;
    if (!otaMagicChecked) {
      size_t need = OTA_PREFIX_LEN - otaPrefixLen;
      size_t take = (len < need) ? len : need;
      memcpy(otaPrefix + otaPrefixLen, data, take);
      otaPrefixLen += take;
      offset = take;

      if (otaPrefixLen >= OTA_PREFIX_LEN) {
        if (memcmp(otaPrefix + OTA_MAGIC_OFFSET, OTA_MAGIC_PADDED, sizeof(SpanPartition)) != 0) {
          otaErr = OTA_ERR_MAGIC;
          Update.abort();
          return;
        }
        if (!Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH)) {
          otaErr = OTA_ERR_BEGIN;
          return;
        }
        otaUpdateBegun = true;
        size_t wrote = Update.write(otaPrefix, otaPrefixLen);
        if (wrote != otaPrefixLen) {
          otaErr = OTA_ERR_WRITE;
          Update.abort();
          otaUpdateBegun = false;
          return;
        }
        otaMagicChecked = true;
      }
    }

    if (otaMagicChecked && offset < len) {
      size_t remaining = len - offset;
      size_t wrote = Update.write((uint8_t *)(data + offset), remaining);
      if (wrote != remaining) {
        otaErr = OTA_ERR_WRITE;
        Update.abort();
        otaUpdateBegun = false;
        return;
      }
    }
    domusKit.resetWatchdog();
    return;
  }

  if (upload.status == UPLOAD_FILE_END) {
    if (!otaAuthorized) {
      if (otaUpdateBegun) {
        Update.abort();
        otaUpdateBegun = false;
      }
      return;
    }
    if (otaErr != OTA_OK) {
      if (otaUpdateBegun) {
        Update.abort();
        otaUpdateBegun = false;
      }
      return;
    }
    if (!otaMagicChecked || !otaUpdateBegun) {
      otaErr = OTA_ERR_MAGIC;
      Update.abort();
      return;
    }
    if (!Update.end(true)) {
      otaErr = OTA_ERR_END;
      Update.abort();
      otaUpdateBegun = false;
      return;
    }
    otaUpdateBegun = false;
    otaUploadOk = true;
    domusKit.resetWatchdog();
    return;
  }

  if (upload.status == UPLOAD_FILE_ABORTED) {
    if (otaUpdateBegun) {
      Update.abort();
      otaUpdateBegun = false;
    }
    if (otaAuthorized && otaErr == OTA_OK) {
      otaErr = OTA_ERR_ABORTED;
    }
    return;
  }
}

static void handleOtaDone() {
  if (!otaAuthorized || otaErr == OTA_ERR_AUTH) {
    resetOtaState();
    sendJson(401, errorJson("unauthorized", "รหัสผ่านไม่ถูกต้อง / Invalid password"));
    return;
  }
  if (otaErr == OTA_ERR_MAGIC) {
    resetOtaState();
    sendJson(400, errorJson("invalid_firmware", OTA_BAD_FILE_MSG));
    return;
  }
  if (otaErr == OTA_ERR_BEGIN) {
    resetOtaState();
    sendJson(500, errorJson("ota_begin_failed", "เริ่มการอัปเดตไม่สำเร็จ / Unable to begin OTA update"));
    return;
  }
  if (otaErr == OTA_ERR_WRITE) {
    resetOtaState();
    sendJson(500, errorJson("ota_write_failed", "เขียนเฟิร์มแวร์ไม่สำเร็จ / Failed to write firmware"));
    return;
  }
  if (otaErr == OTA_ERR_END) {
    resetOtaState();
    sendJson(500, errorJson("ota_end_failed", "ตรวจสอบเฟิร์มแวร์ไม่สำเร็จ / Failed to finalize firmware"));
    return;
  }
  if (otaErr == OTA_ERR_ABORTED) {
    resetOtaState();
    sendJson(400, errorJson("ota_aborted", "การอัปโหลดถูกยกเลิก / Upload aborted"));
    return;
  }
  if (!otaUploadOk || !otaReceived) {
    resetOtaState();
    sendJson(400, errorJson("no_firmware", "ไม่พบไฟล์เฟิร์มแวร์ / No firmware file received"));
    return;
  }

  LOG0("\n[Web] OTA update complete. Rebooting...\n");
  otaUploadOk = false;
  otaAuthorized = false;
  otaReceived = false;
  scheduleAction(PENDING_REBOOT, 600);
  sendJson(200, "{\"ok\":true}");
}

static void stopServer() {
  if (webServerRunning) {
    webServer.stop();
    webServerRunning = false;
  }
}

static void startServer() {
  if (!webServerRunning) {
    webServer.begin();
    webServerRunning = true;
  }
}

static void handleStatusChange(HS_STATUS status) {
  if (status == HS_AP_STARTED) {
    // Free port 80 before DomusKit's built-in captive portal binds its own server.
    apPortalActive = true;
    stopServer();
    return;
  }
  if (status == HS_AP_TERMINATED) {
    apPortalActive = false;
  }
  if (!apPortalActive && !webServerRunning &&
      (status == HS_WIFI_CONNECTING || status == HS_PAIRING_NEEDED ||
       status == HS_PAIRED || status == HS_CONNECTED)) {
    // Bring the configuration/OTA web UI back on port 80 once the network is up.
    startServer();
  }
}

static void pollPending() {
  if (pendingAction == PENDING_NONE) return;
  if ((int32_t)(millis() - pendingAt) < 0) return;
  PendingAction action = pendingAction;
  pendingAction = PENDING_NONE;

  if (action == PENDING_REBOOT) {
    domusKit.resetWatchdog();
    domusKit.processSerialCommand("R");
  } else if (action == PENDING_FACTORY_RESET) {
    domusKit.resetWatchdog();
    appCfg.erase();
    domusKit.processSerialCommand("F");
  } else if (action == PENDING_START_AP) {
    domusKit.resetWatchdog();
    stopServer();
    domusKit.processSerialCommand("A");
  }
}

static void init() {
  static const char *headerKeys[] = { "X-Admin-Password" };
  webServer.collectHeaders(headerKeys, 1);
  webServer.on("/", HTTP_GET, handleRoot);
  webServer.on("/qr", HTTP_GET, handlePrintLabel);
  webServer.on("/api/status", HTTP_GET, handleStatus);
  webServer.on("/api/logs", HTTP_GET, handleLogs);
  webServer.on("/api/backup", HTTP_GET, handleBackup);
  webServer.on("/api/restore", HTTP_POST, handleRestore);
  webServer.on("/api/qr", HTTP_GET, handleQrSvg);
  webServer.on("/api/config", HTTP_GET, handleGetConfig);
  webServer.on("/api/config", HTTP_POST, handlePostConfig);
  webServer.on("/api/control", HTTP_POST, handleControl);
  webServer.on("/api/action", HTTP_POST, handleAction);
  webServer.on("/ota", HTTP_POST, handleOtaDone, handleOtaUpload);
  webServer.onNotFound(handleNotFound);
  startServer();
}

}  // namespace WebUI
