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

// DomusKitApp - Improv Wi-Fi Serial v1 protocol (ESP Web Tools compatible).
// Also owns Serial input (with DomusKit serial input disabled) and forwards
// normal newline-terminated CLI lines to domusKit.processSerialCommand().

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>

namespace ImprovFrame {
  static const uint8_t VERSION = 1;

  enum PacketType : uint8_t {
    CURRENT_STATE = 0x01,
    ERROR_STATE   = 0x02,
    RPC_COMMAND   = 0x03,
    RPC_RESULT    = 0x04
  };

  enum CurrentState : uint8_t {
    STATE_STOPPED      = 0x00,
    STATE_AUTHORIZED   = 0x02,
    STATE_PROVISIONING = 0x03,
    STATE_PROVISIONED  = 0x04
  };

  enum ErrorState : uint8_t {
    ERROR_NONE                = 0x00,
    ERROR_INVALID_RPC         = 0x01,
    ERROR_UNKNOWN_RPC         = 0x02,
    ERROR_UNABLE_TO_CONNECT   = 0x03,
    ERROR_BAD_HOSTNAME        = 0x05,
    ERROR_UNKNOWN             = 0xFF
  };

  enum RpcCommand : uint8_t {
    RPC_SEND_WIFI      = 0x01,
    RPC_REQUEST_STATE  = 0x02,
    RPC_REQUEST_INFO   = 0x03,
    RPC_REQUEST_SCAN   = 0x04
  };

  // Sum of all packet bytes preceding the checksum, modulo 256.
  inline uint8_t checksum(const uint8_t *data, size_t len) {
    uint8_t sum = 0;
    for (size_t i = 0; i < len; i++) {
      sum = (uint8_t)(sum + data[i]);
    }
    return sum;
  }

  // Build a complete Improv serial frame:
  //   "IMPROV" + version + type + length + data[] + checksum + '\n'
  inline size_t buildPacket(uint8_t type, const uint8_t *data, size_t dataLen,
                            uint8_t *out, size_t outCap, bool withNewline = true) {
    if (!out || dataLen > 255) return 0;
    size_t total = 10 + dataLen + (withNewline ? 1 : 0);
    if (total > outCap) return 0;

    static const uint8_t header[6] = { 'I', 'M', 'P', 'R', 'O', 'V' };
    memcpy(out, header, 6);
    out[6] = VERSION;
    out[7] = type;
    out[8] = (uint8_t)dataLen;
    if (dataLen > 0 && data) {
      memcpy(out + 9, data, dataLen);
    }
    out[9 + dataLen] = checksum(out, 9 + dataLen);
    if (withNewline) {
      out[10 + dataLen] = '\n';
    }
    return total;
  }
}

#ifndef DK_HOST_TEST

#include <Arduino.h>
#include <WiFi.h>
#include <DomusKit.h>
#include "AppConfig.h"

extern AppConfig appCfg;

class ImprovSerial {
  enum ParseState : uint8_t {
    PARSE_IDLE,
    PARSE_HEADER,
    PARSE_PAYLOAD,
    PARSE_DISCARD
  };

  ParseState state = PARSE_IDLE;
  uint8_t hdr[9];
  uint8_t hdrLen = 0;
  uint8_t pktBuf[300];
  uint16_t pktLen = 0;
  uint16_t pktExpected = 0;
  uint8_t discardRemaining = 0;
  char cliBuf[130];
  uint8_t cliLen = 0;
  bool activitySeen = false;

  //////////////////////////////////////////////////////////////////////
  // Packet output

  void writePacket(uint8_t type, const uint8_t *data, size_t dataLen) {
    uint8_t out[300];
    size_t n = ImprovFrame::buildPacket(type, data, dataLen, out, sizeof(out), true);
    if (n > 0) {
      Serial.write(out, n);
    }
  }

  void sendState(uint8_t stateValue) {
    uint8_t d[1] = { stateValue };
    writePacket(ImprovFrame::CURRENT_STATE, d, 1);
  }

  void sendError(uint8_t errorValue) {
    uint8_t d[1] = { errorValue };
    writePacket(ImprovFrame::ERROR_STATE, d, 1);
  }

  void sendRpcResult(uint8_t command, const char *const *strings, uint8_t count) {
    // RPC result data: [command][dataLen][len][string]...
    uint8_t payload[260];
    if (count > 0 && strings == NULL) count = 0;
    payload[0] = command;
    size_t pos = 2;
    for (uint8_t i = 0; i < count; i++) {
      const char *s = strings[i] ? strings[i] : "";
      size_t l = strlen(s);
      if (l > 250) l = 250;
      if (pos + 1 >= 255) break;
      if (pos + 1 + l > 255) l = 255 - pos - 1;
      payload[pos++] = (uint8_t)l;
      if (l > 0) {
        memcpy(payload + pos, s, l);
        pos += l;
      }
    }
    payload[1] = (uint8_t)(pos - 2);
    writePacket(ImprovFrame::RPC_RESULT, payload, pos);
  }

  //////////////////////////////////////////////////////////////////////
  // RPC handlers

  void provision(const char *ssid, const char *pwd) {
    sendState(ImprovFrame::STATE_PROVISIONING);

    domusKit.setWifiCredentials(ssid, pwd);
    if (WiFi.status() == WL_CONNECTED) {
      // Reconnect with the newly supplied credentials (same or new network).
      WiFi.disconnect(false, false);
      uint32_t waitDisconnect = millis();
      while (WiFi.status() == WL_CONNECTED && (uint32_t)(millis() - waitDisconnect) < 1500UL) {
        delay(10);
        domusKit.resetWatchdog();
      }
    }

    String targetSsid(ssid);
    uint32_t start = millis();
    bool connected = false;
    while ((uint32_t)(millis() - start) < 15000UL) {
      domusKit.poll();
      domusKit.resetWatchdog();
      if (WiFi.status() == WL_CONNECTED &&
          WiFi.localIP() != IPAddress(0, 0, 0, 0) &&
          WiFi.SSID() == targetSsid) {
        connected = true;
        break;
      }
      delay(15);
    }

    if (connected) {
      // Let DomusKit consume the GOT_IP event and start its network services.
      for (int i = 0; i < 4; i++) {
        domusKit.poll();
        delay(5);
      }
      String url = String("http://") + WiFi.localIP().toString() + "/";
      sendState(ImprovFrame::STATE_PROVISIONED);
      const char *urls[1] = { url.c_str() };
      sendRpcResult(ImprovFrame::RPC_SEND_WIFI, urls, 1);
      LOG0("\n[Improv] Provisioned Wi-Fi. Open %s\n", url.c_str());
    } else {
      sendError(ImprovFrame::ERROR_UNABLE_TO_CONNECT);
      sendState(ImprovFrame::STATE_AUTHORIZED);
      LOG0("\n[Improv] Wi-Fi connection failed (15 s timeout)\n");
    }
  }

  void handleWifiCommand(const uint8_t *p, uint8_t dataLen) {
    if (dataLen < 2) {
      sendError(ImprovFrame::ERROR_INVALID_RPC);
      return;
    }
    uint8_t ssidLen = p[0];
    if (ssidLen == 0 || ssidLen > 32 || (uint16_t)dataLen < (uint16_t)(2 + ssidLen)) {
      sendError(ImprovFrame::ERROR_INVALID_RPC);
      return;
    }
    uint8_t pwdLen = p[1 + ssidLen];
    if (pwdLen > 64 || (uint16_t)dataLen < (uint16_t)(2 + ssidLen + pwdLen)) {
      sendError(ImprovFrame::ERROR_INVALID_RPC);
      return;
    }

    char ssid[33];
    char pwd[65];
    memcpy(ssid, p + 1, ssidLen);
    ssid[ssidLen] = '\0';
    memcpy(pwd, p + 2 + ssidLen, pwdLen);
    pwd[pwdLen] = '\0';

    provision(ssid, pwd);
  }

  void handleRequestState() {
    if (WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
      String url = String("http://") + WiFi.localIP().toString() + "/";
      sendState(ImprovFrame::STATE_PROVISIONED);
      const char *urls[1] = { url.c_str() };
      sendRpcResult(ImprovFrame::RPC_REQUEST_STATE, urls, 1);
    } else {
      sendState(ImprovFrame::STATE_AUTHORIZED);
    }
  }

  void handleRequestInfo() {
    const char *strings[4] = {
      "DomusKit",
      DOMUSKIT_VERSION,
      appChipName(),
      appCfg.deviceName
    };
    sendRpcResult(ImprovFrame::RPC_REQUEST_INFO, strings, 4);
  }

  void handleRequestScan() {
    domusKit.resetWatchdog();
    int n = WiFi.scanNetworks(false, false);
    domusKit.resetWatchdog();
    if (n > 0) {
      for (int i = 0; i < n; i++) {
        String ssid = WiFi.SSID(i);
        char rssiBuf[16];
        snprintf(rssiBuf, sizeof(rssiBuf), "%d", (int)WiFi.RSSI(i));
        bool open = (WiFi.encryptionType(i) == WIFI_AUTH_OPEN);
        const char *strings[3] = {
          ssid.c_str(),
          rssiBuf,
          open ? "NO" : "YES"
        };
        sendRpcResult(ImprovFrame::RPC_REQUEST_SCAN, strings, 3);
        domusKit.resetWatchdog();
      }
    }
    sendRpcResult(ImprovFrame::RPC_REQUEST_SCAN, NULL, 0);
    WiFi.scanDelete();
  }

  void handleRpc(const uint8_t *data, uint8_t len) {
    if (len < 2) {
      sendError(ImprovFrame::ERROR_INVALID_RPC);
      return;
    }
    uint8_t command = data[0];
    uint8_t dataLen = data[1];
    if ((uint16_t)dataLen + 2 > len) {
      sendError(ImprovFrame::ERROR_INVALID_RPC);
      return;
    }
    const uint8_t *p = data + 2;

    // Clear any pending error state before handling a valid RPC command.
    sendError(ImprovFrame::ERROR_NONE);

    switch (command) {
      case ImprovFrame::RPC_SEND_WIFI:
        handleWifiCommand(p, dataLen);
        break;
      case ImprovFrame::RPC_REQUEST_STATE:
        handleRequestState();
        break;
      case ImprovFrame::RPC_REQUEST_INFO:
        handleRequestInfo();
        break;
      case ImprovFrame::RPC_REQUEST_SCAN:
        handleRequestScan();
        break;
      default:
        sendError(ImprovFrame::ERROR_UNKNOWN_RPC);
        break;
    }
  }

  //////////////////////////////////////////////////////////////////////
  // Serial byte parser + DomusKit CLI line forwarding

  void cliChar(char ch) {
    if (ch == '\n' || ch == '\r') {
      if (cliLen > 0) {
        cliBuf[cliLen] = '\0';
        cliLen = 0;
        domusKit.processSerialCommand(cliBuf);
      }
      return;
    }
    unsigned char c = (unsigned char)ch;
    if (c < 0x20 || c > 0x7E) return;  // ignore non-printable control bytes
    if (cliLen < sizeof(cliBuf) - 1) {
      cliBuf[cliLen++] = ch;
    }
  }

  void feed(uint8_t b) {
    static const uint8_t sig[6] = { 'I', 'M', 'P', 'R', 'O', 'V' };

    if (state == PARSE_DISCARD) {
      pktLen++;
      if (pktLen >= pktExpected) {
        state = PARSE_IDLE;
        pktLen = 0;
      }
      return;
    }

    if (state == PARSE_IDLE) {
      if (b == 'I') {
        hdr[0] = 'I';
        hdrLen = 1;
        state = PARSE_HEADER;
      } else {
        cliChar((char)b);
      }
      return;
    }

    if (state == PARSE_HEADER) {
      hdr[hdrLen++] = b;
      if (hdrLen <= 6) {
        if (b != sig[hdrLen - 1]) {
          uint8_t n = hdrLen;
          hdrLen = 0;
          state = PARSE_IDLE;
          for (uint8_t i = 0; i < n; i++) cliChar((char)hdr[i]);
        }
        return;
      }
      if (hdrLen == 9) {
        uint8_t version = hdr[6];
        uint8_t type = hdr[7];
        uint8_t length = hdr[8];
        uint16_t expected = (uint16_t)(10 + (uint16_t)length);
        if (version != 1 || type != 0x03 || expected > sizeof(pktBuf)) {
          // Valid IMPROV header but not an incoming version-1 RPC command.
          // Discard its payload so binary data is never fed to the CLI parser.
          pktExpected = expected;
          pktLen = 9;
          hdrLen = 0;
          state = PARSE_DISCARD;
          return;
        }
        memcpy(pktBuf, hdr, 9);
        pktLen = 9;
        pktExpected = expected;
        state = PARSE_PAYLOAD;
      }
      return;
    }

    if (state == PARSE_PAYLOAD) {
      if (pktLen < sizeof(pktBuf)) {
        pktBuf[pktLen] = b;
      }
      pktLen++;
      if (pktLen >= pktExpected) {
        state = PARSE_IDLE;
        uint8_t length = pktBuf[8];
        bool valid = (pktLen == pktExpected) && (pktLen <= sizeof(pktBuf));
        if (valid) {
          uint8_t sum = ImprovFrame::checksum(pktBuf, (size_t)9 + length);
          uint8_t got = pktBuf[9 + length];
          if (sum == got) {
            activitySeen = true;
            handleRpc(pktBuf + 9, length);
          } else {
            sendError(ImprovFrame::ERROR_INVALID_RPC);
          }
        } else {
          sendError(ImprovFrame::ERROR_INVALID_RPC);
        }
        pktLen = 0;
        hdrLen = 0;
      }
      return;
    }
  }

 public:
  void begin() {
    state = PARSE_IDLE;
    hdrLen = 0;
    pktLen = 0;
    pktExpected = 0;
    cliLen = 0;
    activitySeen = false;
  }

  bool hasActivity() const {
    return activitySeen;
  }

  void poll() {
    while (Serial.available() > 0) {
      int v = Serial.read();
      if (v < 0) break;
      feed((uint8_t)v);
      // Yield occasionally on long CLI streams so the watchdog stays happy.
      if ((Serial.available() & 0x3F) == 0) {
        domusKit.resetWatchdog();
      }
    }
  }
};

#endif  // DK_HOST_TEST
