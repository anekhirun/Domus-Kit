# Welcome!

Welcome to DomusKit - a robust and extremely easy-to-use Arduino library for creating your own [ESP32-based](https://www.espressif.com/en/products/modules/esp32) HomeKit devices entirely within the [Arduino IDE](http://www.arduino.cc).

DomusKit provides a microcontroller-focused implementation of Apple's HomeKit Accessory Protocol Specification Release R2 (HAP-R2) designed specifically for the Espressif ESP32 microcontroller running within the Arduino IDE.  DomusKit pairs directly to HomeKit via your home WiFi network without the need for any external bridges or components.  With DomusKit you can use the full power of the ESP32's I/O functionality to create custom control software and/or hardware to automatically operate external devices from the Home App on your iPhone, iPad, or Mac, or with Siri.

### Credits & License

DomusKit is built upon [HomeSpan](https://github.com/HomeSpan/HomeSpan) by Gregg E. Berman (MIT License). Legacy sketches using `#include "HomeSpan.h"` remain supported via the compatibility shim.

### Requirements

|Component | Requirement | See Note |
|---|:---:|:---:|
|Current DomusKit Production Release | **0.1.0** | - |
| Supported Chips | **ESP32, S2, S3, C3, C5, and C6** | [^8266] |
| Minimum Required [Arduino-ESP32 Core](https://github.com/espressif/arduino-esp32) | **3.3.0** | [^fail] |
| Latest Core fully tested with DomusKit | **3.3.10** | [^tested] |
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

## Latest Update - DomusKit 0.1.0

### New Features

* **First DomusKit release** — a rebranded and hardened continuation of HomeSpan 2.1.9
  * hardened security, PSRAM support, and dynamic Ethernet/Wi-Fi fallback
  * external CSS URI support and JSON diagnostics (`format=json`) in the integrated Web Log
  * multi-admin pairing window and 3-8 byte Pixel IC support
  * backward-compatible `HomeSpan.h` compatibility shim for legacy sketches (see Credits & License above)

See the upstream [HomeSpan Releases](https://github.com/HomeSpan/HomeSpan/releases) for the history of changes inherited from HomeSpan.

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
* [DomusKit Projects](https://github.com/topics/homespan) - real-world applications of the DomusKit Library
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

Please post bug reports or other problems with DomusKit to the [Issues Board](https://github.com/anekhirun/DomusKit/issues).  Please post all other questions about DomusKit (use, functionality, specs, examples, etc.) or any ideas or recommendations you may have for new functionality, or any general feedback about DomusKit or HomeKit, to the [Discussion Board](https://github.com/anekhirun/DomusKit/discussions).  For general questions or feedback not related to a specific DomusKit issue or function, you can email the maintainer directly at [anekhirun01@gmail.com](mailto:anekhirun01@gmail.com).

### About the Author

HomeSpan was developed and continues to be maintained and supported by Gregg Berman.  It was originally conceived to solve the pesky problem of not being able to operate an RF-controlled kitchen vent hood with Siri.  I hope you find it useful as well as fun to use.

This is my second large-scale open-source project --- my first was the design of an open-source sytem for operating model railroads using nothing more than an Arduino Uno and Arduino Motor Shield to generate digital command and control (DCC) signals.  Though I have not been involved with the model railroading hobby for many years, videos showcasing my original system (dubbed DCC++), along with detailed tutorials of how it works, are still available on the [DCC++ YouTube Channel](https://www.youtube.com/@dcc2840/videos). 
