# DomusKit

[![Latest Release](https://img.shields.io/github/v/release/anekhirun/Domus-Kit?label=release)](https://github.com/anekhirun/Domus-Kit/releases)
[![Build CI](https://github.com/anekhirun/Domus-Kit/actions/workflows/build.yml/badge.svg)](https://github.com/anekhirun/Domus-Kit/actions/workflows/build.yml)
[![Web Flasher](https://img.shields.io/badge/Web_Flasher-Install_via_USB-2563eb?logo=googlechrome&logoColor=white)](https://anekhirun.github.io/Domus-Kit/)
![Platform](https://img.shields.io/badge/Platform-ESP32%20%7C%20S2%20%7C%20S3%20%7C%20C3%20%7C%20C5%20%7C%20C6-e7352c)
[![License](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

DomusKit is an ESP32 smart-home toolkit that implements Apple's HomeKit Accessory Protocol Release R2 (HAP-R2) with **no external bridges required**. Use the **Plug & Play No-Code Firmware (`DomusKitApp`)** to flash in one click from Chrome or Edge over USB, configure GPIO pins and devices on the bilingual (**ไทย / English**) local web dashboard, and scan the pairing QR code directly into Apple Home.

Developers building custom accessories can use the **C++ Library for Arduino IDE & PlatformIO** (`#include <DomusKit.h>`) — a hardened, memory-optimized HAP-R2 implementation for ESP32 with full access to HomeKit services, local peripherals, and offline pairing tooling. Both paths share the same core networking, pairing, OTA, and diagnostics engine.

## 1. Plug & Play Quick Start (ไม่ต้องเขียนโค้ด / No-Code Firmware)

> **[DomusKit Web Installer — https://anekhirun.github.io/Domus-Kit/](https://anekhirun.github.io/Domus-Kit/)**

### Install in 3 Steps

1. **Flash over USB** — Connect the ESP32 board to your computer, open the Web Installer in **Google Chrome** or **Microsoft Edge** (Windows / macOS / Linux), and click **Connect USB & Install DomusKit** to flash over USB WebSerial. The installer auto-detects **ESP32, ESP32-C3, ESP32-S3, and ESP32-C6**.
2. **Connect to Wi-Fi** — Enter Wi-Fi credentials through **USB Improv Wi-Fi Serial**, or leave the USB serial idle for 8 seconds and the device launches the auto-popup **`DomusKit-Setup` Captive Portal** for phone setup (bilingual ไทย / English).
3. **Configure & Pair** — Open the local Web Dashboard on **port 80**, choose a board preset, assign GPIOs and devices, then scan the on-screen HomeKit QR code or print a label from `/qr`.

### Supported No-Code Device Types

| Device Type | Highlights |
|---|---|
| **Switches** | Relay control with physical push buttons or rocker wall switches (1–4 channels) |
| **Outlets** | HomeKit outlet service with relay control |
| **Lights** | Switchable light accessory |
| **PWM Dimmers** | 0–100% brightness with PWM output |
| **Pixel Strips** | Addressable **RGB / RGBW / RGBCW / FW1906 (6-byte)** strips with color, brightness, and color temperature control |
| **Smart Fans** | 0–100% speed control via PWM or relay |
| **Curtains & Blinds** | 2-relay motorized control — open / stop / close, position slider, and **350 ms reversal dead-time safety interlock** |
| **Garage Doors & Gates** | Trigger-pulse relay control with reed door sensor state |
| **Contact Sensors** | Door/window dry-contact inputs for open/closed state |
| **Motion / Radar Sensors** | PIR, radar, and presence sensor inputs |
| **Temperature & Humidity** | Zero-dependency, non-blocking drivers for **`DHT22`, `DHT11`, `DS18B20`, `SHT3x`, and `AHT20`** |

### Built-in Management Features

- **Bilingual `ไทย | EN` Dashboard** — Configure everything locally on port 80; no cloud account or mobile app needed.
- **Board Presets & GPIO Safety Validator** — ESP32 DevKit, ESP32-C3 SuperMini, Sonoff Basic/Mini, 4-Channel Relay Board, PWM Dimmer, and custom pin layouts with validation.
- **Printable HomeKit QR Sticker (`/qr`)** — Generates a printable pairing label with Setup Code and Setup ID using the offline SVG generator.
- **Full Backup, Restore & Board Clone** — Export and restore all settings plus HomeKit pairing data (`/api/backup`, `/api/restore`) to replace a broken board without re-pairing or losing Apple Home automations.
- **1-Click Online Update & Streaming `/ota`** — Checks the GitHub Pages manifest, streams the matching `.ota.bin` with **`DomusKitMagicCookie##2026`** validation, and keeps **Auto-Rollback** protection.
- **NVS Flash Wear-Leveling Protection** — Batched NVS writes (`setNvsSaveDelay`) and explicit `flushNvs()` protect flash memory from frequent updates such as dimmer sliders.
- **Smart Auto-Recover** — Offline Wi-Fi watchdog flushes pending NVS writes and reboots to restore connectivity; live diagnostics show uptime, free/minimum heap, reset reason, and recent events.

## 2. C++ Library for Developers (Arduino IDE & PlatformIO)

DomusKit exposes a service-centric C++ API for building custom HAP-R2 accessories with `#include <DomusKit.h>`. It works with the Arduino IDE and PlatformIO and requires no external bridge software.

### System Requirements

| Component | Requirement |
|---|---|
| **Supported Chips** | **ESP32, ESP32-S2, ESP32-S3, ESP32-C3, ESP32-C5, ESP32-C6** |
| **Arduino-ESP32 Core** | **>= 3.3.0** (tested with **3.3.11**) |
| **Partition Scheme** | **Default 4MB with spiffs (1.3MB APP)** for the C++ core on ESP32/S3, or **Minimal SPIFFS (1.9MB APP with OTA)** for `DomusKitApp` and RISC-V C3/C6 |
| **Apple Home Hub** | **HomePod / HomePod mini / Apple TV** required for full HomeKit automation and remote access |

### Installation & Minimal Example

Clone DomusKit into your Arduino libraries folder (on Windows: `%USERPROFILE%\Documents\Arduino\libraries\DomusKit`):

```sh
cd ~/Documents/Arduino/libraries
git clone https://github.com/anekhirun/Domus-Kit.git DomusKit
```

Then create a minimal HomeKit LightBulb sketch:

```cpp
#include <DomusKit.h>

void setup() {
  Serial.begin(115200);
  domusKit.begin(Category::Lighting, "DomusKit LightBulb");

  new SpanAccessory();
    new Service::AccessoryInformation();
      new Characteristic::Identify();
      new Characteristic::Name("My Light");

    new Service::LightBulb();
      new Characteristic::On();
}

void loop() {
  domusKit.poll();
}
```

For GPIO, LED, PWM, and sensor examples, browse [`examples/`](examples/).

### Core Capabilities

- **Service-Centric HAP-R2 API** — Accessory, Service, Characteristic, TLV8, and linked-service patterns with built-in database validation.
- **Wi-Fi & Dynamic Ethernet Fallback** — Dual-stack IPv4/IPv6, Ethernet with automatic fallback to Wi-Fi, captive portal, and Improv Wi-Fi Serial provisioning.
- **PSRAM Support** — Checked allocators and internal-RAM ISR-safe buffers for larger accessory databases.
- **Offline SVG QR Generator (`QrCodeSvg`)** — Pure C++ QR codes (versions 1–5, ECC Level M) with no network dependency.
- **Auto Per-Device Setup Codes** — Unique setup codes via `enableAutoSetupCode()`, plus programmatic pairing backup/restore with `exportPairingData()` / `importPairingData()`.
- **Exclusive Multi-Task `domusKitPAUSE` Lock** — Self-deadlock-safe shared mutex covering `poll()`, `autoPoll()`, WebLog, and pairing operations.
- **NVS Write Coalescing** — `setNvsSaveDelay()` batches rapid writes and `flushNvs()` commits safely before restart.
- **RMT Pixel & RF Control** — Addressable RGB/RGBW/RGBCW/FW1906 LEDs plus IR/RF signal generation using the ESP32 RMT peripheral.
- **LEDC PWM & Servo** — Brightness control with auto-fading and servo motor control using the LEDC peripheral.
- **Stepper Motor Control** — Smooth background stepping and microstepping without blocking `domusKit.poll()`.
- **Serial CLI** — Real-time diagnostics, Wi-Fi setup, setup-code changes, and configuration from the Arduino Serial Monitor.
- **HTML/JSON WebLog** — Browser-based log viewer with custom CSS and a machine-readable `/status?format=json` endpoint.

### Compile-Time Feature Flags

All flags default to enabled (`1`/`2`) so the default build keeps full functionality. Pass flags as **compiler build flags** (not only inside the sketch) so every translation unit sees the same configuration.

| Flag | Default | Effect when disabled |
|---|---:|---|
| `DK_ENABLE_WEBLOG` | `1` | Removes WebLog HTML/JSON generation, the NTP time task, and log ring-buffer allocation; WebLog methods become compile-safe no-ops. |
| `DK_ENABLE_OTA` | `1` | Removes `ArduinoOTA`/`SpanOTA` code and OTA password initialization; `enableOTA()` returns `-1`. |
| `DK_ENABLE_ETHERNET` | `1` | Removes `ETH.h`, Ethernet event handling, and Ethernet status paths; build is Wi-Fi only. |
| `DK_ENABLE_SPANPOINT` | `1` | Removes the ESP-NOW `SpanPoint` class and implementation. |
| `DK_ENABLE_CAPTIVE_DNS` | `1` | Removes the captive DNS responder and bilingual captive-portal setup pages. |
| `DK_LOG_MAX_LEVEL` | `2` | Maximum compiled log level: `0` keeps only `LOG0`, `1` adds `LOG1`, `2` includes `LOG2`. |

**`arduino-cli`:**

```sh
arduino-cli compile --fqbn esp32:esp32:esp32 \
  --build-property "compiler.cpp.extra_flags=-DDK_ENABLE_WEBLOG=0 -DDK_ENABLE_OTA=0 -DDK_ENABLE_ETHERNET=0 -DDK_ENABLE_SPANPOINT=0 -DDK_ENABLE_CAPTIVE_DNS=0 -DDK_LOG_MAX_LEVEL=0" \
  src/src.ino
```

**PlatformIO (`platformio.ini`):**

```ini
build_flags =
  -DDK_ENABLE_WEBLOG=0
  -DDK_ENABLE_OTA=0
  -DDK_ENABLE_ETHERNET=0
  -DDK_ENABLE_SPANPOINT=0
  -DDK_ENABLE_CAPTIVE_DNS=0
  -DDK_LOG_MAX_LEVEL=0
```

**Arduino IDE (`boards.local.txt`):**

```properties
esp32.build.defines=-DDK_ENABLE_WEBLOG=0 -DDK_ENABLE_OTA=0 -DDK_ENABLE_ETHERNET=0 -DDK_ENABLE_SPANPOINT=0 -DDK_ENABLE_CAPTIVE_DNS=0 -DDK_LOG_MAX_LEVEL=0
```

Use the matching board prefix (for example `esp32s3.` for ESP32-S3), or set `compiler.cpp.extra_flags` in `platform.local.txt`.

## 3. Repository Layout

| Path | Description |
|---|---|
| [`src/`](src/) | Core C++ library — HAP-R2 engine, networking, CLI, peripherals, WebLog, and feature-flag configuration. |
| [`firmware/DomusKitApp/`](firmware/DomusKitApp/) | Universal no-code firmware — bilingual dashboard, device types, sensor drivers, backups, Improv Wi-Fi, and streaming OTA. |
| [`web/`](web/) | ESP Web Tools installer page and manifest hosted on GitHub Pages. |
| [`examples/`](examples/) | 22+ tutorial and feature sketches (`01`–`22`, plus additional examples). |
| [`docs/`](docs/) | API reference, user guides, tutorials, and hardware documentation. |

## 4. Documentation

Documentation is version-controlled with the source and tracks the `main` branch.

**Getting Started & Guides**

- [Getting Started](docs/GettingStarted.md) — software and hardware setup
- [API Overview](docs/Overview.md) — architecture and first sketch walkthrough
- [Tutorials](docs/Tutorials.md) — guide to the tutorial sketches
- [User Guide](docs/UserGuide.md) — Wi-Fi, setup code, and Apple Home pairing without a computer
- [QR Codes](docs/QRCodes.md) — create and use HomeKit pairing QR codes
- [Command-Line Interface](docs/CLI.md) — Serial Monitor diagnostics and configuration
- [FAQ](docs/FAQ.md) — frequently asked questions
- [Solutions](docs/Solutions.md) — common build and runtime fixes
- [Categories](docs/Categories.md) — HomeKit accessory categories

**Connectivity, OTA & Diagnostics**

- [Wi-Fi & Ethernet](docs/Networks.md) — connectivity options and fallback behavior
- [OTA Updates](docs/OTA.md) — over-the-air sketch updates
- [Logging](docs/Logging.md) — Serial and WebLog message logging
- [Watchdog Timer](docs/WDT.md) — automatic reboot on hangs
- [Status & Status LED](docs/HS_STATUS.md) — status codes and LED blink patterns
- [Device Cloning](docs/Cloning.md) — backup, restore, and identity cloning
- [ESP-NOW SpanPoint](docs/NOW.md) — point-to-point ESP32 messaging

**Hardware Peripherals & Advanced APIs**

- [PWM](docs/PWM.md) — LEDs, dimmers, and servo motors
- [Pixels](docs/Pixels.md) — addressable RGB/RGBW LEDs and strips
- [RF Control](docs/RMT.md) — IR and RF signal generation via RMT
- [Stepper Motors](docs/Stepper.md) — background stepper control and microstepping
- [Stepper Modes](docs/StepperModes.md) — full, half, and microstep reference
- [Stepper Driver Guides](docs/StepperDrivers/) — A3967, TB6612, ULN2003A, and unipolar wiring
- [TV Services](docs/TVServices.md) — HomeKit television services and characteristics
- [TLV8 Characteristics](docs/TLV8.md) — TLV8 object helpers
- [Blinkable Status LED](docs/Blinkable.md) — custom status LED interface
- [Services & Characteristics](docs/ServiceList.md) — all supported HAP services and characteristics
- [API Reference](docs/Reference.md) — complete DomusKit C++ API reference

## 5. Releases & Changelog

Version history, detailed per-release changelogs, Flash/RAM benchmarks, and pre-built firmware downloads are published on **[GitHub Releases](https://github.com/anekhirun/Domus-Kit/releases)**.

| Asset | Purpose |
|---|---|
| `.factory.bin` | Full flash image for first-time USB installation or recovery (flash at offset `0x0`). |
| `.ota.bin` | Application image for updates through the local dashboard `/ota` page. |

## 6. Support, Credits & License

- **Issues & bug reports:** [GitHub Issues](https://github.com/anekhirun/Domus-Kit/issues)
- **Questions, ideas & feedback:** [GitHub Discussions](https://github.com/anekhirun/Domus-Kit/discussions)
- **Maintainer:** Rattapon A. — <anekhirun01@gmail.com>

DomusKit is released under the **MIT License** ([LICENSE](LICENSE)). Built upon HomeSpan by Gregg E. Berman, Copyright (c) 2020-2026 Gregg E. Berman; DomusKit modifications Copyright (c) 2026 Rattapon A. See LICENSE.

**HomeKit protocol scope:** DomusKit targets **HAP-R2** and does not implement Matter or Thread.
