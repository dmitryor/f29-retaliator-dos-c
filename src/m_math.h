// m_math.h: Integer and fixed-point arithmetic, trigonometry, the random
// stream and the CRC. Pure functions of their arguments, except Random, which
// advances the one shared generator.
//
// The game computes in 16-bit two's-complement words that wrap, widening to
// 32 bits only across a multiply or divide. The helpers here name those
// operations so that C code states each width, wrap and rounding explicitly
// instead of relying on integer promotion.
//
// Many helpers are macros or one-instruction `#pragma aux` bodies rather than
// inline functions. Each such choice was measured: the size-optimizing
// compiler either leaves a call or compiles the plain C form worse, and the
// note beside the helper records the cost. A helper named ...Inline is the
// expanded form of a function of the same name, for a hot loop.
#ifndef RETAL_M_MATH_H
#define RETAL_M_MATH_H

#include <stdint.h>

#include "retal.h"
#include "m_value.h"

// Wrapping and saturating 16-bit arithmetic.

// AddI16, SubI16, HiU8 and NegI16 are macros: as __inline functions the four
// measured +246 bytes and +1.4k cycles a runway frame, the compiler handling
// inlined arguments worse than casts folded into each expression.

// Sum modulo 2^16, as a signed word.
#define AddI16(left, right) ((int16_t)((uint16_t)(left) + (uint16_t)(right)))

// Difference modulo 2^16, as a signed word.
#define SubI16(left, right) ((int16_t)((uint16_t)(left) - (uint16_t)(right)))

// Two's-complement negation. NegI16(INT16_MIN) is INT16_MIN.
#define NegI16(value) ((int16_t)(0u - (uint16_t)(value)))

// Magnitude as an unsigned word. AbsI16(INT16_MIN) is 0x8000.
static __inline uint16_t AbsI16(int16_t value) {
  return value < 0 ? (uint16_t)NegI16(value) : (uint16_t)value;
}

// Moves `current` toward `target` by `step` without passing it. The step is
// applied with a wrapping add or subtract before the comparison, so a step
// that carries `current` across the signed range is not caught by the clamp.
static __inline int16_t MoveTowardI16(int16_t current, int16_t target,
                                      uint16_t step) {
  int16_t candidate;

  if (current <= target) {
    candidate = AddI16(current, (int16_t)step);
    if (candidate > target) {
      candidate = target;
    }
  } else {
    candidate = SubI16(current, (int16_t)step);
    if (candidate < target) {
      candidate = target;
    }
  }
  return candidate;
}

// center - extent, or INT16_MIN when the signed subtraction overflows.
static int16_t SatSubI16(int16_t center, uint16_t extent);
#pragma aux SatSubI16 = \
    "sub ax, bx" \
    "jno intops_sat_sub" \
    "mov ax, 8000h" \
    "intops_sat_sub:" \
    __parm [ax] [bx] \
    __value [ax] \
    __modify [ax]

// center + extent, or INT16_MAX when the signed addition overflows.
static int16_t SatAddI16(int16_t center, uint16_t extent);
#pragma aux SatAddI16 = \
    "add ax, bx" \
    "jno intops_sat_add" \
    "mov ax, 7fffh" \
    "intops_sat_add:" \
    __parm [ax] [bx] \
    __value [ax] \
    __modify [ax]

// Bytes and words of a wider value.

// High byte of a 16-bit value.
#define HiU8(value) ((uint8_t)((uint16_t)(value) >> 8))

// Adds `delta` to the high byte, wrapping within it; the low byte is
// unchanged.
static __inline uint16_t AddHiU8(uint16_t value, uint8_t delta) {
  return (value & 0x00ff) | ((uint16_t)(HiU8(value) + delta) << 8);
}

// HiU16 is the high word of a 32-bit pattern; JoinU32 builds the pattern
// from its high and low words. Macros: as __inline functions they measured
// +20 bytes and +1.8k cycles a runway frame.
#define HiU16(bits) ((uint16_t)((uint32_t)(bits) >> 16))
#define JoinU32(hi, lo) (((uint32_t)(uint16_t)(hi) << 16) | (uint16_t)(lo))

// High word of a signed 32-bit value.
static __inline int16_t HiI16(int32_t value) {
  return (uint32_t)value >> 16;
}

// High word of a 32-bit value after a left shift by `count`. A macro: as an
// __inline function it measured 2 bytes larger.
#define HiI16Shl(value, count) \
  ((int16_t)(((uint32_t)(int32_t)(value) << (uint8_t)(count)) >> 16))

// Shifts and rotates.

// Arithmetic (sign-preserving) right shift by `count`.
static int16_t SarI16(int16_t value, uint8_t count);
#pragma aux SarI16 = \
    "mov cl, bl" \
    "sar ax, cl" \
    __parm [ax] [bl] \
    __value [ax] \
    __modify [ax cl]

// Arithmetic right shift by 1.
static int16_t SarI16_1(int16_t value);
#pragma aux SarI16_1 = \
    "sar ax, 1" \
    __parm [ax] \
    __value [ax] \
    __modify [ax]

// Arithmetic right shift by 2.
static int16_t SarI16_2(int16_t value);
#pragma aux SarI16_2 = \
    "sar ax, 1" \
    "sar ax, 1" \
    __parm [ax] \
    __value [ax] \
    __modify [ax]

// Arithmetic right shift of a 32-bit value by 1.
static int32_t SarI32_1(int32_t value);
#pragma aux SarI32_1 = \
    "sar dx, 1" \
    "rcr ax, 1" \
    __parm [dx ax] \
    __value [dx ax] \
    __modify [ax dx]

// port-only: executable C reference for the bounded math primitive in D021.
static __inline int32_t SarI32_8Reference(uint32_t bits) {
  return (int32_t)bits >> 8;
}

// Arithmetic right shift of a 32-bit pattern by 8. Decision D021 keeps this
// one leaf in assembly: the size-optimizing compiler turns the C shift into
// a loop of eight one-bit passes, and a C form built from the 16-bit halves
// still spills the high word. The four instructions move each byte down one
// place and extend the sign, as the original does: -56 bytes and -1.8k
// cycles a runway frame against the halves form. Building with
// RETAL_MATH_REFERENCE substitutes the C reference.
#if defined(RETAL_MATH_REFERENCE)
#define SarI32_8(bits) SarI32_8Reference(bits)
#else
static int32_t SarI32_8(uint32_t bits);
#pragma aux SarI32_8 = \
    "mov al, ah" \
    "mov ah, dl" \
    "mov dl, dh" \
    "sar dh, 7" \
    __parm [dx ax] \
    __value [dx ax] \
    __modify [ax dx]
#endif

// The SarHi8_n family takes the high byte of a word as a signed byte, shifts
// it right arithmetically by n, and sign-extends the result to a word: a
// coarse signed value, in -128 >> n .. 127 >> n, from a 16-bit coordinate.
static int16_t SarHi8_1(uint16_t value);
#pragma aux SarHi8_1 = \
    "mov al, ah" \
    "sar al, 1" \
    "cbw" \
    __parm [ax] \
    __value [ax] \
    __modify [ax]

static int16_t SarHi8_2(int16_t value);
#pragma aux SarHi8_2 = \
    "mov al, ah" \
    "sar al, 1" \
    "sar al, 1" \
    "cbw" \
    __parm [ax] \
    __value [ax] \
    __modify [ax]

static int16_t SarHi8_3(int16_t value);
#pragma aux SarHi8_3 = \
    "mov al, ah" \
    "mov cl, 3" \
    "sar al, cl" \
    "cbw" \
    __parm [ax] \
    __value [ax] \
    __modify [ax cl]

// Arithmetic right shift of the whole word by 3, then the high byte of that
// result sign-extended to a word: value >> 11, the same value as SarHi8_3 by
// a different instruction sequence.
static int16_t SarI16_3Hi(int16_t value);
#pragma aux SarI16_3Hi = \
    "mov cl, 3" \
    "sar ax, cl" \
    "mov al, ah" \
    "cbw" \
    __parm [ax] \
    __value [ax] \
    __modify [ax cl]

// A triangle wave from a counter: logical shift of the word right by 1,
// arithmetic shift of the resulting low byte right by 2, then its absolute
// value. As `value` counts through 512 steps the result rises from 0 to 31
// over the first 256 and falls from 32 to 1 over the rest.
static uint8_t AbsSarLo8_2(uint16_t value);
#pragma aux AbsSarLo8_2 = \
    "shr ax, 1" \
    "sar al, 1" \
    "sar al, 1" \
    "jns intops_abs_sar2" \
    "neg al" \
    "intops_abs_sar2:" \
    __parm [ax] \
    __value [al] \
    __modify [ax]

// Rotate a word right by `count`.
static uint16_t RorU16(uint16_t value, uint8_t count);
#pragma aux RorU16 = \
    "mov cl, bl" \
    "ror ax, cl" \
    __parm [ax] [bl] \
    __value [ax] \
    __modify [ax cl]

// Multiplication and division.

// Signed 16 x 16 -> 32.
static int32_t Imul16(int16_t left, int16_t right);
#pragma aux Imul16 = \
    "imul bx" \
    __parm [ax] [bx] \
    __value [dx ax] \
    __modify [ax dx]

// High word of the signed 16 x 16 product.
static int16_t Imul16Hi(int16_t left, int16_t right);
#pragma aux Imul16Hi = \
    "imul bx" \
    __parm [ax] [bx] \
    __value [dx] \
    __modify [ax dx]

// Unsigned 16 x 16 -> 32.
static uint32_t Mul16(uint16_t left, uint16_t right);
#pragma aux Mul16 = \
    "mul bx" \
    __parm [ax] [bx] \
    __value [dx ax] \
    __modify [ax dx]

// Signed 16 x 16 product shifted left by 1. If one factor is an Fp1_15, the
// high word of this is the other factor times it (m_value.h).
static __inline uint32_t Imul16Shl1(int16_t left, int16_t right) {
  return (uint32_t)Imul16(left, right) << 1;
}

// The product of a value and an Fp1_15 coefficient (or of two coefficients):
// the high word of the signed product shifted left by 1. It rounds toward
// negative infinity, and -1 times -1 wraps to -1. Imul16Q15Inline is the
// same expression expanded in place.
int16_t Imul16Q15(int16_t left, int16_t right);
#define Imul16Q15Inline(left, right) \
  ((int16_t)HiU16((uint32_t)Imul16((left), (right)) << 1))

// Square of the low byte taken as a signed byte, as a 16-bit result. The
// high byte of `value` is ignored.
static int16_t Imul8Sq(int16_t value);
#pragma aux Imul8Sq = \
    "imul al" \
    __parm [ax] \
    __value [ax] \
    __modify [ax]

// The dot product of `vector` with a row of coefficients: a three-term sum
// of signed products, modulo 2^32.
uint32_t ScalarProduct(const Vec3 *vector, const Fp1_15Vec3 *coefficients);

// ScalarProduct expanded in place. The terms are added in another order,
// which the modulo-2^32 sum does not observe.
static __inline uint32_t ScalarProductInline(const Vec3 *vector,
                                             const Fp1_15Vec3 *coefficients) {
  return (uint32_t)Imul16(vector->x, coefficients->x) +
         (uint32_t)Imul16(vector->y, coefficients->y) +
         (uint32_t)Imul16(vector->z, coefficients->z);
}

// Signed 32 / 16 -> 16, the processor's IDIV. The caller guarantees that the
// quotient fits: a zero divisor or a quotient outside int16_t raises the
// divide fault. The renderer lets that happen on purpose
// (doc/game/divide-unwind.md).
static int16_t Idiv32x16(int32_t numerator, int16_t denominator);
#pragma aux Idiv32x16 = \
    "idiv bx" \
    __parm [dx ax] [bx] \
    __value [ax] \
    __modify [ax dx]

// Signed 32 / 16 rounded toward zero, computed on unsigned magnitudes so it
// never faults on overflow: the quotient is truncated to its low 16 bits.
// The denominator must not be zero.
int16_t Div32x16(int32_t numerator, int16_t denominator);

// Whether Idiv32x16(numerator, denominator) is safe: false for a zero
// denominator, and for a denominator below 0x100 in magnitude or negative,
// true exactly when the quotient fits in int16_t. A denominator of 0x100 or
// more is assumed to fit without examining the numerator. Only the tests use
// this.
uint8_t IdivFits(int32_t numerator, int16_t denominator);

// Processor-flag predicates.

// These reproduce a branch the original takes on a flag whose meaning has no
// direct C spelling.

// The parity flag after `test value, mask` with a two-bit mask: true when
// the two selected bits are equal, both clear or both set.
static __inline uint8_t ParityEvenBits2(uint8_t value, uint8_t mask) {
  value &= mask;
  return value == 0 || value == mask;
}

// Unaligned little-endian words.

// A 16-bit word at a byte address. The target is little-endian and reads
// unaligned words, so each is a single word move. The near forms are macros:
// as __inline functions they measured +118 bytes and +1.1k cycles a dive
// frame. They accept only near addresses.
#define LoadLe16(bytes) (*(const uint16_t *)(bytes))
#define StoreLe16(bytes, value) (*(uint16_t *)(bytes) = (uint16_t)(value))

// The far forms are functions so that a `__based` argument converts through
// the prototype, which carries its region's segment. An explicit cast keeps
// only the offset and would read through DS.
static __inline uint16_t LoadLe16Far(const uint8_t __far *bytes) {
  return *(const uint16_t __far *)bytes;
}

static __inline int16_t LoadLeI16Far(const uint8_t __far *bytes) {
  return LoadLe16Far(bytes);
}

// Trigonometry.

// The sine table followed by the tangent table (m_math.c). An angle is the
// byte offset of its entry.
extern const uint16_t kTrigTable[];

// Sine and cosine of `angle` as Fp1_15 values. The angle may be more than a
// full turn. Pass an even one: an odd angle reads one byte from each of two
// entries and gives nonsense, as in the original.
int16_t TrigSin(Angle angle);
int16_t TrigCos(Angle angle);

// TrigSin and TrigCos expanded in place. Macros: as __inline
// functions they measured 10 bytes larger at the same speed.
#define TrigSinInline(angle) \
  ((int16_t)LoadLe16((const uint8_t *)kTrigTable + ((angle) & kAngleMask)))
#define TrigCosInline(angle)                                           \
  ((int16_t)LoadLe16((const uint8_t *)kTrigTable + kAngleQuarterTurn + \
                     ((angle) & kAngleMask)))

// Tangent of `angle` as an Fp1_15 value, for angles from 0 up to but
// excluding 0x100 (45 degrees), where it is below 1. Returns 0 for any other
// angle.
int16_t TrigTan(Angle angle);

// The angle of the vector (x, y), measured from the +x axis toward +y, in
// 0..0x7fe. The result is even: the search rounds down to a table entry, so
// the resolution is 1/1024 of a turn. (0, 0) gives 0x100, 45 degrees.
Angle Atan2(int16_t y, int16_t x);

// Random numbers.

// The last number drawn. The whole game draws from this one sequence, which
// starts at 0. An extra call anywhere changes every random event after it, and
// two calls in another order get each other's numbers.
#if defined(RETAL_TEST_DYNAMIC_SEGMENTS)
extern uint16_t g_last_random;
#endif

// Returns the next random word: 75 * (last + 1) mod 65537, where 65536 is
// kept as 0.
uint16_t Random(void);

// Checksums and encodings.

// The XMODEM CRC (CRC-16/CCITT, polynomial 0x1021, initial value 0, no
// reflection) of `length` bytes.
uint16_t CalculateCRC16(const uint8_t __far *bytes, uint16_t length);

// The two-character name of a cell in an 8 x 8 grid. `packed` holds one
// coordinate in each byte, and the top three bits of each select the cell.
// The result is two ASCII characters: a digit '1'..'8' in its low byte, from
// the coordinate in `packed`'s high byte, and a letter 'A'..'H' in its high
// byte, from the coordinate in `packed`'s low byte.
uint16_t EncodeSectorCode(uint16_t packed);

#endif  // RETAL_M_MATH_H
