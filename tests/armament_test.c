// armament_test.c: Loading the aircraft (s_armament.c): which pylon a weapon
// goes to, how much fits, the total weight, and taking weapons off again.
//
// Expected values come from the original's instructions and its lists of
// pylons, in frontend.inc.

#include <stdio.h>
#include <string.h>

#include "s_armament.h"
#include "c_pilot.h"

static unsigned failures;

#define CHECK(condition)                                                \
  do {                                                                  \
    if (!(condition)) {                                                 \
      printf("armament test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

// Five of the first weapon fit, and a sixth does not. They go to the pylons in
// the order of the weapon's own list: 5, 4, 2, 1 and 3. Conformance oracle:
// dfe7..e02c and e088..e0ab.
static void CheckPylonOrderAndCap(void) {
  ArmamentLoadout loadout;
  uint8_t count;

  ClearLoadout(&loadout);
  for (count = 0; count < 5; ++count) {
    CHECK(SelectArmamentOption(&loadout, 0) == kArmamentSelectAdded);
  }
  CHECK(SelectArmamentOption(&loadout, 0) == kArmamentSelectNoAvailablePylon);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][5] == 1);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][4] == 1);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][2] == 1);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][1] == 1);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][3] == 1);
  CHECK(loadout.weapon_counts[0] == 5);
  CHECK(loadout.LoadoutWeightTotal == 4900);
}

// Taking a weapon off goes through the same list backwards, so pylon 3 is
// emptied first. Conformance oracle: e0bd..e0f2.
static void CheckReverseRemoval(void) {
  ArmamentLoadout loadout;
  uint8_t count;

  ClearLoadout(&loadout);
  for (count = 0; count < 5; ++count) {
    (void)SelectArmamentOption(&loadout, 0);
  }
  CHECK(RemoveWeaponFromLoadout(&loadout, 0) == kArmamentSelectRemoved);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][3] == 0);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][1] == 1);
  CHECK(loadout.WeaponPylonLoadoutCounts[0][2] == 1);
  CHECK(loadout.weapon_counts[0] == 4);
  CHECK(loadout.LoadoutWeightTotal == 3920);
}

// A fuel pod is counted in the byte that also holds the cannon's ammunition,
// and weighs 2090. Conformance oracle: de3e..de3f and e02d..e036.
static void CheckFuelOverlap(void) {
  ArmamentLoadout loadout;

  ClearLoadout(&loadout);
  CHECK(SelectArmamentOption(&loadout, 9) == kArmamentSelectAdded);
  CHECK(loadout.weapon_counts[kArmamentPodOrCannonSlot] == 1);
  CHECK(loadout.WeaponPylonLoadoutCounts[9][4] == 1);
  CHECK(loadout.LoadoutWeightTotal == 2090);
}

// A pylon that carries one kind of weapon takes no other kind, even if it has
// room. Conformance oracle: ddbd..ddea.
static void CheckPylonCategoryExclusivity(void) {
  ArmamentLoadout loadout;
  uint8_t count;

  ClearLoadout(&loadout);
  for (count = 0; count < 5; ++count) {
    CHECK(SelectArmamentOption(&loadout, 0) == kArmamentSelectAdded);
  }
  CHECK(SelectArmamentOption(&loadout, 1) == kArmamentSelectNoAvailablePylon);
  CHECK(loadout.weapon_counts[1] == 0);
}

// The loadout fits in its place in the pilot's log and comes back unchanged.
static void CheckLogRoundTrip(void) {
  ArmamentLoadout expected;
  ArmamentLoadout observed;
  PilotLogImage log;

  ClearLoadout(&expected);
  (void)SelectArmamentOption(&expected, 0);
  (void)SelectArmamentOption(&expected, 5);
  memcpy(log.bytes + PILOT_LOG_LOADOUT_OFFSET, &expected, sizeof(expected));
  memcpy(&observed, log.bytes + PILOT_LOG_LOADOUT_OFFSET, sizeof(observed));
  CHECK(memcmp(&expected, &observed, sizeof(expected)) == 0);
}

int main(void) {
  CheckPylonOrderAndCap();
  CheckReverseRemoval();
  CheckFuelOverlap();
  CheckPylonCategoryExclusivity();
  CheckLogRoundTrip();
  if (failures != 0) {
    printf("retal-c armament tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c armament tests passed");
  return 0;
}
