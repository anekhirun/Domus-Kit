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

// DomusKitApp - dynamic HomeKit accessory builder for all 11 channel types:
// switches, outlets, lights, PWM dimmers, addressable pixels, fans, curtains,
// garage doors, contact sensors, motion sensors and temperature/humidity sensors.

#pragma once

#include <Arduino.h>
#include <DomusKit.h>
#include "AppConfig.h"
#include "AppCurtainLogic.h"
#include "AppSensors.h"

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

struct AppChannelCommand {
  bool hasOn = false;
  bool on = false;
  bool hasBrightness = false;
  int brightness = 0;
  bool hasHue = false;
  int hue = 0;
  bool hasSat = false;
  int sat = 0;
  bool hasColorTemp = false;
  int colorTemp = 250;
  bool hasTargetPos = false;
  int targetPos = 0;
  char command[12] = "";

  bool hasAny() const {
    return hasOn || hasBrightness || hasHue || hasSat || hasColorTemp ||
           hasTargetPos || command[0] != '\0';
  }

  bool commandIs(const char *name) const {
    return command[0] != '\0' && name && strcasecmp(command, name) == 0;
  }
};

// Runtime interface shared by all 11 channel service types.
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
  uint8_t subType = 0;
  int8_t auxPin = -1;
  uint16_t travelSec = 15;
  uint16_t pulseMs = 500;
  uint16_t pixelCount = 30;
  char pixelType[9] = "GRB";

  virtual ~AppChannelControl() {}

  virtual bool isOn() { return false; }
  virtual int brightness() { return 0; }
  virtual int hue() { return 0; }
  virtual int saturation() { return 0; }
  virtual int colorTemperature() { return 0; }
  virtual int position() { return 0; }
  virtual int targetPosition() { return 0; }
  virtual int moveState() { return 2; }       // HAP PositionState: 2 = Stopped
  virtual int doorState() { return 1; }       // HAP CurrentDoorState: 1 = Closed
  virtual bool sensorDetected() { return false; }
  virtual float temperatureC() { return 0.0f; }
  virtual float humidity() { return 0.0f; }
  virtual bool hasHumidity() { return false; }
  virtual bool sensorValid() { return false; }
  virtual bool sensorOk() { return true; }

  virtual void setChannel(bool on, int bright = -1) {
    (void)on;
    (void)bright;
  }
  virtual void applyState() {}
  virtual void poll() {}

  virtual bool control(const AppChannelCommand &cmd) {
    if (cmd.command[0]) {
      if (cmd.commandIs("toggle")) {
        setChannel(!isOn(), -1);
        return true;
      }
      if (cmd.commandIs("on")) {
        setChannel(true, -1);
        return true;
      }
      if (cmd.commandIs("off")) {
        setChannel(false, -1);
        return true;
      }
      return false;
    }
    if (cmd.hasOn || cmd.hasBrightness) {
      if (!cmd.hasOn && (type == 0 || type == 1 || type == 2)) return false;
      bool targetOn = cmd.hasOn ? cmd.on : ((cmd.hasBrightness && type == 3) ? (cmd.brightness > 0) : isOn());
      int bright = -1;
      if (cmd.hasBrightness) {
        bright = cmd.brightness;
        if (bright < 0) bright = 0;
        if (bright > 100) bright = 100;
      }
      setChannel(targetOn, bright);
      return true;
    }
    return false;
  }

  virtual void appendStatusJson(String &j) {
    j += ",\"sub\":";
    j += String((int)subType);
    j += ",\"pxt\":\"";
    j += Utils::escapeJSONString(pixelType);
    j += "\"";
    j += ",\"pxn\":";
    j += String((int)pixelCount);
    j += ",\"on\":";
    j += (isOn() ? "true" : "false");
    j += ",\"brightness\":";
    j += String(brightness());
    j += ",\"hue\":";
    j += String(hue());
    j += ",\"sat\":";
    j += String(saturation());
    j += ",\"ct\":";
    j += String(colorTemperature());
    j += ",\"pos\":";
    j += String(position());
    j += ",\"targetPos\":";
    j += String(targetPosition());
    j += ",\"moveState\":";
    j += String(moveState());
    j += ",\"doorState\":";
    j += String(doorState());
    j += ",\"sensorDetected\":";
    j += (sensorDetected() ? "true" : "false");
    j += ",\"tempC\":";
    j += String(temperatureC(), 1);
    j += ",\"humidity\":";
    j += String(humidity(), 1);
    j += ",\"hasHumidity\":";
    j += (hasHumidity() ? "true" : "false");
    j += ",\"sensorValid\":";
    j += (sensorValid() ? "true" : "false");
    j += ",\"sensorOk\":";
    j += (sensorOk() ? "true" : "false");
    j += ",\"travelSec\":";
    j += String((int)travelSec);
  }

 protected:
  void initBase(uint8_t idx, const ChannelConfig &c) {
    index = idx;
    AppChannelControl::type = c.type;
    strncpy(name, c.name, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    relayPin = c.relayPin;
    activeLow = c.activeLow;
    powerOnState = c.powerOnState;
    buttonPin = c.buttonPin;
    buttonMode = c.buttonMode;
    subType = c.subType;
    auxPin = c.auxPin;
    travelSec = c.travelSec;
    pulseMs = c.pulseMs;
    pixelCount = c.pixelCount;
    strncpy(pixelType, c.pixelType, sizeof(pixelType) - 1);
    pixelType[sizeof(pixelType) - 1] = '\0';
  }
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
    initBase(idx, c);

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
    initBase(idx, c);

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

// Addressable RGB/RGBW/RGBCW pixel strip (Pixel RMT driver).
struct AppPixelService : public Service::LightBulb, public AppChannelControl {
  SpanCharacteristic *power = nullptr;
  SpanCharacteristic *level = nullptr;
  SpanCharacteristic *hueChar = nullptr;
  SpanCharacteristic *satChar = nullptr;
  SpanCharacteristic *ctChar = nullptr;
  Pixel *pixel = nullptr;
  bool hasSingleW = false;
  bool hasBothWC = false;
  bool useWhiteMode = false;

  AppPixelService(uint8_t idx, const ChannelConfig &c) : Service::LightBulb() {
    initBase(idx, c);

    hasSingleW = pixelTypeHas('W') && !pixelTypeHas('C');
    hasBothWC = pixelTypeHas('W') && pixelTypeHas('C');

    bool persist = (c.powerOnState == 2);
    bool initialOn = (c.powerOnState == 1);

    power = new Characteristic::On(initialOn, persist);
    level = new Characteristic::Brightness(100, persist);
    level->setRange(0, 100, 1);
    hueChar = new Characteristic::Hue(0, persist);
    satChar = new Characteristic::Saturation(0, persist);
    if (hasBothWC) {
      ctChar = new Characteristic::ColorTemperature(250, persist);
    }
    new Characteristic::ConfiguredName(name);

    if (relayPin >= 0) {
      pixel = new Pixel((int)relayPin, pixelType);
    }

    if (buttonPin >= 0) {
      if (buttonMode == 1) {
        new SpanToggle((int)buttonPin);
      } else {
        new SpanButton((int)buttonPin);
      }
    }

    useWhiteMode = hasBothWC;
    applyState();
  }

  bool pixelTypeHas(char want) const {
    for (size_t i = 0; pixelType[i]; i++) {
      if (toupper((unsigned char)pixelType[i]) == (int)want) return true;
    }
    return false;
  }

  void applyValues(bool on, int bright, int h, int s, int ct, bool whiteMode) {
    if (!pixel) return;
    if (bright < 0) bright = 0;
    if (bright > 100) bright = 100;
    if (h < 0) h = 0;
    if (h > 360) h = 360;
    if (s < 0) s = 0;
    if (s > 100) s = 100;

    if (hasBothWC && whiteMode) {
      if (ct < 140) ct = 140;
      if (ct > 500) ct = 500;
      float kelvin = 1000000.0f / (float)ct;
      float v = on ? (float)bright : 0.0f;
      Pixel::Color col = pixel->CCT(kelvin, v);
      pixel->set(col, pixelCount);
      return;
    }

    float v = on ? (float)bright : 0.0f;
    if (hasSingleW && s < 10) {
      // Blend the dedicated white LED in cleanly for low-saturation colors.
      float w = v * (float)(10 - s) / 10.0f;
      float rgbV = v * (float)s / 10.0f;
      Pixel::Color col = Pixel::Color().HSV((float)h, (float)s, rgbV, (double)w, 0.0);
      pixel->set(col, pixelCount);
      return;
    }
    Pixel::Color col = Pixel::HSV((float)h, (float)s, v);
    pixel->set(col, pixelCount);
  }

  bool isOn() override {
    return power ? power->getVal<bool>() : false;
  }

  int brightness() override {
    return level ? level->getVal<int>() : 0;
  }

  int hue() override {
    return hueChar ? (int)hueChar->getVal<float>() : 0;
  }

  int saturation() override {
    return satChar ? (int)satChar->getVal<float>() : 0;
  }

  int colorTemperature() override {
    return ctChar ? (int)ctChar->getVal<uint32_t>() : 0;
  }

  void applyState() override {
    if (!pixel) return;
    int ct = ctChar ? (int)ctChar->getVal<uint32_t>() : 250;
    applyValues(isOn(), brightness(), hue(), saturation(), ct, useWhiteMode);
  }

  bool control(const AppChannelCommand &cmd) override {
    bool applied = false;
    if (cmd.hasOn) {
      if (power && power->getVal<bool>() != cmd.on) power->setVal(cmd.on);
      applied = true;
    }
    if (cmd.hasBrightness) {
      int b = cmd.brightness;
      if (b < 0) b = 0;
      if (b > 100) b = 100;
      if (level && level->getVal<int>() != b) level->setVal(b);
      applied = true;
    }
    if (cmd.hasHue) {
      int h = cmd.hue;
      if (h < 0) h = 0;
      if (h > 360) h = 360;
      if (hueChar && (int)hueChar->getVal<float>() != h) hueChar->setVal((float)h);
      useWhiteMode = false;
      applied = true;
    }
    if (cmd.hasSat) {
      int s = cmd.sat;
      if (s < 0) s = 0;
      if (s > 100) s = 100;
      if (satChar && (int)satChar->getVal<float>() != s) satChar->setVal((float)s);
      useWhiteMode = false;
      applied = true;
    }
    if (cmd.hasColorTemp) {
      if (!ctChar) {
        // RGB-only strips silently ignore CT requests when other fields exist.
        if (!applied) return false;
      } else {
        int ct = cmd.colorTemp;
        if (ct < 140) ct = 140;
        if (ct > 500) ct = 500;
        if ((int)ctChar->getVal<uint32_t>() != ct) ctChar->setVal((uint32_t)ct);
        useWhiteMode = true;
        applied = true;
      }
    }
    if (cmd.command[0]) {
      if (cmd.commandIs("toggle")) {
        if (power) power->setVal(!isOn());
        applied = true;
      } else if (cmd.commandIs("on")) {
        if (power) power->setVal(true);
        applied = true;
      } else if (cmd.commandIs("off")) {
        if (power) power->setVal(false);
        applied = true;
      } else if (!applied) {
        return false;
      }
    }
    if (!applied) return false;
    applyState();
    return true;
  }

  void setChannel(bool on, int bright = -1) override {
    if (power && power->getVal<bool>() != on) power->setVal(on);
    if (bright >= 0 && level) {
      if (bright > 100) bright = 100;
      if (level->getVal<int>() != bright) level->setVal(bright);
    }
    applyState();
  }

  boolean update() override {
    bool on = power->getNewVal<bool>();
    int b = level->getNewVal<int>();
    int h = hueChar ? (int)hueChar->getNewVal<float>() : 0;
    int s = satChar ? (int)satChar->getNewVal<float>() : 0;
    int ct = ctChar ? (int)ctChar->getNewVal<uint32_t>() : 250;

    if (hasBothWC && ctChar) {
      bool colorUpdated = (hueChar && hueChar->updated()) || (satChar && satChar->updated());
      bool ctUpdated = ctChar->updated();
      if (colorUpdated) useWhiteMode = false;
      else if (ctUpdated) useWhiteMode = true;
    }
    if (power && power->updated()) {
      // On changes apply to whichever color mode is currently active.
    }
    applyValues(on, b, h, s, ct, useWhiteMode);
    return true;
  }

  void button(int pin, int pressType) override {
    (void)pin;
    if (buttonMode == 0 && pressType != SpanButton::SINGLE) return;
    setChannel(!isOn(), -1);
  }
};

// Smart fan: Active + optional 0-100% RotationSpeed (PWM) or relay output.
struct AppFanService : public Service::Fan, public AppChannelControl {
  SpanCharacteristic *active = nullptr;
  SpanCharacteristic *speed = nullptr;
  LedPin *ledPin = nullptr;
  bool pwmMode = false;

  AppFanService(uint8_t idx, const ChannelConfig &c) : Service::Fan() {
    initBase(idx, c);
    pwmMode = (c.subType == 0);

    bool persist = (c.powerOnState == 2);
    bool initialOn = (c.powerOnState == 1);

    active = new Characteristic::Active((uint8_t)(initialOn ? 1 : 0), persist);
    if (pwmMode) {
      speed = new Characteristic::RotationSpeed(100.0f, persist);
      speed->setRange(0, 100, 1);
    }
    new Characteristic::ConfiguredName(name);

    if (pwmMode) {
      if (relayPin >= 0) {
        ledPin = new LedPin((uint8_t)relayPin, 0.0f, DEFAULT_PWM_FREQ, activeLow);
      }
    } else if (relayPin >= 0) {
      pinMode((uint8_t)relayPin, OUTPUT);
      applyRelay(initialOn);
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

  void applyRelay(bool on) {
    if (relayPin < 0) return;
    digitalWrite((uint8_t)relayPin,
                 activeLow ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
  }

  void applyOutput(bool on, int spd) {
    if (spd < 0) spd = 0;
    if (spd > 100) spd = 100;
    if (pwmMode) {
      if (ledPin) ledPin->set(on ? (float)spd : 0.0f);
    } else {
      applyRelay(on);
    }
  }

  bool isOn() override {
    return active ? active->getVal<int>() != 0 : false;
  }

  int brightness() override {
    if (pwmMode && speed) return speed->getVal<int>();
    return isOn() ? 100 : 0;
  }

  void applyState() override {
    int spd = (pwmMode && speed) ? speed->getVal<int>() : 100;
    applyOutput(isOn(), spd);
  }

  void setChannel(bool on, int bright = -1) override {
    if (bright >= 0 && speed) {
      if (bright > 100) bright = 100;
      if (speed->getVal<int>() != bright) speed->setVal((float)bright);
    }
    if (active && (active->getVal<int>() != 0) != on) {
      active->setVal((uint8_t)(on ? 1 : 0));
    }
    applyState();
  }

  bool control(const AppChannelCommand &cmd) override {
    if (cmd.hasOn) {
      setChannel(cmd.on, cmd.hasBrightness ? cmd.brightness : -1);
      return true;
    }
    if (cmd.hasBrightness) {
      // Changing speed turns the fan on when speed > 0.
      int b = cmd.brightness;
      if (b < 0) b = 0;
      if (b > 100) b = 100;
      setChannel(cmd.commandIs("off") ? false : true, b);
      return true;
    }
    if (cmd.command[0]) {
      if (cmd.commandIs("toggle")) {
        setChannel(!isOn(), -1);
        return true;
      }
      if (cmd.commandIs("on")) {
        setChannel(true, -1);
        return true;
      }
      if (cmd.commandIs("off")) {
        setChannel(false, -1);
        return true;
      }
      return false;
    }
    return false;
  }

  boolean update() override {
    bool on = active->getNewVal<int>() != 0;
    int spd = speed ? (int)(speed->getNewVal<float>() + 0.5f) : 100;
    applyOutput(on, spd);
    return true;
  }

  void button(int pin, int pressType) override {
    (void)pin;
    if (buttonMode == 0 && pressType != SpanButton::SINGLE) return;
    setChannel(!isOn(), -1);
  }
};

// Motorized curtain / blind with relay interlock and reversal dead-time.
class AppCurtainRelayBackend : public CurtainRelayPort {
 public:
  int openPin = -1;
  int closePin = -1;
  bool activeLow = false;

  void init(int openPin_, int closePin_, bool activeLow_) {
    openPin = openPin_;
    closePin = closePin_;
    activeLow = activeLow_;
  }

  void writeOpenRelay(bool on) override { apply(openPin, on); }
  void writeCloseRelay(bool on) override { apply(closePin, on); }

 private:
  void apply(int pin, bool on) {
    if (pin < 0) return;
    digitalWrite((uint8_t)pin,
                 activeLow ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
  }
};

struct AppCurtainService : public Service::WindowCovering, public AppChannelControl {
  SpanCharacteristic *currentPos = nullptr;
  SpanCharacteristic *targetPos = nullptr;
  SpanCharacteristic *positionState = nullptr;
  AppCurtainRelayBackend relayBackend;
  CurtainLogic logic;

  AppCurtainService(uint8_t idx, const ChannelConfig &c) : Service::WindowCovering() {
    // CRITICAL SAFETY: initialize BOTH relay pins to OFF before anything else.
    int offLevel = c.activeLow ? HIGH : LOW;
    if (c.relayPin >= 0) {
      digitalWrite((uint8_t)c.relayPin, offLevel);
      pinMode((uint8_t)c.relayPin, OUTPUT);
      digitalWrite((uint8_t)c.relayPin, offLevel);
    }
    if (c.auxPin >= 0) {
      digitalWrite((uint8_t)c.auxPin, offLevel);
      pinMode((uint8_t)c.auxPin, OUTPUT);
      digitalWrite((uint8_t)c.auxPin, offLevel);
    }

    initBase(idx, c);
    relayBackend.init(relayPin, auxPin, activeLow);

    currentPos = new Characteristic::CurrentPosition((uint8_t)0, true);
    targetPos = new Characteristic::TargetPosition((uint8_t)0, true);
    positionState = new Characteristic::PositionState((uint8_t)2);
    new Characteristic::ConfiguredName(name);

    if (buttonPin >= 0) {
      if (buttonMode == 1) {
        new SpanToggle((int)buttonPin);
      } else {
        new SpanButton((int)buttonPin);
      }
    }

    int initPos = currentPos->getVal<int>();
    if (initPos < 0) initPos = 0;
    if (initPos > 100) initPos = 100;
    // Never resume motion unexpectedly after reboot: both positions start
    // from the remembered CurrentPosition and remain stopped.
    if (targetPos->getVal<int>() != initPos) {
      targetPos->setVal((uint8_t)initPos);
    }
    logic.begin(&relayBackend, travelSec, initPos);
    if (currentPos->getVal<int>() != initPos) currentPos->setVal((uint8_t)initPos);
    if (positionState->getVal<int>() != 2) positionState->setVal((uint8_t)2);
  }

  void setMotorRelays(int dir) { logic.setMotorRelays(dir); }

  void syncCharacteristics() {
    int pos = logic.currentPosition();
    if (currentPos && currentPos->getVal<int>() != pos) {
      currentPos->setVal((uint8_t)pos);
    }
    int tgt = logic.targetPosition();
    if (targetPos && targetPos->getVal<int>() != tgt) {
      targetPos->setVal((uint8_t)tgt);
    }
    uint8_t ps = logic.positionState();
    if (positionState && positionState->getVal<int>() != (int)ps) {
      positionState->setVal((uint8_t)ps);
    }
  }

  void syncLiveCharacteristics() {
    int pos = logic.currentPosition();
    if (currentPos && currentPos->getVal<int>() != pos) {
      currentPos->setVal((uint8_t)pos);
    }
    uint8_t ps = logic.positionState();
    if (positionState && positionState->getVal<int>() != (int)ps) {
      positionState->setVal((uint8_t)ps);
    }
  }

  bool isOn() override {
    return logic.targetPosition() > 0;
  }

  int brightness() override {
    return logic.currentPosition();
  }

  int position() override {
    return logic.currentPosition();
  }

  int targetPosition() override {
    return logic.targetPosition();
  }

  int moveState() override {
    return (int)logic.positionState();
  }

  void applyState() override {
    logic.poll((uint32_t)millis());
    syncCharacteristics();
  }

  void poll() override {
    logic.poll((uint32_t)millis());
    syncCharacteristics();
  }

  bool control(const AppChannelCommand &cmd) override {
    uint32_t now = (uint32_t)millis();
    bool ok = false;
    if (cmd.command[0]) {
      if (cmd.commandIs("open")) {
        logic.setTargetPosition(100, now);
        ok = true;
      } else if (cmd.commandIs("close")) {
        logic.setTargetPosition(0, now);
        ok = true;
      } else if (cmd.commandIs("stop")) {
        logic.stop(now);
        ok = true;
      } else if (cmd.commandIs("toggle")) {
        logic.wallButton(now);
        ok = true;
      } else {
        return false;
      }
    } else if (cmd.hasTargetPos) {
      int p = cmd.targetPos;
      if (p < 0) p = 0;
      if (p > 100) p = 100;
      logic.setTargetPosition(p, now);
      ok = true;
    } else if (cmd.hasBrightness) {
      int p = cmd.brightness;
      if (p < 0) p = 0;
      if (p > 100) p = 100;
      logic.setTargetPosition(p, now);
      ok = true;
    } else if (cmd.hasOn) {
      logic.setTargetPosition(cmd.on ? 100 : 0, now);
      ok = true;
    }
    if (!ok) return false;
    syncCharacteristics();
    return true;
  }

  void setChannel(bool on, int bright = -1) override {
    uint32_t now = (uint32_t)millis();
    if (bright >= 0) {
      int p = bright;
      if (p > 100) p = 100;
      logic.setTargetPosition(p, now);
    } else {
      logic.setTargetPosition(on ? 100 : 0, now);
    }
    syncCharacteristics();
  }

  boolean update() override {
    int target = targetPos ? targetPos->getNewVal<int>() : 0;
    if (target < 0) target = 0;
    if (target > 100) target = 100;
    logic.setTargetPosition(target, (uint32_t)millis());
    syncLiveCharacteristics();
    return true;
  }

  void button(int pin, int pressType) override {
    (void)pin;
    if (buttonMode == 0 && pressType != SpanButton::SINGLE) return;
    logic.wallButton((uint32_t)millis());
    syncCharacteristics();
  }
};

// Garage door / gate opener: non-blocking trigger pulse, optional closed reed.
struct AppGarageService : public Service::GarageDoorOpener, public AppChannelControl {
  SpanCharacteristic *current = nullptr;
  SpanCharacteristic *target = nullptr;
  SpanCharacteristic *obstruction = nullptr;

  bool pulseActive = false;
  uint32_t pulseStartMs = 0;
  uint32_t pulseDurMs = 500;
  bool hasReed = false;
  bool lastReedClosed = true;
  bool reedStableClosed = true;
  uint32_t reedChangeMs = 0;
  uint32_t motionStartMs = 0;
  int motionDir = 0;

  AppGarageService(uint8_t idx, const ChannelConfig &c) : Service::GarageDoorOpener() {
    initBase(idx, c);
    pulseDurMs = (uint32_t)c.pulseMs;
    hasReed = (auxPin >= 0);

    if (relayPin >= 0) {
      pinMode((uint8_t)relayPin, OUTPUT);
      relayWrite(false);
    }
    if (hasReed) {
      if (GPIO_IS_VALID_OUTPUT_GPIO(auxPin)) pinMode((uint8_t)auxPin, INPUT_PULLUP);
      else pinMode((uint8_t)auxPin, INPUT);
    }

    current = new Characteristic::CurrentDoorState((uint8_t)1);
    target = new Characteristic::TargetDoorState((uint8_t)1);
    obstruction = new Characteristic::ObstructionDetected(false);
    new Characteristic::ConfiguredName(name);

    if (buttonPin >= 0) {
      if (buttonMode == 1) {
        new SpanToggle((int)buttonPin);
      } else {
        new SpanButton((int)buttonPin);
      }
    }

    if (hasReed) {
      bool closed = (digitalRead((uint8_t)auxPin) == LOW);
      lastReedClosed = closed;
      reedStableClosed = closed;
      reedChangeMs = (uint32_t)millis();
      int state = closed ? 1 : 0;
      if (current->getVal<int>() != state) current->setVal((uint8_t)state);
      if (target->getVal<int>() != state) target->setVal((uint8_t)state);
    }
  }

  void relayWrite(bool on) {
    if (relayPin < 0) return;
    digitalWrite((uint8_t)relayPin,
                 activeLow ? (on ? LOW : HIGH) : (on ? HIGH : LOW));
  }

  void triggerPulse(uint32_t now) {
    if (pulseActive) return;
    relayWrite(true);
    pulseActive = true;
    pulseStartMs = now;
  }

  bool isOn() override {
    int s = doorState();
    return (s == 0 || s == 2);
  }

  int brightness() override {
    return isOn() ? 100 : 0;
  }

  int doorState() override {
    return current ? current->getVal<int>() : 1;
  }

  void setCurrentState(int state) {
    if (current && current->getVal<int>() != state) current->setVal((uint8_t)state);
  }

  void setTargetState(int state) {
    if (target && target->getVal<int>() != state) target->setVal((uint8_t)state);
  }

  bool requestDoor(int wantedTarget, uint32_t now, bool fromUpdate) {
    // wantedTarget: 0 = OPEN (CurrentDoorState 0), 1 = CLOSED (CurrentDoorState 1)
    int cur = current ? current->getVal<int>() : 1;
    int wantedCur = wantedTarget == 0 ? 0 : 1;

    if (cur == wantedCur && motionDir == 0) {
      if (!fromUpdate) setTargetState(wantedCur);
      return true;
    }
    if (wantedCur == 0 && cur == 2) {
      if (!fromUpdate) setTargetState(0);
      return true;
    }
    if (wantedCur == 1 && cur == 3) {
      if (!fromUpdate) setTargetState(1);
      return true;
    }

    if (!fromUpdate) setTargetState(wantedCur);
    if (obstruction && obstruction->getVal<bool>()) obstruction->setVal(false);

    if (wantedCur == 0) {
      setCurrentState(2);  // OPENING
      motionDir = 1;
    } else {
      setCurrentState(3);  // CLOSING
      motionDir = -1;
    }
    motionStartMs = now;
    triggerPulse(now);
    return true;
  }

  void applyState() override {
    poll();
  }

  void poll() override {
    uint32_t now = (uint32_t)millis();

    if (pulseActive && (uint32_t)(now - pulseStartMs) >= pulseDurMs) {
      relayWrite(false);
      pulseActive = false;
    }

    if (hasReed) {
      bool rawClosed = (digitalRead((uint8_t)auxPin) == LOW);
      if (rawClosed != lastReedClosed) {
        lastReedClosed = rawClosed;
        reedChangeMs = now;
      }
      if ((uint32_t)(now - reedChangeMs) >= 50UL && rawClosed != reedStableClosed) {
        reedStableClosed = rawClosed;
        int cur = current ? current->getVal<int>() : 1;
        if (reedStableClosed) {
          // Physically closed: synchronize both Current and Target.
          if (cur != 1) setCurrentState(1);
          if (target && target->getVal<int>() != 1) setTargetState(1);
          motionDir = 0;
          if (obstruction && obstruction->getVal<bool>()) obstruction->setVal(false);
        } else {
          // Door left the closed position (including an RF remote opening).
          if (cur == 1) {
            setCurrentState(2);  // OPENING
            if (target && target->getVal<int>() != 0) setTargetState(0);
            motionDir = 1;
            motionStartMs = now;
          } else if (cur == 0) {
            if (target && target->getVal<int>() != 0) setTargetState(0);
          }
        }
      }
    }

    if (motionDir != 0) {
      uint32_t travelMs = (uint32_t)(travelSec ? travelSec : 15) * 1000UL;
      if ((uint32_t)(now - motionStartMs) >= travelMs) {
        int cur = current ? current->getVal<int>() : 1;
        if (motionDir > 0 && cur == 2) {
          setCurrentState(0);  // OPEN
          if (target && target->getVal<int>() != 0) setTargetState(0);
          motionDir = 0;
        } else if (motionDir < 0 && cur == 3) {
          if (hasReed && !reedStableClosed) {
            setCurrentState(4);  // STOPPED (reed never confirmed closed)
          } else {
            setCurrentState(1);  // CLOSED
            if (target && target->getVal<int>() != 1) setTargetState(1);
          }
          motionDir = 0;
        }
      }
    }
  }

  bool control(const AppChannelCommand &cmd) override {
    uint32_t now = (uint32_t)millis();
    if (cmd.command[0]) {
      if (cmd.commandIs("open")) return requestDoor(0, now, false);
      if (cmd.commandIs("close")) return requestDoor(1, now, false);
      if (cmd.commandIs("toggle")) {
        int s = doorState();
        return requestDoor((s == 1 || s == 3) ? 0 : 1, now, false);
      }
      if (cmd.commandIs("stop")) {
        motionDir = 0;
        if (target) {
          int sync = (doorState() == 0) ? 0 : 1;
          setTargetState(sync);
        }
        setCurrentState(4);
        return true;
      }
      return false;
    }
    if (cmd.hasOn) {
      return requestDoor(cmd.on ? 0 : 1, now, false);
    }
    return false;
  }

  void setChannel(bool on, int bright = -1) override {
    (void)bright;
    requestDoor(on ? 0 : 1, (uint32_t)millis(), false);
  }

  boolean update() override {
    int wanted = target ? target->getNewVal<int>() : 1;
    wanted = (wanted == 0) ? 0 : 1;
    return requestDoor(wanted, (uint32_t)millis(), true);
  }

  void button(int pin, int pressType) override {
    (void)pin;
    if (buttonMode == 0 && pressType != SpanButton::SINGLE) return;
    int s = doorState();
    requestDoor((s == 1 || s == 3) ? 0 : 1, (uint32_t)millis(), false);
  }
};

// Magnetic contact / door-window sensor.
struct AppContactService : public Service::ContactSensor, public AppChannelControl {
  SpanCharacteristic *state = nullptr;
  int lastRaw = -1;
  uint32_t rawSince = 0;
  int reported = 0;

  AppContactService(uint8_t idx, const ChannelConfig &c) : Service::ContactSensor() {
    initBase(idx, c);
    if (relayPin >= 0) {
      if (GPIO_IS_VALID_OUTPUT_GPIO(relayPin)) pinMode((uint8_t)relayPin, INPUT_PULLUP);
      else pinMode((uint8_t)relayPin, INPUT);
    }
    state = new Characteristic::ContactSensorState((uint8_t)0);
    new Characteristic::ConfiguredName(name);
    reported = state->getVal<int>();
    rawSince = (uint32_t)millis();
  }

  bool readClosed() const {
    if (relayPin < 0) return false;
    int level = digitalRead((uint8_t)relayPin);
    return activeLow ? (level == LOW) : (level == HIGH);
  }

  bool sensorDetected() override {
    return state ? state->getVal<int>() == 0 : false;
  }

  bool sensorValid() override { return true; }
  bool sensorOk() override { return true; }

  bool control(const AppChannelCommand &cmd) override {
    (void)cmd;
    return false;  // read-only sensor
  }

  void poll() override {
    if (relayPin < 0) return;
    uint32_t now = (uint32_t)millis();
    int want = readClosed() ? 0 : 1;  // 0=DETECTED (closed), 1=NOT_DETECTED (open)
    if (want != lastRaw) {
      lastRaw = want;
      rawSince = now;
    }
    if ((uint32_t)(now - rawSince) >= 40UL && reported != want) {
      reported = want;
      if (state && state->getVal<int>() != want) state->setVal((uint8_t)want);
    }
  }
};

// Motion / presence sensor.
struct AppMotionService : public Service::MotionSensor, public AppChannelControl {
  SpanCharacteristic *motion = nullptr;
  int lastRaw = -1;
  uint32_t rawSince = 0;
  int reported = 0;

  AppMotionService(uint8_t idx, const ChannelConfig &c) : Service::MotionSensor() {
    initBase(idx, c);
    if (relayPin >= 0) pinMode((uint8_t)relayPin, INPUT);
    motion = new Characteristic::MotionDetected(false);
    new Characteristic::ConfiguredName(name);
    reported = motion->getVal<bool>() ? 1 : 0;
    rawSince = (uint32_t)millis();
  }

  bool readMotion() const {
    if (relayPin < 0) return false;
    int level = digitalRead((uint8_t)relayPin);
    return activeLow ? (level == LOW) : (level == HIGH);
  }

  bool sensorDetected() override {
    return motion ? motion->getVal<bool>() : false;
  }

  bool sensorValid() override { return true; }
  bool sensorOk() override { return true; }

  bool control(const AppChannelCommand &cmd) override {
    (void)cmd;
    return false;  // read-only sensor
  }

  void poll() override {
    if (relayPin < 0) return;
    uint32_t now = (uint32_t)millis();
    int want = readMotion() ? 1 : 0;
    if (want != lastRaw) {
      lastRaw = want;
      rawSince = now;
    }
    if ((uint32_t)(now - rawSince) >= 40UL && reported != want) {
      reported = want;
      if (motion) motion->setVal(want != 0);
    }
  }
};

// Temperature + optional humidity sensor (DHT22/DHT11/DS18B20/SHT3x/AHT20).
struct AppEnvSensorService : public Service::TemperatureSensor, public AppChannelControl {
  SpanCharacteristic *tempChar = nullptr;
  SpanCharacteristic *tempActive = nullptr;
  SpanCharacteristic *humChar = nullptr;
  SpanCharacteristic *humActive = nullptr;

  DhtReader *dht = nullptr;
  Ds18b20Reader *ds = nullptr;
  I2cEnvReader *i2c = nullptr;

  bool humidityCapable = false;
  bool firstReported = false;
  float lastT = 0.0f;
  float lastH = 0.0f;
  float latestT = 0.0f;
  float latestH = 0.0f;
  bool latestValid = false;
  bool latestOk = true;
  bool activeInitialized = false;
  bool lastActiveOk = true;

  AppEnvSensorService(uint8_t idx, const ChannelConfig &c, int sdaPin, int sclPin)
      : Service::TemperatureSensor() {
    initBase(idx, c);
    humidityCapable = (c.subType != 2);

    // CRITICAL: expand the default HAP range (0..100) before any read.
    tempChar = new Characteristic::CurrentTemperature(25.0);
    tempChar->setRange(-40, 100);
    tempActive = new Characteristic::StatusActive(true);
    new Characteristic::ConfiguredName(name);

    if (humidityCapable) {
      new Service::HumiditySensor();  // same SpanAccessory
      humChar = new Characteristic::CurrentRelativeHumidity(50.0);
      humActive = new Characteristic::StatusActive(true);
    }

    if (c.subType == 0 || c.subType == 1) {
      dht = new DhtReader();
      dht->begin(c.relayPin, c.subType == 1);
    } else if (c.subType == 2) {
      ds = new Ds18b20Reader();
      ds->begin(c.relayPin);
      ds->setSampleInterval(10000UL);
    } else if (c.subType == 3) {
      i2c = new I2cEnvReader();
      i2c->begin(sdaPin, sclPin, I2cEnvReader::Type::SHT3x);
      i2c->setSampleInterval(10000UL);
    } else if (c.subType == 4) {
      i2c = new I2cEnvReader();
      i2c->begin(sdaPin, sclPin, I2cEnvReader::Type::AHT20);
      i2c->setSampleInterval(10000UL);
    }
  }

  float temperatureC() override { return latestT; }
  float humidity() override { return humidityCapable ? latestH : 0.0f; }
  bool hasHumidity() override { return humidityCapable; }
  bool sensorValid() override { return latestValid; }
  bool sensorOk() override { return latestOk; }
  bool isOn() override { return latestOk; }

  bool control(const AppChannelCommand &cmd) override {
    (void)cmd;
    return false;  // read-only sensor
  }

  void poll() override {
    float t = 0.0f;
    float h = 0.0f;
    bool valid = false;
    bool lastReadOk = false;
    uint8_t errorCount = 0;

    if (dht) {
      dht->poll();
      t = dht->temperatureC;
      h = dht->humidity;
      valid = dht->valid;
      lastReadOk = dht->lastReadOk;
      errorCount = dht->errorCount;
    } else if (ds) {
      ds->poll();
      t = ds->temperatureC;
      valid = ds->valid;
      lastReadOk = ds->lastReadOk;
      errorCount = ds->errorCount;
    } else if (i2c) {
      i2c->poll();
      t = i2c->temperatureC;
      h = i2c->humidity;
      valid = i2c->valid;
      lastReadOk = i2c->lastReadOk;
      errorCount = i2c->errorCount;
    }

    latestValid = valid;
    bool ok = lastReadOk || errorCount < 5;
    latestOk = ok;

    if (valid) {
      if (!firstReported) {
        firstReported = true;
        lastT = t;
        if (humidityCapable) lastH = h;
        latestT = t;
        latestH = humidityCapable ? h : 0.0f;
        if (tempChar) tempChar->setVal(t);
        if (humChar && humidityCapable) humChar->setVal(h);
      } else {
        if (fabsf(t - lastT) >= 0.1f) {
          lastT = t;
          if (tempChar) tempChar->setVal(t);
        }
        if (humidityCapable && fabsf(h - lastH) >= 0.5f) {
          lastH = h;
          if (humChar) humChar->setVal(h);
        }
        latestT = lastT;
        latestH = humidityCapable ? lastH : 0.0f;
      }
    }

    if (!activeInitialized || ok != lastActiveOk) {
      activeInitialized = true;
      lastActiveOk = ok;
      if (tempActive && tempActive->getVal<bool>() != ok) tempActive->setVal(ok);
      if (humActive && humActive->getVal<bool>() != ok) humActive->setVal(ok);
    }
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
    case 3:
    case 4:  return Category::Lighting;
    case 5:  return Category::Fans;
    case 6:  return Category::WindowCoverings;
    case 7:  return Category::GarageDoorOpeners;
    case 8:
    case 9:
    case 10: return Category::Sensors;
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
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 1: {
        AppOutletService *svc = new AppOutletService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 2: {
        AppLightService *svc = new AppLightService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 3: {
        AppDimmerService *svc = new AppDimmerService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 4: {
        AppPixelService *svc = new AppPixelService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 5: {
        AppFanService *svc = new AppFanService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 6: {
        AppCurtainService *svc = new AppCurtainService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 7: {
        AppGarageService *svc = new AppGarageService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 8: {
        AppContactService *svc = new AppContactService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 9: {
        AppMotionService *svc = new AppMotionService((uint8_t)i, ch);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      case 10: {
        AppEnvSensorService *svc =
            new AppEnvSensorService((uint8_t)i, ch, cfg.i2cSdaPin, cfg.i2cSclPin);
        ctrl = static_cast<AppChannelControl *>(svc);
        break;
      }
      default: {
        AppSwitchService *svc = new AppSwitchService((uint8_t)i, ch);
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

inline void pollAllChannels() {
  for (int i = 0; i < DK_APP_MAX_CHANNELS; i++) {
    if (appChannelServices[i]) appChannelServices[i]->poll();
  }
}
