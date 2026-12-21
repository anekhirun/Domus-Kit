# Welcome!

Welcome to DomusKit - a robust and extremely easy-to-use Arduino library for creating your own [ESP32-based](https://www.espressif.com/en/products/modules/esp32) HomeKit devices entirely within the [Arduino IDE](http://www.arduino.cc).

DomusKit provides a microcontroller-focused implementation of Apple's HomeKit Accessory Protocol Specification Release R2 (HAP-R2) designed specifically for the Espressif ESP32 microcontroller running within the Arduino IDE.  DomusKit pairs directly to HomeKit via your home WiFi network without the need for any external bridges or components.  With DomusKit you can use the full power of the ESP32's I/O functionality to create custom control software and/or hardware to automatically operate external devices from the Home App on your iPhone, iPad, or Mac, or with Siri.

### Credits & License

DomusKit is developed and maintained by **Rattapon A.** ([https://github.com/anekhirun/Domus-Kit](https://github.com/anekhirun/Domus-Kit)).

DomusKit is distributed under the MIT License. It is built upon [HomeSpan](https://github.com/HomeSpan/HomeSpan) by Gregg E. Berman and retains the original upstream MIT copyright notice (`Copyright (c) 2020-2026 Gregg E. Berman`). DomusKit modifications are Copyright (c) 2026 Rattapon A. See [LICENSE](LICENSE) for the full license text.

## 1-Click Web Installer (Plug & Play — ไม่ต้องเขียนโค้ด)

**ติดตั้ง DomusKit ลงบอร์ด ESP32 ได้ทันทีผ่านเบราว์เซอร์:** [**https://anekhirun.github.io/Domus-Kit/**](https://anekhirun.github.io/Domus-Kit/)

* เสียบสาย USB → เปิดลิงก์ด้านบนด้วย **Google Chrome** หรือ **Microsoft Edge** บนคอมพิวเตอร์ (Windows / macOS / Linux) → กด **เสียบสาย USB แล้วกดติดตั้ง DomusKit / Connect USB & Install DomusKit**
* ระบบตรวจชิป **ESP32 / ESP32-C3 / ESP32-S3 / ESP32-C6** ให้อัตโนมัติ แล้วตั้งค่า Wi-Fi ผ่าน USB (Improv Wi-Fi Serial) หรือผ่าน Captive Portal (`DomusKit-Setup`) จากมือถือ
* หลังติดตั้ง กด **Visit Device** เพื่อเลือกเทมเพลตบอร์ด ตั้งขา GPIO และสแกน QR Code เข้าแอป Apple Home
* ดาวน์โหลดไฟล์ตรงได้ที่หน้าเว็บหรือ [GitHub Releases](https://github.com/anekhirun/Domus-Kit/releases/latest): `.ota.bin` สำหรับอัปเดตผ่านหน้าเว็บบอร์ด `/ota` และ `.factory.bin` สำหรับแฟลชผ่าน USB (offset 0)

### Requirements

|Component | Requirement | See Note |
|---|:---:|:---:|
|Current DomusKit Production Release | **0.4.0** | - |
| Supported Chips | **ESP32, S2, S3, C3, C5, and C6** | [^8266] |
| Minimum Required [Arduino-ESP32 Core](https://github.com/espressif/arduino-esp32) | **3.3.0** | [^fail] |
| Latest Core fully tested with DomusKit | **3.3.11** | [^tested] |
| Minimum Flash Partition Size | **1.9MB** | - |
| Recommended Partition Scheme | **Minimal SPIFFS (1.9MB APP with OTA)** | [^partition] |
| HomeKit Hub | **HomePod or Apple TV** | [^homehub] |

[^8266]:DomusKit cannot be run on an ESP-8266, though DomusKit's [SpanCast](https://github.com/HomeSpan/SpanCast) companion library does provide full support for ESP-8266 devices to be used as remote sensors for DomusKit

[^fail]: The current production release of DomusKit will fail to compile under any Arduino-ESP32 Core release earlier than the minimum version listed.  However, prior versions of DomusKit can be compiled and run under earlier versions of the Core.  The README file under the upstream [HomeSpan branches](https://github.com/HomeSpan/HomeSpan/branches/all) for each release provides details on which version of the Core can be used for that release

[^tested]: Later releases may work fine, but have not (yet) been tested.  Note DomusKit does *not* support the use of alpha, beta, or pre-release candidates of the Arduino-ESP32 Core - testing is only done on production releases of the Core.

[^homehub]: Apple's HomeKit architecture [requires the use of a Home Hub](https://support.apple.com/en-us/HT207057) (either a HomePod or Apple TV) for full and proper operation of any HomeKit device, including those based on DomusKit.  ***Use of DomusKit without a Home Hub is NOT supported.***

[^partition]: This recommendation assumes an ESP device with 4MB of flash memory.  For devices with 8MB or more of flash memory you may choose any partition scheme that provides at least 1.9MB APP space and 1.9MB of OTA space (if using OTA)

### DomusKit Highlights

* Provides a natural, intuitive, and **very** easy-to-use framework
* Utilizes a unique *Service-Centric* approach to creating HomeKit devices
* Takes full advantage of the widely-popular Arduino IDE
* 100% HAP-R2 compliance
* Dozens of integrated HomeKit Services
* Operates in either Accessory or Bridge mode
* Supports pairing with Setup Codes or QR Codes
* Supports both WiFi and Ethernet connectivity to your home network
* Supports dual-stack use of both IPv4 and IPv6 addresses

### For the DomusKit Developer

* Extensive use of the Arduino Serial Monitor
  * Real-time, easy-to-understand diagnostics
  * Complete transparency to every underlying HomeKit action, data request, and data response
  * Command-line interface with a variety of info, debugging, and configuration commands
* Built-in database validation to ensure your configuration meets all HAP requirements
* Dedicated classes that utilize the ESP32's 16-channel PWM peripheral for easy control of:
  * LED Brightness (including auto-fading)
  * Servo Motors
* Integrated Push Button and Toggle Switch functionality supporting single, double, and long presses of:
  * Physical pushbuttons that connect an ESP32 pin to either ground or VCC
  * Touch pads/sensors connected to an ESP32 pin (for ESP32 devices that support touch pads)
* Integrated access to the ESP32's on-chip Remote Control peripheral for easy generation of IR and RF signals
* Dedicated classes to control one- and two-wire addressable RGB LEDs and LED strips
* Dedicated classes to control stepper motors that can run smoothly in the background without interfering with DomusKit
* Dedicated companion library that facilitates seamless point-to-point communication between ESP32 devices using ESP-NOW
* Integrated Web Log for user-defined log messages
* Extensively-commented Tutorial Sketches taking you from the very basics of DomusKit through advanced HomeKit topics
* Additional examples and projects showcasing real-world implementations of DomusKit
* A complete set of documentation explaining every aspect of the DomusKit API

### For the DomusKit End-User

* Embedded WiFi Access Point and Web Interface to allow end-users (non-developers) to:
  * Set up DomusKit with their own home WiFi Credentials
  * Create their own HomeKit Pairing Setup Code
* Status LED and Control Button to allow end-users to:
  * Force-unpair the device from HomeKit
  * Perform a Factory Reset
  * Launch the WiFi Access Point
* A standalone, detailed End-User Guide

## What's New in v0.4.0

### 1. 11 No-Code Device Types in `DomusKitApp`

* **Switches, Outlets, Lights, and PWM Dimmers** — 1–4 channels with brightness control, physical push buttons and rocker wall switches.
* **Addressable RGB / RGBW / RGBCW / FW1906 6-byte Pixel Strips** — hue/saturation, brightness, color temperature (RGBCW) and 3–8 byte pixel formats including 6-byte FW1906 strips.
* **Smart Fans** — 0–100% speed control using PWM or a relay.
* **2-Relay Motorized Curtains & Roller Blinds** — open/stop/close, position slider and travel time with a **350 ms reversal dead-time safety interlock**.
* **Garage Doors & Gates** — trigger-pulse relay control plus reed door sensor state.
* **Door/Window Contact Sensors & Motion / Radar Presence Sensors** — normally-open/active-low inputs for contact, PIR, radar and presence modules.
* **Temperature & Humidity Sensors** — zero-dependency, non-blocking drivers for **`DHT22`, `DHT11`, `DS18B20`, `SHT3x`, and `AHT20`**.
* Expanded board presets and the bilingual Thai/English dashboard cover every device type, and the port-80 dashboard now always returns after exiting the Setup AP/Captive Portal (including Save & Connect, which closes the AP server and moves directly to `HS_WIFI_CONNECTING` without emitting `HS_AP_TERMINATED`).

### 2. 1-Click Full Backup, Restore & Board Clone

* **`/api/backup`** downloads all settings plus HomeKit pairing data as a single JSON file.
* **`/api/restore`** restores configuration and, when pairing data is included, **`syncPairingSetup`** re-synchronizes the pairing/Setup payload so a replacement board keeps the same identity.
* Replace a broken board or clone a configured unit **without re-pairing or losing Apple Home automations**.

### 3. 1-Click Online Firmware Update & Streaming `/ota`

* The local dashboard checks a **CORS-enabled GitHub Pages** manifest (`https://anekhirun.github.io/Domus-Kit/manifest.json`), picks the matching chip `.ota.bin`, streams it to `/ota` with **`DomusKitMagicCookie##2026`** validation, and keeps **Auto-Rollback** protection.
* Existing v0.3.0 boards can upload the v0.4.0 `.ota.bin` from the local dashboard without losing settings.
* The release workflow builds all four chips, attaches versioned assets to GitHub Releases on `v*` tags, and skips duplicate GitHub Pages deployment on tag pushes.

### 4. 24/7 Hardware Longevity, Diagnostics & Recovery

* **Core NVS Write Coalescing** — `setNvsSaveDelay(2000)` batches rapid NVS writes with `flushNvs()` support, reducing flash wear for high-frequency changes such as dimmer/PWM sliders.
* **Smart Auto-Recover** — default 30-minute offline Wi-Fi watchdog flushes pending NVS writes and reboots to restore connectivity.
* **Live Diagnostics & Event Logs** panel in the dashboard showing uptime, free/minimum heap, reset reason, Auto-Recover state and recent events.

### 5. v0.4.0 Flash & RAM Usage

Measured with `arduino-cli 1.6.0`, Arduino-ESP32 core **3.3.11**, final v0.4.0 source:

**Core Library — `src/src.ino`** (FQBN `esp32:esp32:esp32`, max Flash 1,310,720 bytes):

| Build | Flash (bytes) | Flash % | RAM (bytes) | RAM % |
|---|---:|---:|---:|---:|
| v0.4.0 Default (all features on) | 1,252,452 | 95% | 57,184 | 17% |
| v0.4.0 Slim (all opt-out flags off) | 1,163,920 | 88% | 53,152 | 16% |

Slim flags: `-DDK_ENABLE_WEBLOG=0 -DDK_ENABLE_OTA=0 -DDK_ENABLE_ETHERNET=0 -DDK_ENABLE_SPANPOINT=0 -DDK_ENABLE_CAPTIVE_DNS=0 -DDK_LOG_MAX_LEVEL=0`

**`firmware/DomusKitApp`** (all four chips, `PartitionScheme=min_spiffs`, max Flash 1,966,080 bytes):

| Chip | FQBN | Flash (bytes) | Flash % | RAM (bytes) | RAM % |
|---|---|---:|---:|---:|---:|
| ESP32 | `esp32:esp32:esp32:PartitionScheme=min_spiffs` | 1,477,040 | 75% | 61,776 | 18% |
| ESP32-C3 | `esp32:esp32:esp32c3:PartitionScheme=min_spiffs` | 1,572,525 | 79% | 49,096 | 14% |
| ESP32-S3 | `esp32:esp32:esp32s3:PartitionScheme=min_spiffs` | 1,445,056 | 73% | 58,768 | 17% |
| ESP32-C6 | `esp32:esp32:esp32c6:PartitionScheme=min_spiffs` | 1,584,646 | 80% | 55,796 | 17% |

## What's New in v0.3.0

### 1. DomusKit Plug & Play Web Flasher & `DomusKitApp` Universal No-Code Firmware

* **ESP Web Tools Web Flasher** at [https://anekhirun.github.io/Domus-Kit/](https://anekhirun.github.io/Domus-Kit/) — bilingual Thai/English landing page that auto-detects **ESP32, ESP32-C3, ESP32-S3, and ESP32-C6** and flashes the full factory image in one click over USB (WebSerial).
* **`DomusKitApp` universal no-code firmware** (`firmware/DomusKitApp/`):
  * Bilingual Thai/English web dashboard on port 80
  * **Switch / Outlet / Light / PWM Dimmer** channels (1–4 channels)
  * Physical **push buttons & rocker wall switches** (SpanButton / SpanToggle)
  * Board presets: **ESP32 DevKit, ESP32-C3 SuperMini, Sonoff Basic/Mini, 4-Channel Relay Board**, PWM Dimmer, and Custom pins
  * **USB Improv Wi-Fi Serial v1** provisioning (Chrome Web Flasher compatible) plus standalone fallback: unprovisioned boot with no USB Improv activity for 8 s automatically launches the `DomusKit-Setup` Captive Portal AP
  * **Printable HomeKit QR label** with Setup Code and Setup ID
  * **Streaming HTTP Web OTA (`/ota`)** with `DomusKitMagicCookie##2026` verification and **Auto-Rollback** protection
* **Automated multi-chip firmware release workflow** (`.github/workflows/release-firmware.yml`) builds all four chips on tags `v*` / `main` changes, publishes `.factory.bin` + `.ota.bin` + `SHA256SUMS.txt` to GitHub Pages (same-origin, no CORS issues) and attaches versioned assets to GitHub Releases.

### 2. Auto-Popup Bilingual Captive Portal & Offline SVG QR Generator

* **Captive DNS + bilingual portal** (`DK_ENABLE_CAPTIVE_DNS`): lightweight UDP/53 responder, OS captive-probe redirects, instant `ไทย | EN` toggle, scanned Wi-Fi list with RSSI, setup-code validation, inline pairing QR code and setup code on the success page. Watchdog is fed during scans, the captive AP loop and HTTP request reads so `enableWatchdog(30)` does not starve while configuring Wi-Fi.
* **Offline QR SVG generator** (`QrCodeSvg`): versions 1–5, ECC Level M, Byte mode, Reed–Solomon GF(256), pure C++ with no network dependency; exposed through `getQRSvg()`.
* **Unique per-device setup codes** via `enableAutoSetupCode()` with `getSetupCode()`, `getQRID()` and `getQRPayload()`, plus pairing backup/restore with `exportPairingData()` / `importPairingData()`.

### 3. Exclusive Multi-Task `domusKitPAUSE` Lock & RISC-V CI Matrix

* `domusKitPAUSE` / `domusKitRESUME` now use a self-deadlock-safe exclusive `std::shared_mutex` poll lock with owner tracking, covering manual `poll()`, `autoPoll()`, WebLog serialization and pairing export/import.
* GitHub Actions CI compiles Default and Slim builds across ESP32, ESP32-S3, **ESP32-C3** and **ESP32-C6** (RISC-V targets use `PartitionScheme=min_spiffs`), plus `DomusKitApp` for all four chips.

### 4. v0.3.0 Flash & RAM Usage

Measured with `arduino-cli 1.6.0`, Arduino-ESP32 core **3.3.11**:

**Core Library — `src/src.ino`** (FQBN `esp32:esp32:esp32`, max Flash 1,310,720 bytes):

| Build | Flash (bytes) | Flash % | RAM (bytes) | RAM % |
|---|---:|---:|---:|---:|
| v0.3.0 Default (all features on) | 1,251,676 | 95% | 57,168 | 17% |
| v0.3.0 Slim (all opt-out flags off) | 1,163,164 | 88% | 53,136 | 16% |

Slim flags: `-DDK_ENABLE_WEBLOG=0 -DDK_ENABLE_OTA=0 -DDK_ENABLE_ETHERNET=0 -DDK_ENABLE_SPANPOINT=0 -DDK_ENABLE_CAPTIVE_DNS=0 -DDK_LOG_MAX_LEVEL=0`

**`firmware/DomusKitApp`** (all four chips, `PartitionScheme=min_spiffs`, max Flash 1,966,080 bytes):

| Chip | FQBN | Flash (bytes) | Flash % | RAM (bytes) | RAM % |
|---|---|---:|---:|---:|---:|
| ESP32 | `esp32:esp32:esp32:PartitionScheme=min_spiffs` | 1,364,791 | 69% | 59,596 | 18% |
| ESP32-C3 | `esp32:esp32:esp32c3:PartitionScheme=min_spiffs` | 1,459,571 | 74% | 48,280 | 14% |
| ESP32-S3 | `esp32:esp32:esp32s3:PartitionScheme=min_spiffs` | 1,342,440 | 68% | 57,280 | 17% |
| ESP32-C6 | `esp32:esp32:esp32c6:PartitionScheme=min_spiffs` | 1,470,438 | 74% | 54,356 | 16% |

## What's New in v0.2.0

### Flash & RAM usage

Measured with `arduino-cli` (`arduino-cli 1.6.0`), Arduino-ESP32 core **3.3.11**, FQBN `esp32:esp32:esp32` (default 4MB Dual-OTA partition, maximum Flash **1,310,720 bytes**), building `src/src.ino`:

| Build | Flash (bytes) | Flash % | RAM (bytes) | RAM % |
|---|---:|---:|---:|---:|
| v0.1.0 (all features) | 1,426,276 | 108% | 61,744 | 18% |
| v0.2.0 Default (all features on) | 1,239,748 | 94% | 57,152 | 17% |
| v0.2.0 Slim (all opt-out flags off) | 1,152,536 | 87% | 53,128 | 16% |

* v0.1.0 exceeded the 4MB Dual-OTA application limit (1,310,720 bytes); v0.2.0 Default and Slim both fit.
* v0.2.0 Default saves **186,528 bytes Flash** and **4,592 bytes RAM** vs v0.1.0.
* v0.2.0 Slim saves a further **87,212 bytes Flash** and **4,024 bytes RAM** vs v0.2.0 Default (**273,740 bytes Flash** / **8,616 bytes RAM** vs v0.1.0).

### Opt-out Feature Flags

Defaults are all ON (`1`/`2`) for exact full-feature behavior — no strings or HTML are compressed or truncated in default mode. Set a flag to `0` at compile time to omit the feature:

| Flag | Default | Effect when disabled |
|---|---:|---|
| `DK_ENABLE_WEBLOG` | `1` | Removes WebLog HTML/JSON generation, NTP time task, and log ring buffer allocation; WebLog public methods become compile-safe no-ops. |
| `DK_ENABLE_OTA` | `1` | Removes `ArduinoOTA`/`SpanOTA` code and OTA password initialization; `enableOTA()` returns `-1`. |
| `DK_ENABLE_ETHERNET` | `1` | Removes `ETH.h`, Ethernet event handling, and Ethernet status paths; build is Wi-Fi only. |
| `DK_ENABLE_SPANPOINT` | `1` | Removes the ESP-NOW `SpanPoint` class and implementation. |
| `DK_LOG_MAX_LEVEL` | `2` | Maximum compiled log level: `0` keeps only `LOG0`, `1` adds `LOG1`, `2` includes `LOG2` (lower levels compile out). |

Because library `.cpp` units are compiled separately from the `.ino` sketch, these flags must be passed as **compiler build flags** so every translation unit sees the same setting (defining them only inside a sketch is not sufficient):

* **arduino-cli:**
  ```sh
  arduino-cli compile --fqbn esp32:esp32:esp32 \
    --build-property "compiler.cpp.extra_flags=-DDK_ENABLE_WEBLOG=0 -DDK_ENABLE_OTA=0 -DDK_ENABLE_ETHERNET=0 -DDK_ENABLE_SPANPOINT=0 -DDK_LOG_MAX_LEVEL=0" \
    src/src.ino
  ```
* **PlatformIO (`platformio.ini`):**
  ```ini
  build_flags =
    -DDK_ENABLE_WEBLOG=0
    -DDK_ENABLE_OTA=0
    -DDK_ENABLE_ETHERNET=0
    -DDK_ENABLE_SPANPOINT=0
    -DDK_LOG_MAX_LEVEL=0
  ```
* **Arduino IDE / `boards.local.txt`:** add board-specific defines (use the matching board prefix, e.g. `esp32s3.` for ESP32-S3), or set `compiler.cpp.extra_flags` in `platform.local.txt`:
  ```properties
  esp32.build.defines=-DDK_ENABLE_WEBLOG=0 -DDK_ENABLE_OTA=0 -DDK_ENABLE_ETHERNET=0 -DDK_ENABLE_SPANPOINT=0 -DDK_LOG_MAX_LEVEL=0
  ```

### Other changes

* **HAP transport hardening & memory optimization** — lightweight `HapOut`/TLV8 writer replaces `std::ostream`, bounded HTTP header/Content-Length parsing, and wrap-safe Pair-Setup cooldown backoff.
* **GitHub Actions CI** (`.github/workflows/build.yml`) — compiles the default and Slim builds across ESP32, ESP32-S3, ESP32-C3, and ESP32-C6, publishes Flash/RAM sizes, and enforces the 1,310,720-byte ESP32 Flash budget.
* **New examples** — `examples/20-AdditionalPairing` (multi-admin pairing window), `examples/21-WebLogJSON` (custom CSS WebLog and `/status?format=json`), and `examples/22-FW1906_6BytePixel` (6-byte FW1906-style addressable pixels).

# DomusKit Resources

DomusKit includes the following documentation:

* [Getting Started with DomusKit](docs/GettingStarted.md) - setting up the software and the hardware needed to develop DomusKit devices
* [DomusKit API Overview](docs/Overview.md) - an overview of the DomusKit API, including a step-by-step guide to developing your first DomusKit Sketch
* [DomusKit Tutorials](docs/Tutorials.md) - a guide to DomusKit's tutorial-sketches
* [DomusKit Services and Characteristics](docs/ServiceList.md) - a list of all HAP Services and Characterstics supported by DomusKit
* [DomusKit Accessory Categories](docs/Categories.md) - a list of all HAP Accessory Categories defined by DomusKit
* [DomusKit Command-Line Interface (CLI)](docs/CLI.md) - configure a DomusKit device's WiFi Credentials, modify its HomeKit Setup Code, monitor and update its status, and access detailed, real-time device diagnostics from the Arduino IDE Serial Monitor
* [DomusKit WiFi and Ethernet Connectivity](docs/Networks.md) - a high-level discussion of DomusKit's WiFi and Ethernet connectivity options
* [DomusKit User Guide](docs/UserGuide.md) - turnkey instructions on how to configure an already-programmed DomusKit device's WiFi Credentials, modify its HomeKit Setup Code, and pair the device to HomeKit.  No computer needed!
* [DomusKit API Reference](docs/Reference.md) - a complete guide to the DomusKit Library API
* [DomusKit Status and the DomusKit Status LED](docs/HS_STATUS.md) - how to programmatically read DomusKit's Status and interpret the Status LED flashing patterns
* [DomusKit QR Codes](docs/QRCodes.md) - create and use QR Codes for pairing DomusKit devices
* [DomusKit OTA](docs/OTA.md) - update your sketches Over-the-Air directly from the Arduino IDE without a serial connection
* [DomusKit Watchdog Timer](docs/WDT.md) - optional protection that can trigger an automatic reboot if your sketch hangs or freezes for an extended period of time
* [DomusKit PWM](docs/PWM.md) - integrated control of standard LEDs and Servo Motors using the ESP32's on-chip PWM peripheral
* [DomusKit RFControl](docs/RMT.md) - easy generation of RF and IR Remote Control signals using the ESP32's on-chip RMT peripheral
* [DomusKit Pixels](docs/Pixels.md) - integrated control of addressable one- and two-wire RGB and RGBW LEDs and LED strips
* [DomusKit Stepper Motor Control](docs/Stepper.md) - integrated control of stepper motors, including PWM microstepping
* [DomusKit Television Services](docs/TVServices.md) - how to use HomeKit's undocumented Television Services and Characteristics
* [DomusKit Message Logging](docs/Logging.md) - how to generate log messages for display on the Arduino Serial Monitor as well as optionally posted to an integrated Web Log page
* [DomusKit TLV8 Characteristics](docs/TLV8.md) - classes and methods for creating TLV8 objects to use with TLV8-based Characteristics
* [DomusKit Device Cloning](docs/Cloning.md) - seamlessly swap a broken device for a new one without needing to re-pair and lose HomeKit automations
* [DomusKit Projects](https://github.com/topics/domuskit) - real-world applications of the DomusKit Library
* [DomusKit FAQ](docs/FAQ.md) - answers to frequently-asked questions
* [Solutions to Common Problems](docs/Solutions.md) - resolutions to some common problems when using/compiling DomusKit
* [DomusKit Reference Sketches](https://github.com/HomeSpan/HomeSpanReferenceSketches) - a collection of self-contained Reference Sketches showcasing some of the more complex HomeKit Services, such as Thermostats and Irrigation Systems

Note that all documentation is version-controlled and tied to each branch.  The *master* branch generally points to the latest release.  The *dev* branch, when available, will contain code under active development.

### Companion Libraries

Standalone libraries designed to work with DomusKit.  Links to separate repositories with full documentation and complete examples:

* [DomusKit SpanCast](https://github.com/HomeSpan/SpanCast) - provides point-to-point, bi-directional communication between ESP32 Devices using ESP-NOW.  See also the [RemoteSensors](docs/Tutorials.md#remotesensors) example on the Tutorials page

### Translated Documentation

A user-created repository containing a Chinese translation of the DomusKit documentation can be found at [https://github.com/abackup/HomeSpan-Chinese](https://github.com/abackup/HomeSpan-Chinese).  Note DomusKit is not responsible for the content of this repository - please direct any questions about the content of the translations to the issues page for that repository.

# External Resources

In addition to DomusKit resources, developers who are new to HomeKit programming may find useful Chapters 8 and 9 of Apple's HomeKit Accessory Protocol Specification, Non-Commercial Version, Release R2 (HAP-R2). This document is unfortunately no longer available from Apple (perhaps because it was last updated July, 2019, and is now somewhat out-of-date).  However, you may be able find copies of this document elsewhere on the web.  Note Apple has not replaced the HAP-R2 document with any other versions for non-commercial use, and Apple's open-source [HomeKit ADK](https://github.com/apple/HomeKitADK) only reflects the original HAP-R2 specs (rather than all the latest Services and Characteristics available in HomeKit for commercial devices).

---
### Matter and Thread

There are no plans to make DomusKit compatible with Matter since DomusKit was structured entirely around HAP R2.  In addition, both Apple and Espressif have released Matter SDKs for public use, reducing the need for yet another Matter SDK.

### Feedback or Questions?

Please post bug reports or other problems with DomusKit to the [Issues Board](https://github.com/anekhirun/Domus-Kit/issues).  Please post all other questions about DomusKit (use, functionality, specs, examples, etc.) or any ideas or recommendations you may have for new functionality, or any general feedback about DomusKit or HomeKit, to the [Discussion Board](https://github.com/anekhirun/Domus-Kit/discussions).  For general questions or feedback not related to a specific DomusKit issue or function, you can email the maintainer directly at [anekhirun01@gmail.com](mailto:anekhirun01@gmail.com).

### About the Author

DomusKit is developed and maintained by Rattapon A. ([https://github.com/anekhirun/Domus-Kit](https://github.com/anekhirun/Domus-Kit)).  DomusKit builds upon the original [HomeSpan](https://github.com/HomeSpan/HomeSpan) library created by Gregg E. Berman and retains its upstream MIT copyright notice (see [Credits & License](#credits--license)).
