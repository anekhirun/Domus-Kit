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

// Minimal in-memory NVS stub for host-testing AppConfig.h.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <map>
#include <string>

typedef int esp_err_t;
#define ESP_OK 0
#define ESP_ERR_NVS_NOT_FOUND 0x1102

typedef uint32_t nvs_handle_t;
typedef enum {
  NVS_READONLY = 0,
  NVS_READWRITE = 1
} nvs_open_mode_t;

namespace host_nvs {
inline std::map<std::string, std::map<std::string, std::string>> &store() {
  static std::map<std::string, std::map<std::string, std::string>> s;
  return s;
}
inline std::map<nvs_handle_t, std::string> &handles() {
  static std::map<nvs_handle_t, std::string> h;
  return h;
}
inline uint32_t &nextHandle() {
  static uint32_t n = 1;
  return n;
}
inline const std::string *handleNs(nvs_handle_t h) {
  auto it = handles().find(h);
  if (it == handles().end()) return nullptr;
  return &it->second;
}
}  // namespace host_nvs

inline esp_err_t nvs_open(const char *ns, nvs_open_mode_t mode, nvs_handle_t *out) {
  if (!ns || !out) return 1;
  std::string name(ns);
  if (mode == NVS_READONLY && host_nvs::store().find(name) == host_nvs::store().end()) {
    return ESP_ERR_NVS_NOT_FOUND;
  }
  if (mode == NVS_READWRITE && host_nvs::store().find(name) == host_nvs::store().end()) {
    host_nvs::store()[name] = {};
  }
  nvs_handle_t h = host_nvs::nextHandle()++;
  host_nvs::handles()[h] = name;
  *out = h;
  return ESP_OK;
}

inline void nvs_close(nvs_handle_t h) {
  host_nvs::handles().erase(h);
}

inline esp_err_t nvs_commit(nvs_handle_t) {
  return ESP_OK;
}

inline esp_err_t nvs_erase_all(nvs_handle_t h) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns) return 1;
  host_nvs::store()[*ns].clear();
  return ESP_OK;
}

inline esp_err_t nvs_erase_key(nvs_handle_t h, const char *key) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key) return 1;
  host_nvs::store()[*ns].erase(key);
  return ESP_OK;
}

inline esp_err_t nvs_set_str(nvs_handle_t h, const char *key, const char *value) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key || !value) return 1;
  host_nvs::store()[*ns][key] = value;
  return ESP_OK;
}

inline esp_err_t nvs_get_str(nvs_handle_t h, const char *key, char *out, size_t *len) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key || !len) return 1;
  auto it = host_nvs::store()[*ns].find(key);
  if (it == host_nvs::store()[*ns].end()) return ESP_ERR_NVS_NOT_FOUND;
  size_t need = it->second.size() + 1;
  if (!out) {
    *len = need;
    return ESP_OK;
  }
  if (*len < need) return 1;
  memcpy(out, it->second.c_str(), need);
  *len = need;
  return ESP_OK;
}

inline esp_err_t nvs_set_u8(nvs_handle_t h, const char *key, uint8_t value) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key) return 1;
  host_nvs::store()[*ns][key] = std::string(1, (char)value);
  return ESP_OK;
}

inline esp_err_t nvs_get_u8(nvs_handle_t h, const char *key, uint8_t *out) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key || !out) return 1;
  auto it = host_nvs::store()[*ns].find(key);
  if (it == host_nvs::store()[*ns].end()) return ESP_ERR_NVS_NOT_FOUND;
  if (it->second.size() != 1) return 1;
  *out = (uint8_t)it->second[0];
  return ESP_OK;
}

inline esp_err_t nvs_set_u64(nvs_handle_t h, const char *key, uint64_t value) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key) return 1;
  host_nvs::store()[*ns][key] = std::string((const char *)&value, sizeof(value));
  return ESP_OK;
}

inline esp_err_t nvs_get_u64(nvs_handle_t h, const char *key, uint64_t *out) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key || !out) return 1;
  auto it = host_nvs::store()[*ns].find(key);
  if (it == host_nvs::store()[*ns].end()) return ESP_ERR_NVS_NOT_FOUND;
  if (it->second.size() != sizeof(*out)) return 1;
  memcpy(out, it->second.data(), sizeof(*out));
  return ESP_OK;
}

inline esp_err_t nvs_set_blob(nvs_handle_t h, const char *key, const void *value, size_t len) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key || (!value && len)) return 1;
  host_nvs::store()[*ns][key] = std::string((const char *)value, len);
  return ESP_OK;
}

inline esp_err_t nvs_get_blob(nvs_handle_t h, const char *key, void *out, size_t *len) {
  const std::string *ns = host_nvs::handleNs(h);
  if (!ns || !key || !len) return 1;
  auto it = host_nvs::store()[*ns].find(key);
  if (it == host_nvs::store()[*ns].end()) return ESP_ERR_NVS_NOT_FOUND;
  if (!out) {
    *len = it->second.size();
    return ESP_OK;
  }
  if (*len < it->second.size()) return 1;
  memcpy(out, it->second.data(), it->second.size());
  *len = it->second.size();
  return ESP_OK;
}
