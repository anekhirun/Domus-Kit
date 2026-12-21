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
    if (getJsonStringField(body.c_str(), "currentPassword", buf, sizeof(buf))) {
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
.wrap{max-width:720px;margin:0 auto;padding:18px 14px 40px}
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
input:focus,select:focus{border-color:#2563eb;box-shadow:0 0 0 3px rgba(37,99,235,.15)}
label.check{display:flex;align-items:center;margin-top:27px;font-size:13px;font-weight:600;color:#334155}
label.check.inline{margin:0;font-weight:600}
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
.btnrow{display:flex;gap:8px;flex-wrap:wrap;margin-top:12px}
.stats{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:8px;margin-top:12px}
.stat{background:#f8fafc;border:1px solid #e2e8f0;border-radius:12px;padding:9px 11px;display:flex;flex-direction:column;gap:2px;min-width:0}
.stat .k{font-size:11px;color:#64748b;font-weight:700;letter-spacing:.01em}
.stat .v{font-size:13px;font-weight:700;overflow-wrap:anywhere}
.channels{display:flex;flex-direction:column;gap:9px}
.livech{display:flex;align-items:center;justify-content:space-between;gap:10px;background:#f8fafc;border:1px solid #e2e8f0;border-radius:14px;padding:10px 12px;flex-wrap:wrap}
.liveinfo{min-width:110px;flex:1}
.lname{font-weight:800;font-size:15px;overflow-wrap:anywhere}
.ltype{font-size:11.5px;color:#64748b;font-weight:600}
.livectrl{display:flex;align-items:center;gap:9px;flex-wrap:wrap}
.toggle{border:0;border-radius:999px;font:inherit;font-weight:800;font-size:12.5px;padding:7px 14px;min-width:62px;cursor:pointer;color:#fff;background:#16a34a}
.toggle.off{background:#64748b}
.chslider{width:130px;padding:0;border:0;background:transparent;accent-color:#2563eb}
.pct{font-size:12px;font-weight:800;color:#475569;min-width:36px;text-align:right;font-variant-numeric:tabular-nums}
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
.lang-th .en{display:none!important}
.lang-en .th{display:none!important}
@media (max-width:560px){.pairgrid{grid-template-columns:1fr;justify-items:center;text-align:center}.pairgrid .pairinfo{width:100%}.grid2{grid-template-columns:1fr}label.check{margin-top:4px}.stats{grid-template-columns:1fr}.wrap{padding:14px 10px 30px}}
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
    <label><span class="th">รหัสผ่านปัจจุบัน (ใช้ยืนยันการบันทึก, OTA และคำสั่งสำคัญ)</span><span class="en">Current password (used for config save, OTA and protected actions)</span></label>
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
      <span class="th">เลือกเทมเพลตบอร์ดที่เหมาะสมกับชิปของคุณ แล้วแก้ไขขา GPIO ได้ตามต้องการ</span>
      <span class="en">Pick a board preset suitable for your chip, then adjust GPIO pins if needed</span>
    </div>
    <label><span class="th">เทมเพลตบอร์ด (Preset)</span><span class="en">Board Preset Template</span></label>
    <select id="presetSel" onchange="applyPreset()">
      <option value="esp32_devkit">ESP32 DevKit (1 Switch) — ESP32</option>
      <option value="esp32c3_supermini">ESP32-C3 SuperMini (1 Switch) — ESP32-C3</option>
      <option value="sonoff_basic">Sonoff Basic / Mini (1 Switch) — ESP32 / ESP32-C3</option>
      <option value="relay_4ch">4-Channel Relay Board (4 Switches) — ESP32</option>
      <option value="pwm_dimmer">PWM LED Dimmer (1 Dimmer) — ESP32 / C3 / S3 / C6</option>
      <option value="custom">Custom — กำหนดขาเอง / Custom pins</option>
    </select>
    <div class="grid2">
      <label><span class="th">ชื่ออุปกรณ์ (Device Name)</span><span class="en">Device Name</span><input id="cfgDevName" maxlength="32"></label>
      <label><span class="th">ชื่อโฮสต์ (Hostname)</span><span class="en">Hostname</span><input id="cfgHostName" maxlength="24"></label>
      <label><span class="th">ขา Status LED (-1 = ปิด)</span><span class="en">Status LED GPIO (-1 = off)</span><input id="cfgLedPin" type="number" min="-1" max="48"></label>
      <label class="check"><input id="cfgLedLow" type="checkbox"> <span class="th">Status LED Active-Low</span><span class="en">Status LED Active-Low</span></label>
      <label><span class="th">ขาปุ่มควบคุม (-1 = ปิด)</span><span class="en">Control Button GPIO (-1 = off)</span><input id="cfgCtrlPin" type="number" min="-1" max="48"></label>
      <label><span class="th">จำนวนช่อง (1-4)</span><span class="en">Number of Channels (1-4)</span><input id="cfgNumCh" type="number" min="1" max="4" onchange="renderChannelEditors(true)"></label>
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
  </section>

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

function $(id){return document.getElementById(id);}
function T(th,en){return lang==='th'?th:en;}
function escHtml(s){return String(s==null?'':s).replace(/&/g,'&amp;').replace(/</g,'&lt;').replace(/>/g,'&gt;').replace(/"/g,'&quot;').replace(/'/g,'&#39;');}
function opt(v,label,cur){return '<option value="'+v+'"'+(Number(cur)===v?' selected':'')+'>'+label+'</option>';}
function clamp(n,a,b){n=parseInt(n,10);if(isNaN(n))n=a;if(n<a)n=a;if(n>b)n=b;return n;}

function setLang(l){
  lang=(l==='en')?'en':'th';
  document.body.className=(document.body.className.replace(/\blang-(th|en)\b/g,'').replace(/\s+/g,' ').trim()+' lang-'+lang).trim();
  var th=$('btnTh'),en=$('btnEn');
  if(th)th.className=(lang==='th')?'on':'';
  if(en)en.className=(lang==='en')?'on':'';
  try{localStorage.setItem('dk_lang',lang);}catch(e){}
  if(liveStatus)renderLiveChannels(liveStatus.channels||[]);
  if(liveStatus)updateStatusTexts(liveStatus);
  if(appCfg&&$('channelEditors')){
    renderChannelEditors(true);
  }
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
  if($('stPair'))$('stPair').textContent=d.paired?(T('จับคู่แล้ว','Paired')+' · '+d.controllers+' '+T('คอนโทรลเลอร์','controller(s)')):T('ยังไม่จับคู่','Not paired');
}

function renderLiveChannels(chs){
  if(!$('liveChannels'))return;
  var ae=document.activeElement;
  if(ae&&ae.classList&&ae.classList.contains('chslider'))return;
  if(!chs.length){$('liveChannels').innerHTML='<div class="empty">'+T('ยังไม่มีช่องที่เปิดใช้งาน','No enabled channels')+'</div>';return;}
  var html='';
  var names=['Switch','Outlet','Light','Dimmer'];
  for(var i=0;i<chs.length;i++){
    var c=chs[i];
    html+='<div class="livech">';
    html+='<div class="liveinfo"><div class="lname">'+escHtml(c.name)+'</div><div class="ltype">'+(names[c.type]||'Switch')+'</div></div>';
    html+='<div class="livectrl">';
    if(c.type===3){
      html+='<input class="chslider" type="range" min="0" max="100" step="1" value="'+(c.brightness||0)+'" oninput="sliderInput('+c.index+',this)" onchange="sliderCommit('+c.index+',this.value)">';
      html+='<span class="pct" id="pct'+c.index+'">'+(c.brightness||0)+'%</span>';
    }
    html+='<button type="button" class="toggle '+(c.on?'on':'off')+'" onclick="toggleChannel('+c.index+','+(c.on?'false':'true')+')">'+(c.on?T('เปิด','ON'):T('ปิด','OFF'))+'</button>';
    html+='</div></div>';
  }
  $('liveChannels').innerHTML=html;
}

function sliderInput(idx,el){
  var p=$('pct'+idx);
  if(p)p.textContent=el.value+'%';
}
function sliderCommit(idx,val){
  val=clamp(val,0,100);
  sendControl({channel:idx,on:val>0,brightness:val});
}
function toggleChannel(idx,on){
  sendControl({channel:idx,on:on});
}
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

function syncChannelsFromDom(){
  if(!appCfg)return;
  for(var i=0;i<channelEditors;i++){
    if(!$('ch'+i+'en'))continue;
    var rp=parseInt($('ch'+i+'pin').value,10); if(isNaN(rp))rp=-1;
    var bp=parseInt($('ch'+i+'btn').value,10); if(isNaN(bp))bp=-1;
    appCfg.channels[i]={enabled:$('ch'+i+'en').checked,name:$('ch'+i+'name').value,type:parseInt($('ch'+i+'type').value,10)||0,relayPin:rp,activeLow:$('ch'+i+'low').checked,powerOnState:parseInt($('ch'+i+'pwr').value,10)||0,buttonPin:bp,buttonMode:parseInt($('ch'+i+'bmode').value,10)||0};
  }
}

function renderChannelEditors(doSync){
  if(doSync)syncChannelsFromDom();
  if(!appCfg)return;
  var n=clamp($('cfgNumCh').value,1,4);
  $('cfgNumCh').value=n;
  appCfg.numChannels=n;
  var html='';
  for(var i=0;i<n;i++){
    var c=appCfg.channels[i]||{enabled:false,name:'Switch '+(i+1),type:0,relayPin:-1,activeLow:false,powerOnState:2,buttonPin:-1,buttonMode:0};
    html+='<div class="chcard"><div class="chhead"><b>'+T('ช่องที่','Channel ')+(i+1)+'</b><label class="check inline"><input type="checkbox" id="ch'+i+'en" '+(c.enabled?'checked':'')+'> '+T('เปิดใช้งาน','Enabled')+'</label></div><div class="grid2">';
    html+='<label>'+T('ชื่อช่อง','Channel name')+'<input id="ch'+i+'name" maxlength="24" value="'+escHtml(c.name||'')+'"></label>';
    html+='<label>'+T('ประเภท','Type')+'<select id="ch'+i+'type">'+opt(0,'Switch',c.type)+opt(1,'Outlet',c.type)+opt(2,'Light',c.type)+opt(3,'Dimmer (PWM)',c.type)+'</select></label>';
    html+='<label>'+T('ขา Output / Relay GPIO','Output / Relay GPIO')+'<input id="ch'+i+'pin" type="number" min="-1" max="48" value="'+(c.relayPin===undefined?-1:c.relayPin)+'"></label>';
    html+='<label class="check"><input type="checkbox" id="ch'+i+'low" '+(c.activeLow?'checked':'')+'> '+T('Active-Low (LOW = เปิด)','Active-Low (LOW = ON)')+'</label>';
    html+='<label>'+T('สถานะเมื่อเปิดเครื่อง','Power-On State')+'<select id="ch'+i+'pwr">'+opt(0,T('ปิดเสมอ','Always Off'),c.powerOnState)+opt(1,T('เปิดเสมอ','Always On'),c.powerOnState)+opt(2,T('จำสถานะล่าสุด','Restore Last State'),c.powerOnState)+'</select></label>';
    html+='<label>'+T('ขาปุ่มผนัง (-1 = ไม่มี)','Wall Button GPIO (-1 = none)')+'<input id="ch'+i+'btn" type="number" min="-1" max="48" value="'+(c.buttonPin===undefined?-1:c.buttonPin)+'"></label>';
    html+='<label>'+T('โหมดปุ่ม','Button Mode')+'<select id="ch'+i+'bmode">'+opt(0,T('ปุ่มกดชั่วขณะ (SpanButton)','Momentary Push Button (SpanButton)'),c.buttonMode)+opt(1,T('สวิตช์โยกติดล็อก (SpanToggle)','Wall Rocker Toggle (SpanToggle)'),c.buttonMode)+'</select></label>';
    html+='</div></div>';
  }
  $('channelEditors').innerHTML=html;
  channelEditors=n;
}

function loadConfig(){
  fetch('/api/config',{cache:'no-store'}).then(function(r){return r.json();}).then(function(d){
    if(!d||!d.ok)throw new Error('cfg');
    appCfg=d.config;
    if(d.chip)CHIP=d.chip;
    if(!appCfg.channels)appCfg.channels=[];
    while(appCfg.channels.length<4){
      appCfg.channels.push({enabled:false,name:'Switch '+(appCfg.channels.length+1),type:0,relayPin:-1,activeLow:false,powerOnState:2,buttonPin:-1,buttonMode:0});
    }
    var sel=$('presetSel');
    var found=false;
    for(var i=0;i<sel.options.length;i++){if(sel.options[i].value===appCfg.presetId){sel.value=appCfg.presetId;found=true;break;}}
    if(!found)sel.value='custom';
    $('cfgDevName').value=appCfg.deviceName||'';
    $('cfgHostName').value=appCfg.hostName||'';
    $('cfgLedPin').value=(appCfg.statusLedPin===undefined?-1:appCfg.statusLedPin);
    $('cfgLedLow').checked=!!appCfg.statusLedActiveLow;
    $('cfgCtrlPin').value=(appCfg.controlBtnPin===undefined?-1:appCfg.controlBtnPin);
    $('cfgNumCh').value=appCfg.numChannels||1;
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
  appCfg.deviceName=$('cfgDevName').value.trim();
  appCfg.hostName=$('cfgHostName').value.trim();
  appCfg.presetId=$('presetSel').value;
  appCfg.statusLedPin=clamp($('cfgLedPin').value,-1,48);
  appCfg.statusLedActiveLow=$('cfgLedLow').checked;
  appCfg.controlBtnPin=clamp($('cfgCtrlPin').value,-1,48);
  appCfg.numChannels=clamp($('cfgNumCh').value,1,4);
  if(appCfg.statusLedPin<-1)appCfg.statusLedPin=-1;
  if(appCfg.controlBtnPin<-1)appCfg.controlBtnPin=-1;
  return appCfg;
}

function emptyCh(name,extras){
  var c={enabled:true,name:name,type:0,relayPin:-1,activeLow:false,powerOnState:2,buttonPin:-1,buttonMode:0};
  if(extras){for(var k in extras)if(Object.prototype.hasOwnProperty.call(extras,k))c[k]=extras[k];}
  return c;
}

function applyPreset(){
  if(!appCfg)return;
  var id=$('presetSel').value;
  if(id==='custom'){appCfg.presetId='custom';return;}
  collectConfig();
  var p=null;
  if(id==='esp32_devkit'){
    p={led:2,low:false,ctrl:0,n:1,ch:[emptyCh('Switch 1',{relayPin:26,buttonPin:27})]};
  }else if(id==='esp32c3_supermini'){
    p={led:8,low:true,ctrl:9,n:1,ch:[emptyCh('Switch 1',{relayPin:4,buttonPin:5})]};
  }else if(id==='sonoff_basic'){
    p={led:13,low:true,ctrl:0,n:1,ch:[emptyCh('Relay 1',{relayPin:12,buttonPin:-1})]};
  }else if(id==='relay_4ch'){
    p={led:2,low:false,ctrl:0,n:4,ch:[
      emptyCh('Switch 1',{relayPin:26,activeLow:true,buttonPin:14}),
      emptyCh('Switch 2',{relayPin:25,activeLow:true,buttonPin:27}),
      emptyCh('Switch 3',{relayPin:33,activeLow:true,buttonPin:16}),
      emptyCh('Switch 4',{relayPin:32,activeLow:true,buttonPin:17})
    ]};
  }else if(id==='pwm_dimmer'){
    var pin=(CHIP==='ESP32')?25:4;
    var ctrl=(CHIP==='ESP32-C3'||CHIP==='ESP32-C6')?9:0;
    p={led:-1,low:false,ctrl:ctrl,n:1,ch:[emptyCh('Dimmer',{type:3,relayPin:pin,buttonPin:-1})]};
  }
  if(!p)return;
  appCfg.presetId=id;
  $('cfgLedPin').value=p.led;
  $('cfgLedLow').checked=p.low;
  $('cfgCtrlPin').value=p.ctrl;
  $('cfgNumCh').value=p.n;
  for(var i=0;i<4;i++){
    if(i<p.ch.length)appCfg.channels[i]=p.ch[i];
    else appCfg.channels[i]=emptyCh('Switch '+(i+1),{enabled:false});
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
    channels:c.channels.slice(0,c.numChannels).map(function(ch){
      return {
        enabled:!!ch.enabled,
        name:ch.name,
        type:parseInt(ch.type,10)||0,
        relayPin:parseInt(ch.relayPin,10),
        activeLow:!!ch.activeLow,
        powerOnState:parseInt(ch.powerOnState,10)||0,
        buttonPin:parseInt(ch.buttonPin,10),
        buttonMode:parseInt(ch.buttonMode,10)||0
      };
    })
  };
  payload.channels.forEach(function(ch){if(isNaN(ch.relayPin))ch.relayPin=-1;if(isNaN(ch.buttonPin))ch.buttonPin=-1;});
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

function uploadOta(){
  var file=$('otaFile').files[0];
  var msg=$('otaMsg'),bar=$('otaBar');
  if(!file){msg.className='msg err';msg.textContent=T('กรุณาเลือกไฟล์ .ota.bin','Please choose a .ota.bin file');return;}
  if(!confirm(T('อัปเดตเฟิร์มแวร์และรีบูตอุปกรณ์?','Upload firmware and reboot the device?')))return;
  var fd=new FormData();
  fd.append('firmware',file,file.name);
  var xhr=new XMLHttpRequest();
  xhr.open('POST','/ota',true);
  xhr.setRequestHeader('X-Admin-Password',getAdminPwd());
  $('otaBtn').disabled=true;
  bar.style.width='0%';
  msg.className='msg';
  msg.textContent=T('กำลังอัปโหลด...','Uploading...');
  xhr.upload.onprogress=function(e){
    if(e.lengthComputable){
      var p=Math.round(e.loaded/e.total*100);
      bar.style.width=p+'%';
      msg.textContent=p+'%';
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
      $('otaBtn').disabled=false;
      msg.className='msg err';
      msg.textContent=(data&&data.message)?data.message:T('อัปโหลดไม่สำเร็จ','Upload failed');
      showToast(msg.textContent,true);
    }
  };
  xhr.onerror=function(){
    $('otaBtn').disabled=false;
    msg.className='msg err';
    msg.textContent=T('การเชื่อมต่อล้มเหลว','Connection failed');
  };
  xhr.send(fd);
}

(function(){
  var l=null;
  try{l=localStorage.getItem('dk_lang');}catch(e){}
  if(l!=='th'&&l!=='en')l=((navigator.language||'en').toLowerCase().indexOf('th')===0)?'th':'en';
  setLang(l);
  initPwd();
  refreshStatus();
  loadConfig();
  setInterval(refreshStatus,3000);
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
    j += ",\"on\":";
    j += (ctrl->isOn() ? "true" : "false");
    j += ",\"brightness\":";
    j += String(ctrl->brightness());
    j += "}";
  }
  j += "]}";
  sendJson(200, j);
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
                                bool &on, bool &hasOn, long &bright, bool &hasBright) {
  hasCh = false;
  hasOn = false;
  hasBright = false;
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
      if (!strcmp(key, "channel")) {
        if (!c.parseLong(channel)) return false;
        hasCh = true;
      } else if (!strcmp(key, "on")) {
        if (!c.parseBool(on)) return false;
        hasOn = true;
      } else if (!strcmp(key, "brightness")) {
        if (!c.parseLong(bright)) return false;
        hasBright = true;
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
  long bright = 0;
  bool hasCh = false, on = false, hasOn = false, hasBright = false;
  if (body.length() == 0 || !parseControlRequest(body.c_str(), channel, hasCh, on, hasOn, bright, hasBright)) {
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
  if (!hasOn && !hasBright) {
    sendJson(400, errorJson("bad_request", "ต้องระบุ on หรือ brightness / Must provide on or brightness"));
    return;
  }

  bool targetOn = on;
  int targetBright = -1;
  if (ctrl->type == 3) {
    if (hasBright) {
      if (bright < 0) bright = 0;
      if (bright > 100) bright = 100;
      targetBright = (int)bright;
    }
    if (!hasOn) {
      targetOn = hasBright ? (bright > 0) : ctrl->isOn();
    }
    setChannelState((int)channel, targetOn, targetBright);
  } else {
    if (!hasOn) {
      sendJson(400, errorJson("bad_request", "ช่องนี้ต้องระบุ on / This channel requires on"));
      return;
    }
    setChannelState((int)channel, targetOn, -1);
  }

  String j;
  j.reserve(96);
  j += "{\"ok\":true,\"channel\":";
  j += String((long)channel);
  j += ",\"on\":";
  j += (ctrl->isOn() ? "true" : "false");
  j += ",\"brightness\":";
  j += String(ctrl->brightness());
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
