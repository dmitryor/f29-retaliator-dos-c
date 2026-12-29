// retal.h: The project header: what every module may assume. A compile-time
// assertion, the angle type, and two build-variant switches.
#ifndef RETAL_H
#define RETAL_H

#include <stdint.h>

// Compile-time assertion. Open Watcom's 16-bit C dialect predates
// _Static_assert, so a false condition declares an array of negative size and
// stops the build; `name` becomes a typedef and must be unique in its scope.
#define STATIC_ASSERT(condition, name) typedef char name[(condition) ? 1 : -1]

// An angle on the game's circle of 0x800 units: 0x100 is 45 degrees and
// 0x400 half a turn. Mask with kAngleMask after arithmetic to stay on the
// circle. An angle is also a byte offset into the trigonometry tables, whose
// samples are 16-bit words, so lookups normally use even angles (m_math.h).
typedef uint16_t Angle;

enum {
  kAngleQuarterTurn = 0x0200,
  kAngleHalfTurn = 0x0400,
  kAngleMask = 0x07ff,     // brings an angle back onto the circle
  kAngleEvenMask = 0x07fe  // the same, and makes it even
};

// A time in game ticks. The clock counts 100 of them a second. For part of a
// second write the ticks themselves.
#define SECONDS(seconds) ((seconds) * 100)

// Storage class for a definition that only its own module uses in the game
// but a test calls directly: `static` in the shipping image, external in the
// test builds. A global marked this way declares its `extern` in the header
// under the same RETAL_TEST_DYNAMIC_SEGMENTS condition.
#if defined(RETAL_TEST_DYNAMIC_SEGMENTS)
#define RETAL_TEST_VISIBLE
#else
#define RETAL_TEST_VISIBLE static
#endif

// RETAL_COUNT(counter) increments a diagnostic frame counter (Entities
// examined, in view, out of view and drawn; ground dots drawn). The tests
// and the medium-model profile image read these counters. The small-model
// images build with RETAL_FRAME_COUNTERS=0: the fields remain, so layouts do
// not change, but nothing counts.
#ifndef RETAL_FRAME_COUNTERS
#define RETAL_FRAME_COUNTERS 1
#endif
#if RETAL_FRAME_COUNTERS
#define RETAL_COUNT(counter) (++(counter))
#else
#define RETAL_COUNT(counter) ((void)0)
#endif

#endif  // RETAL_H
