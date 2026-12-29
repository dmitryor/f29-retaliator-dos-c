// region_fixture.h: The game's memory regions for the menu and title tests.

#ifndef RETAL_REGION_FIXTURE_H
#define RETAL_REGION_FIXTURE_H

#include <stdint.h>

// Takes the eight regions from DOS, as large as the game has them
// (src/i_arena.asm). Three are a whole 64 KiB. For images compiled with
// RETAL_TEST_DYNAMIC_SEGMENTS. Returns 0 if DOS has too little memory. The
// regions are never given back.
uint8_t RegionFixtureBind(void);

#endif  // RETAL_REGION_FIXTURE_H
