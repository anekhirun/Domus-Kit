#pragma once
// Backward-compatibility shim for legacy HomeSpan sketches.
// New sketches should #include "DomusKit.h" and use `domusKit`.
#include "DomusKit.h"

#ifndef homeSpan
#define homeSpan domusKit
#endif
#ifndef homeSpanPAUSE
#define homeSpanPAUSE domusKitPAUSE
#endif
#ifndef homeSpanRESUME
#define homeSpanRESUME domusKitRESUME
#endif
#ifndef HOMESPAN_MAGIC_COOKIE
#define HOMESPAN_MAGIC_COOKIE DOMUSKIT_MAGIC_COOKIE
#endif
