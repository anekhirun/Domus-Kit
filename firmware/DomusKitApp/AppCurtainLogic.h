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

// DomusKitApp - pure, host-testable curtain/blind state machine.
// Safety rules:
//  * Open and Close relays are NEVER energized at the same time.
//  * When reversing direction, both relays are turned OFF for 350 ms
//    (STATE_DEADTIME) before the opposite relay is energized.
//  * End-stops (0% / 100%) keep the motor driven for an extra 500 ms so the
//    physical limit switches fully seat before the relay turns off.

#pragma once

#include <stdint.h>
#include <math.h>

class CurtainRelayPort {
 public:
  virtual ~CurtainRelayPort() {}
  virtual void writeOpenRelay(bool on) = 0;
  virtual void writeCloseRelay(bool on) = 0;
};

class CurtainLogic {
 public:
  static constexpr uint32_t DEADTIME_MS = 350;
  static constexpr uint32_t SETTLE_MS = 500;

  enum State : uint8_t {
    STATE_IDLE = 0,
    STATE_MOVING = 1,
    STATE_SETTLING = 2,
    STATE_DEADTIME = 3
  };

  // Values match HAP Characteristic::PositionState.
  enum PositionState : uint8_t {
    GOING_TO_MINIMUM = 0,
    GOING_TO_MAXIMUM = 1,
    STOPPED = 2
  };

  void begin(CurtainRelayPort *newPort, uint16_t travelSec, int initialPosition = 0) {
    port = newPort;
    travelMs = (uint32_t)(travelSec ? travelSec : 15) * 1000UL;
    position = clampPosition(initialPosition);
    target = position;
    posState = STOPPED;
    phase = STATE_IDLE;
    activeDir = 0;
    lastMotorDir = 0;
    pendingDir = 0;
    pendingTarget = position;
    moveStartMs = 0;
    moveStartPos = (float)position;
    moveTarget = position;
    deadUntilMs = 0;
    settleUntilMs = 0;
    settleTarget = position;
    lastStopMs = 0;
    nextButtonDir = 1;
    relayOpenOn = false;
    relayCloseOn = false;
    if (port) {
      port->writeOpenRelay(false);
      port->writeCloseRelay(false);
    }
  }

  // Single low-level motor helper. dir: 0 = both OFF, +1 = Open ON/Close OFF,
  // -1 = Open OFF/Close ON. The opposite relay is always de-energized first.
  void setMotorRelays(int dir) {
    if (!port) return;
    if (dir > 0) {
      if (relayCloseOn) {
        port->writeCloseRelay(false);
        relayCloseOn = false;
      }
      if (!relayOpenOn) {
        port->writeOpenRelay(true);
        relayOpenOn = true;
      }
      lastMotorDir = 1;
    } else if (dir < 0) {
      if (relayOpenOn) {
        port->writeOpenRelay(false);
        relayOpenOn = false;
      }
      if (!relayCloseOn) {
        port->writeCloseRelay(true);
        relayCloseOn = true;
      }
      lastMotorDir = -1;
    } else {
      if (relayOpenOn) {
        port->writeOpenRelay(false);
        relayOpenOn = false;
      }
      if (relayCloseOn) {
        port->writeCloseRelay(false);
        relayCloseOn = false;
      }
    }
  }

  void poll(uint32_t now) {
    if (phase == STATE_DEADTIME) {
      if (timeReached(now, deadUntilMs)) {
        int dir = pendingDir;
        int tgt = pendingTarget;
        phase = STATE_IDLE;
        pendingDir = 0;
        activeDir = 0;
        if (dir == 0 || tgt == position) {
          stopAtCurrent(now);
        } else {
          startMove(dir, tgt, now);
        }
      }
      return;
    }

    if (phase == STATE_SETTLING) {
      if (timeReached(now, settleUntilMs)) {
        position = clampPosition(settleTarget);
        target = position;
        posState = STOPPED;
        phase = STATE_IDLE;
        int finishedDir = activeDir;
        activeDir = 0;
        setMotorRelays(0);
        lastStopMs = now;
        if (finishedDir > 0) nextButtonDir = -1;
        else if (finishedDir < 0) nextButtonDir = 1;
      }
      return;
    }

    if (phase == STATE_MOVING) {
      uint32_t elapsed = now - moveStartMs;
      float elapsedMs = (float)elapsed;
      float fullTravelMs = (float)travelMs;
      float dist = fabsf((float)moveTarget - moveStartPos);
      float timeToTarget = fullTravelMs * (dist / 100.0f);

      if (elapsedMs >= timeToTarget) {
        position = clampPosition(moveTarget);
        if (moveTarget == 0 || moveTarget == 100) {
          // Hold the motor against the physical end-stop for a short margin.
          phase = STATE_SETTLING;
          settleTarget = moveTarget;
          settleUntilMs = now + SETTLE_MS;
        } else {
          finalizeStop(now);
        }
        return;
      }

      float p = moveStartPos + ((float)activeDir) * ((elapsedMs / fullTravelMs) * 100.0f);
      position = clampPosition((int)lroundf(p));
    }
  }

  void setTargetPosition(int newTarget, uint32_t now) {
    poll(now);
    newTarget = clampPosition(newTarget);

    if (newTarget == position) {
      stopAtCurrent(now);
      return;
    }

    int dir = (newTarget > position) ? 1 : -1;
    target = newTarget;
    posState = (dir > 0) ? GOING_TO_MAXIMUM : GOING_TO_MINIMUM;

    if (phase == STATE_MOVING && activeDir == dir) {
      moveTarget = newTarget;
      return;
    }

    if (phase == STATE_MOVING && activeDir != dir) {
      setMotorRelays(0);
      activeDir = 0;
      phase = STATE_DEADTIME;
      pendingDir = (int8_t)dir;
      pendingTarget = newTarget;
      deadUntilMs = now + DEADTIME_MS;
      lastStopMs = now;
      return;
    }

    if (phase == STATE_DEADTIME) {
      pendingDir = (int8_t)dir;
      pendingTarget = newTarget;
      return;
    }

    if (phase == STATE_SETTLING) {
      // Abort the settle hold and reevaluate from the current end position.
      setMotorRelays(0);
      int finishedDir = activeDir;
      activeDir = 0;
      phase = STATE_IDLE;
      lastStopMs = now;
      if (finishedDir != 0 && finishedDir != dir) {
        phase = STATE_DEADTIME;
        pendingDir = (int8_t)dir;
        pendingTarget = newTarget;
        deadUntilMs = now + DEADTIME_MS;
        return;
      }
    }

    // Starting from rest: enforce the reversal dead-time if the previous
    // energized direction was opposite and less than 350 ms ago.
    if (lastMotorDir == -dir) {
      uint32_t elapsedSinceStop = now - lastStopMs;
      if (elapsedSinceStop < DEADTIME_MS) {
        setMotorRelays(0);
        phase = STATE_DEADTIME;
        activeDir = 0;
        pendingDir = (int8_t)dir;
        pendingTarget = newTarget;
        deadUntilMs = lastStopMs + DEADTIME_MS;
        return;
      }
    }

    startMove(dir, newTarget, now);
  }

  void stop(uint32_t now) {
    poll(now);
    int prevDir = (phase == STATE_MOVING || phase == STATE_SETTLING) ? activeDir : pendingDir;
    stopAtCurrent(now);
    if (prevDir > 0) nextButtonDir = -1;
    else if (prevDir < 0) nextButtonDir = 1;
  }

  // Wall button: while moving -> Stop; while stopped -> Open(100) / Close(0)
  // alternating through the stop states.
  void wallButton(uint32_t now) {
    poll(now);
    if (phase != STATE_IDLE) {
      stop(now);
      return;
    }
    int dir = nextButtonDir;
    if (position >= 100) dir = -1;
    else if (position <= 0) dir = 1;
    setTargetPosition(dir > 0 ? 100 : 0, now);
  }

  int currentPosition() const { return position; }
  int targetPosition() const { return target; }
  uint8_t positionState() const { return posState; }
  State state() const { return phase; }
  int activeDirection() const { return activeDir; }
  bool openRelayOn() const { return relayOpenOn; }
  bool closeRelayOn() const { return relayCloseOn; }
  uint32_t travelDurationMs() const { return travelMs; }

 private:
  CurtainRelayPort *port = nullptr;
  uint32_t travelMs = 15000;
  int position = 0;
  int target = 0;
  uint8_t posState = STOPPED;
  State phase = STATE_IDLE;
  int activeDir = 0;
  int lastMotorDir = 0;
  int8_t pendingDir = 0;
  int pendingTarget = 0;
  bool relayOpenOn = false;
  bool relayCloseOn = false;
  uint32_t moveStartMs = 0;
  float moveStartPos = 0.0f;
  int moveTarget = 0;
  uint32_t deadUntilMs = 0;
  uint32_t settleUntilMs = 0;
  int settleTarget = 0;
  uint32_t lastStopMs = 0;
  int8_t nextButtonDir = 1;

  static int clampPosition(int p) {
    if (p < 0) return 0;
    if (p > 100) return 100;
    return p;
  }

  static bool timeReached(uint32_t now, uint32_t deadline) {
    return (int32_t)(now - deadline) >= 0;
  }

  void startMove(int dir, int newTarget, uint32_t now) {
    moveStartMs = now;
    moveStartPos = (float)position;
    moveTarget = newTarget;
    target = newTarget;
    activeDir = dir;
    phase = STATE_MOVING;
    posState = (dir > 0) ? GOING_TO_MAXIMUM : GOING_TO_MINIMUM;
    setMotorRelays(dir);
  }

  void finalizeStop(uint32_t now) {
    target = position;
    posState = STOPPED;
    phase = STATE_IDLE;
    int finishedDir = activeDir;
    activeDir = 0;
    setMotorRelays(0);
    lastStopMs = now;
    if (finishedDir > 0) nextButtonDir = -1;
    else if (finishedDir < 0) nextButtonDir = 1;
  }

  void stopAtCurrent(uint32_t now) {
    target = position;
    posState = STOPPED;
    phase = STATE_IDLE;
    activeDir = 0;
    pendingDir = 0;
    setMotorRelays(0);
    lastStopMs = now;
  }
};
