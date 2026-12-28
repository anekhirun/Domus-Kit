// Minimal Arduino host stub for testing DomusKit core utility classes (HS_Alarm).
#pragma once

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <cstddef>

typedef bool boolean;
typedef uint8_t byte;

class String;

uint32_t millis(void);

int digitalRead(int pin);

struct HostSerialStub {
  int printf(const char *, ...) { return 0; }
};
inline HostSerialStub Serial;
