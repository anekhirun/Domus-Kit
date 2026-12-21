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

// DomusKitApp - dynamic HomeKit accessory builder for switches, outlets,
// lights and PWM dimmers, with physical wall button support.

#pragma once

#include <Arduino.h>
#include <DomusKit.h>
#include "AppConfig.h"

// Active-low / active-high status LED wrapper for Blinker (supports the
// on-board active-low LED on ESP32-C3 SuperMini GPIO8 and Sonoff GPIO13).
class InvertedLED : public Blinkable {
  int pin;
  bool activeLow;

 public:
  InvertedLED(int pinNumber, bool lowActive = true) : pin(pinNumber), activeLow(lowActive) {
    pinMode(pin, OUTPUT);
    digitalWrite(pin, activeLow ? HIGH : LOW);  // start in OFF state
  }

  void on() override {
    digitalWrite(pin, activeLow ? LOW : HIGH);
  }

  void off() override {
    digitalWrite(pin, activeLow ? HIGH : LOW);
  }

  int getPin() override {
    return pin;
  }
};

// Runtime interface shared by all four channel service types.
class AppChannelControl {
 public:
  uint8_t index = 0;
  uint8_t type = 0;
  char name[DK_APP_CHANNEL_NAME_BYTES] = "";
  int8_t relayPin = -1;
  bool activeLow = false;
  uint8_t powerOnState = 2;
  int8_t buttonPin = -1;
  uint8_t buttonMode = 0;

  virtual ~AppChannelControl() {}

  virtual bool isOn() = 0;
  virtual int brightness() = 0;
  virtual void setChannel(bool on, int bright = -1) = 0;
  virtual void applyState() = 0;
};

extern AppChannelControl *appChannelServices[DK_APP_MAX_CHANNELS];

// Shared implementation for on/off channels (Switch, Outlet, LightBulb).
class BinaryChannelBase : public AppChannelControl {
 protected:
  SpanCharacteristic *power = nullptr;

  void applyRelay(bool on) {
    if (relayPin < 0) return;
    digitalWrite((uint8_t)relayPin,
                 activeLow ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
  }

  void initBinary(uint8_t idx, const ChannelConfig &c, bool withOutletInUse) {
    index = idx;
    AppChannelControl::type = c.type;
    strncpy(name, c.name, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    relayPin = c.relayPin;
    activeLow = c.activeLow;
    powerOnState = c.powerOnState;
    buttonPin = c.buttonPin;
    buttonMode = c.buttonMode;

    bool persist = (c.powerOnState == 2);
    bool initialOn = (c.powerOnState == 1);

    if (relayPin >= 0) {
      pinMode((uint8_t)relayPin, OUTPUT);
      applyRelay(initialOn);
    }

    power = new Characteristic::On(initialOn, persist);
    if (withOutletInUse) {
      new Characteristic::OutletInUse(true);
    }
    new Characteristic::ConfiguredName(name);

    if (buttonPin >= 0) {
      if (buttonMode == 1) {
        new SpanToggle((int)buttonPin);
      } else {
        new SpanButton((int)buttonPin);
      }
    }

    // Re-apply after Characteristic construction so powerOnState=Restore works.
    applyState();
  }

  bool updateBinary() {
    bool on = power->getNewVal<bool>();
    applyRelay(on);
    return true;
  }

  void handleButton(int pressType) {
    // Momentary push button toggles on SINGLE press.
    // Rocker toggle (SpanToggle) toggles on each flip (OPEN/CLOSED).
    if (buttonMode == 0 && pressType != SpanButton::SINGLE) return;
    setChannel(!isOn(), -1);
  }

 public:
  bool isOn() override {
    return power ? power->getVal<bool>() : false;
  }

  int brightness() override {
    return isOn() ? 100 : 0;
  }

  void setChannel(bool on, int bright = -1) override {
    (void)bright;
    if (power->getVal<bool>() != on) {
      power->setVal(on);
    }
    applyRelay(on);
  }

  void applyState() override {
    applyRelay(isOn());
  }
};

struct AppSwitchService : public Service::Switch, public BinaryChannelBase {
  AppSwitchService(uint8_t idx, const ChannelConfig &c) : Service::Switch() {
    initBinary(idx, c, false);
  }

  boolean update() override {
    return updateBinary();
  }

  void button(int pin, int pressType) override {
    (void)pin;
    handleButton(pressType);
  }
};

struct AppOutletService : public Service::Outlet, public BinaryChannelBase {
  AppOutletService(uint8_t idx, const ChannelConfig &c) : Service::Outlet() {
    initBinary(idx, c, true);
  }

  boolean update() override {
    return updateBinary();
  }

  void button(int pin, int pressType) override {
    (void)pin;
    handleButton(pressType);
  }
};

struct AppLightService : public Service::LightBulb, public BinaryChannelBase {
  AppLightService(uint8_t idx, const ChannelConfig &c) : Service::LightBulb() {
    initBinary(idx, c, false);
  }

  boolean update() override {
    return updateBinary();
  }

  void button(int pin, int pressType) override {
    (void)pin;
    handleButton(pressType);
  }
};

// PWM dimmable light: On + Brightness (0-100%) driven through DomusKit LedPin.
struct AppDimmerService : public Service::LightBulb, public AppChannelControl {
  SpanCharacteristic *power = nullptr;
  SpanCharacteristic *level = nullptr;
  LedPin *ledPin = nullptr;

  AppDimmerService(uint8_t idx, const ChannelConfig &c) : Service::LightBulb() {
    index = idx;
    AppChannelControl::type = c.type;
    strncpy(name, c.name, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    relayPin = c.relayPin;
    activeLow = c.activeLow;
    powerOnState = c.powerOnState;
    buttonPin = c.buttonPin;
    buttonMode = c.buttonMode;

    bool persist = (c.powerOnState == 2);
    bool initialOn = (c.powerOnState == 1);

    power = new Characteristic::On(initialOn, persist);
    level = new Characteristic::Brightness(100, persist);
    level->setRange(0, 100, 1);
    new Characteristic::ConfiguredName(name);

    if (relayPin >= 0) {
      // Hardware LEDC output inversion handles active-low dimmer modules.
      ledPin = new LedPin((uint8_t)relayPin, 0.0f, DEFAULT_PWM_FREQ, activeLow);
    }

    if (buttonPin >= 0) {
      if (buttonMode == 1) {
        new SpanToggle((int)buttonPin);
      } else {
        new SpanButton((int)buttonPin);
      }
    }

    applyState();
  }

  void applyOutput(bool on, int bright) {
    if (!ledPin) return;
    if (bright < 0) bright = 0;
    if (bright > 100) bright = 100;
    float duty = on ? (float)bright : 0.0f;
    ledPin->set(duty);
  }

  bool isOn() override {
    return power ? power->getVal<bool>() : false;
  }

  int brightness() override {
    return level ? level->getVal<int>() : 0;
  }

  void setChannel(bool on, int bright = -1) override {
    if (bright >= 0 && level) {
      if (bright > 100) bright = 100;
      if (level->getVal<int>() != bright) {
        level->setVal(bright);
      }
    }
    if (power && power->getVal<bool>() != on) {
      power->setVal(on);
    }
    applyState();
  }

  void applyState() override {
    applyOutput(isOn(), brightness());
  }

  boolean update() override {
    bool on = power->getNewVal<bool>();
    int bright = level->getNewVal<int>();
    applyOutput(on, bright);
    return true;
  }

  void button(int pin, int pressType) override {
    (void)pin;
    if (buttonMode == 0 && pressType != SpanButton::SINGLE) return;
    setChannel(!isOn(), -1);
  }
};

inline Category appCategoryForConfig(const AppConfig &cfg) {
  int enabled = 0;
  uint8_t firstType = 0;
  for (int i = 0; i < cfg.numChannels; i++) {
    if (!cfg.channels[i].enabled) continue;
    if (enabled == 0) firstType = cfg.channels[i].type;
    enabled++;
  }
  if (enabled > 1) return Category::Bridges;
  switch (firstType) {
    case 0:  return Category::Switches;
    case 1:  return Category::Outlets;
    case 2:
    case 3:  return Category::Lighting;
    default: return Category::Switches;
  }
}

inline void buildAccessories(const AppConfig &cfg) {
  int enabledCount = 0;
  for (int i = 0; i < cfg.numChannels; i++) {
    if (cfg.channels[i].enabled) enabledCount++;
  }
  bool bridgeMode = (enabledCount > 1);

  auto addAccessoryInfo = [](const char *name) {
    new Service::AccessoryInformation();
    new Characteristic::Identify();
    new Characteristic::Name(name);
    new Characteristic::Manufacturer("DomusKit");
    new Characteristic::Model(appChipModelName());
    new Characteristic::FirmwareRevision(DOMUSKIT_VERSION);
  };

  for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) {
    appChannelServices[i] = nullptr;
  }

  if (bridgeMode) {
    new SpanAccessory();
    addAccessoryInfo(cfg.deviceName);
  }

  bool standaloneCreated = false;
  for (int i = 0; i < cfg.numChannels; i++) {
    const ChannelConfig &ch = cfg.channels[i];
    if (!ch.enabled) continue;

    if (bridgeMode) {
      new SpanAccessory();
      addAccessoryInfo(ch.name);
    } else if (!standaloneCreated) {
      new SpanAccessory();
      addAccessoryInfo(ch.name);
      standaloneCreated = true;
    }

    AppChannelControl *ctrl = nullptr;
    switch (ch.type) {
      case 0: {
        AppSwitchService *svc = new AppSwitchService((uint8_t)i, ch);
        ctrl = static_cast<BinaryChannelBase *>(svc);
        break;
      }
      case 1: {
        AppOutletService *svc = new AppOutletService((uint8_t)i, ch);
        ctrl = static_cast<BinaryChannelBase *>(svc);
        break;
      }
      case 2: {
        AppLightService *svc = new AppLightService((uint8_t)i, ch);
        ctrl = static_cast<BinaryChannelBase *>(svc);
        break;
      }
      case 3:
      default: {
        AppDimmerService *svc = new AppDimmerService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
    }
    appChannelServices[i] = ctrl;
  }
}

inline AppChannelControl *getChannelControl(int ch) {
  if (ch < 0 || ch >= DK_APP_MAX_CHANNELS) return nullptr;
  return appChannelServices[ch];
}

inline bool setChannelState(int ch, bool on, int brightness = -1) {
  AppChannelControl *ctrl = getChannelControl(ch);
  if (!ctrl) return false;
  ctrl->setChannel(on, brightness);
  return true;
}
