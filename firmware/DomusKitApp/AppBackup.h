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

// DomusKitApp - pure C/C++ backup JSON parser shared by the Web API and host tests.
// Extracts the raw "config" object plus optional pairing data / Setup Code / ID.

#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <ctype.h>

#include "AppConfig.h"

#define DK_APP_BACKUP_MAX_BYTES   8192
#define DK_APP_PAIRING_DATA_MAX   4096

struct AppBackupFields {
  bool hasConfig = false;
  bool hasSchema = false;
  long schema = 0;
  bool restorePairing = true;
  bool hasPairingData = false;
  bool hasSetupCode = false;
  bool hasSetupId = false;
  char setupCode[9];
  char setupId[5];

  AppBackupFields() {
    setupCode[0] = '\0';
    setupId[0] = '\0';
  }
};

// Captures a raw JSON object/array value starting at c.p without modifying it.
// Returns: 1 = captured, 0 = invalid JSON, -1 = output buffer too small.
inline int appBackupCaptureRaw(AppJsonCursor &c, char *out, size_t outCap) {
  c.ws();
  if (*c.p != '{' && *c.p != '[') return 0;
  const char *start = c.p;
  const char *q = c.p;
  int depth = 0;
  bool inStr = false;
  bool esc = false;
  while (*q) {
    char ch = *q++;
    if (inStr) {
      if (esc) {
        esc = false;
      } else if (ch == '\\') {
        esc = true;
      } else if (ch == '"') {
        inStr = false;
      }
      continue;
    }
    if (ch == '"') {
      inStr = true;
    } else if (ch == '{' || ch == '[') {
      depth++;
    } else if (ch == '}' || ch == ']') {
      depth--;
      if (depth == 0) {
        size_t len = (size_t)(q - start);
        if (!out || outCap == 0 || len + 1 > outCap) return -1;
        memcpy(out, start, len);
        out[len] = '\0';
        c.p = q;
        return 1;
      }
      if (depth < 0) return 0;
    }
  }
  return 0;
}

inline bool appBackupValidSetupCode(const char *s) {
  if (!s || strlen(s) != 8) return false;
  for (int i = 0; i < 8; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
  }
  return true;
}

inline bool appBackupValidSetupId(const char *s) {
  if (!s || strlen(s) != 4) return false;
  for (int i = 0; i < 4; i++) {
    char ch = s[i];
    if (!((ch >= '0' && ch <= '9') || (ch >= 'A' && ch <= 'Z'))) return false;
  }
  return true;
}

inline bool appParseBackupJson(const char *json,
                               AppBackupFields &fields,
                               char *configOut, size_t configCap,
                               char *pairingOut, size_t pairingCap,
                               char *err = NULL, size_t errCap = 0) {
  const char *K_INVALID = "รูปแบบไฟล์สำรองข้อมูลไม่ถูกต้อง / Invalid backup JSON format";
  fields = AppBackupFields();
  if (err && errCap) err[0] = '\0';
  if (configOut && configCap) configOut[0] = '\0';
  if (pairingOut && pairingCap) pairingOut[0] = '\0';
  if (!json) return appSetErr(err, errCap, K_INVALID);
  if (!configOut || configCap == 0 || !pairingOut || pairingCap == 0) {
    return appSetErr(err, errCap, K_INVALID);
  }

  AppJsonCursor c(json);
  if (!c.consume('{')) return appSetErr(err, errCap, K_INVALID);

  c.ws();
  if (c.peek('}')) return appSetErr(err, errCap, "ไม่พบข้อมูลการตั้งค่า config / Missing config object");

  char key[32];
  long numVal = 0;
  bool boolVal = false;
  bool overflow = false;

  for (;;) {
    overflow = false;
    if (!c.parseString(key, sizeof(key), &overflow) || overflow) {
      return appSetErr(err, errCap, K_INVALID);
    }
    if (!c.consume(':')) return appSetErr(err, errCap, K_INVALID);

    if (!strcmp(key, "schema")) {
      if (!c.parseLong(numVal)) return appSetErr(err, errCap, K_INVALID);
      fields.schema = numVal;
      fields.hasSchema = true;
      if (numVal != 1) {
        return appSetErr(err, errCap, "ไฟล์สำรองข้อมูลรุ่นนี้ไม่รองรับ / Unsupported backup schema version");
      }
    } else if (!strcmp(key, "restorePairing")) {
      if (!c.parseBool(boolVal)) return appSetErr(err, errCap, K_INVALID);
      fields.restorePairing = boolVal;
    } else if (!strcmp(key, "config")) {
      int rc = appBackupCaptureRaw(c, configOut, configCap);
      if (rc == 0) return appSetErr(err, errCap, K_INVALID);
      if (rc < 0) {
        return appSetErr(err, errCap, "ข้อมูลการตั้งค่ามีขนาดใหญ่เกินไป / Configuration is too large");
      }
      fields.hasConfig = true;
    } else if (!strcmp(key, "pairingData")) {
      overflow = false;
      if (!c.parseString(pairingOut, pairingCap, &overflow)) return appSetErr(err, errCap, K_INVALID);
      if (overflow) {
        return appSetErr(err, errCap, "ข้อมูลการจับคู่ในไฟล์สำรองยาวเกินไป / Pairing data is too large");
      }
      fields.hasPairingData = (pairingOut[0] != '\0');
    } else if (!strcmp(key, "setupCode")) {
      char tmp[16];
      overflow = false;
      if (!c.parseString(tmp, sizeof(tmp), &overflow)) return appSetErr(err, errCap, K_INVALID);
      if (overflow) return appSetErr(err, errCap, K_INVALID);
      if (tmp[0] != '\0') {
        if (!appBackupValidSetupCode(tmp)) {
          return appSetErr(err, errCap, "Setup Code ต้องเป็นตัวเลข 8 หลัก / Setup Code must be 8 digits");
        }
        memcpy(fields.setupCode, tmp, 9);
        fields.hasSetupCode = true;
      }
    } else if (!strcmp(key, "setupId")) {
      char tmp[8];
      overflow = false;
      if (!c.parseString(tmp, sizeof(tmp), &overflow)) return appSetErr(err, errCap, K_INVALID);
      if (overflow) return appSetErr(err, errCap, K_INVALID);
      if (tmp[0] != '\0') {
        if (!appBackupValidSetupId(tmp)) {
          return appSetErr(err, errCap, "Setup ID ต้องเป็น 4 ตัวอักษร A-Z หรือ 0-9 / Setup ID must be 4 uppercase letters or digits");
        }
        memcpy(fields.setupId, tmp, 5);
        fields.hasSetupId = true;
      }
    } else {
      if (!c.skipValue()) return appSetErr(err, errCap, K_INVALID);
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
    return appSetErr(err, errCap, K_INVALID);
  }

  c.ws();
  if (*c.p != '\0') return appSetErr(err, errCap, K_INVALID);
  if (!fields.hasSchema) {
    return appSetErr(err, errCap, "ไม่พบ schema ของไฟล์สำรอง / Missing backup schema");
  }
  if (!fields.hasConfig) {
    return appSetErr(err, errCap, "ไม่พบข้อมูลการตั้งค่า config / Missing config object");
  }
  return true;
}
