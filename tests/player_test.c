// player_test.c: The player's aircraft (s_player.c): the flight model, the
// controls, the switches, fuel, damage and the edge of the war zone.
//
// CheckOriginalTransitions compares with numbers that the original program
// itself produced. The other expected values are worked out from the original's
// instructions, cited above each test. A frame here is usually five ticks
// (0x0500 in g_frame_delta, whose high byte is whole ticks).

#include "s_player.h"

#include <stdio.h>
#include <string.h>

#include "cockpit.h"
#include "m_math.h"
#include "r_view.h"
#include "i_input.h"
#include "s_condition.h"
#include "s_entity.h"
#include "s_panelmsg.h"
#include "s_sortie.h"

// Stand-ins for the instances of r_view.c and cockpit.c, which this image does
// not link. The panel messages read the view mode and the cockpit's clock.
ViewState g_view;
CockpitInputs g_cockpit;

static int failures;

#define CHECK(condition)                                                    \
  do {                                                                      \
    if (!(condition)) {                                                     \
      ++failures;                                                           \
      printf("flight model check failed at line %u\n", (unsigned)__LINE__); \
    }                                                                       \
  } while (0)

// The aircraft in flight at 3000 units, nose down, with 12800 of fuel and the
// stick at the given rates.
static void SeedOriginalVector(FlightModelState *state,
                               FlightControlState *controls, int16_t pitch_rate,
                               int16_t roll_rate) {
  memset(state, 0, sizeof(*state));
  memset(controls, 0, sizeof(*controls));
  memset(&g_player.position, 0, sizeof(g_player.position));
  g_player.position.y.i = (int16_t)0xf448;
  state->altitude = 0x0bb8;
  state->airspeed = 0x0c80;
  state->pitch_raw = 0xf000;
  state->heading_raw = 0x8000;
  state->load_factor = 10;
  state->engine_thrust = 500;
  state->fuel = 0x3200;
  state->plane_drag_coefficient = 6;
  controls->pitch_rate = pitch_rate;
  controls->roll_rate = roll_rate;
}

// FlightModelStep works on g_flight, so a copy is stepped through it.
static void StepCopy(FlightModelState *copy) {
  g_flight = *copy;
  g_frame_delta = 0x0500;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  *copy = g_flight;
}

// What the straight and the rolling frame have in common.
static void CheckCommon(const FlightModelState *state) {
  CHECK(state->fuel == 12799);
  CHECK(state->fuel_fraction == 25536);
  CHECK(g_player.heading == 1024);
  CHECK(state->heading_raw == 32768);
  CHECK(g_player.position.x.i == 0);
  CHECK(g_player.position.x.f == 0);
  CHECK(g_player.position.z.i == (int16_t)65507);
  CHECK(g_player.position.z.f == 32825);
  CHECK(state->position_x_top == 0);
  CHECK(state->position_z_top == 0xff);
  CHECK(state->engine_thrust == 500);
  CHECK(state->panel_lamp_flags == 0);
  CHECK(state->player_state_flags == 0);
  // The position before the step is kept, because the collision test sweeps
  // from there to the new one. The start is (0, 0xf448, 0) (flight.inc 5169,
  // 5187, 51a3).
  CHECK(state->old_pos.x == 0);
  CHECK(state->old_pos.y == (int16_t)0xf448);
  CHECK(state->old_pos.z == 0);
}

// One frame of flight gives exactly the original's numbers: straight on, with
// the stick pulled, and with the stick to one side. This catches a wrong
// rounding or a lost fraction anywhere in the flight model.
//
// Original-machine-code oracle: the expected values are the state after
// FlightModelUpdate (flight.inc 4eb6..525f), run from an aircraft in the air,
// head to head, with a frame of 0x0500.
static void CheckOriginalTransitions(void) {
  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_frame_delta = 0x0500;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CheckCommon(&g_flight);
  CHECK(g_flight.airspeed == 3243);
  CHECK(g_flight.airspeed_fraction == 38912);
  CHECK(g_flight.altitude == 2989);
  CHECK(g_flight.altitude_fraction == 25318);
  CHECK(g_player.position.y.i == (int16_t)62546);
  CHECK(g_player.position.y.f == 40218);
  CHECK(g_flight.pitch_raw == 61440);
  CHECK(g_player.pitch == 1920);
  CHECK(g_flight.roll_raw == 0);
  CHECK(g_player.roll == 0);
  CHECK(g_flight.load_factor == 10);
  CHECK(g_flight.aero_speed_cap == 6304);

  SeedOriginalVector(&g_flight, &g_flight_controls, 0x1800, 0);
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.fuel == 12799);
  CHECK(g_flight.fuel_fraction == 25536);
  CHECK(g_player.heading == 1024);
  CHECK(g_flight.heading_raw == 32768);
  CHECK(g_player.position.x.i == 0);
  CHECK(g_player.position.x.f == 0);
  CHECK(g_player.position.z.i == (int16_t)65506);
  CHECK(g_player.position.z.f == 32827);
  CHECK(g_flight.position_x_top == 0);
  CHECK(g_flight.position_z_top == 0xff);
  CHECK(g_flight.airspeed == 3223);
  CHECK(g_flight.airspeed_fraction == 59392);
  CHECK(g_flight.altitude == 2991);
  CHECK(g_flight.altitude_fraction == 14760);
  CHECK(g_player.position.y.i == (int16_t)62544);
  CHECK(g_player.position.y.f == 50776);
  CHECK(g_flight.pitch_raw == 62668);
  CHECK(g_player.pitch == 1958);
  CHECK(g_flight.roll_raw == 0);
  CHECK(g_player.roll == 0);
  CHECK(g_flight.load_factor == 15);
  CHECK(g_flight.aero_speed_cap == 6208);

  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0x0500);
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CheckCommon(&g_flight);
  CHECK(g_flight.airspeed == 3243);
  CHECK(g_flight.airspeed_fraction == 38912);
  CHECK(g_flight.altitude == 2989);
  CHECK(g_flight.altitude_fraction == 25318);
  CHECK(g_player.position.y.i == (int16_t)62546);
  CHECK(g_player.position.y.f == 40218);
  CHECK(g_flight.pitch_raw == 61440);
  CHECK(g_player.pitch == 1920);
  CHECK(g_flight.roll_raw == 10240);
  CHECK(g_player.roll == 320);
  CHECK(g_flight.load_factor == 10);
  CHECK(g_flight.aero_speed_cap == 6304);
}

// The thrust stays between 0 and 500, whichever way it is pushed. Conformance
// oracle: ApplyThrottleDelta (commands.inc 9e6b..9e7e).
static void CheckThrottleSaturation(void) {
  memset(&g_flight, 0, sizeof(g_flight));
  CHECK(FlightModelApplyThrottleDelta(-5) == 0);
  CHECK(FlightModelApplyThrottleDelta(5) == 5);
  g_flight.engine_thrust = 499;
  CHECK(FlightModelApplyThrottleDelta(5) == 500);
  g_flight.engine_thrust = 2;
  CHECK(FlightModelApplyThrottleDelta(-5) == 0);
}

// How a flight starts. A campaign flight stands on the runway with brakes and
// gear out and flaps in, and its fuel grows with the pods carried. The Zulu
// Alert (0x62) begins in the air instead. Each aircraft has its own drag.
//
// Conformance oracle: fly.inc ee67..ee7b for the fuel, edc9..eddc and
// eea9..eeb2 for the rest.
static void CheckInitialControlState(void) {
  FlightModelInitialize(0, 0, 1, 0, 0);
  CHECK(g_flight.fuel == 0x20a8);
  CHECK(g_flight.brakes_flags == kFlightControlExtended);
  CHECK(g_flight.flaps_flags == 0);
  CHECK(g_flight.landing_gear_flags == kFlightControlExtended);
  // Gear down, in the player's Entity (fly.inc eeb2).
  CHECK(PlayerEntity()->flags == 1);
  // On the runway from the start, so that taking off counts as rolling and not
  // as a touchdown that is too slow (eeb8..eebd).
  CHECK((g_flight.player_state_flags & kPlayerStateOnRunway) != 0);
  CHECK(g_flight.plane_drag_coefficient == 6);
  CHECK(g_flight.plane_brake_drag == 153);
  CHECK(g_flight.autopilot_brake_period_mask == 0x40);

  FlightModelInitialize(123, -456, 1, 0, 4);
  CHECK(g_player.position.x.i == 123 && g_player.position.z.i == -456);
  CHECK(g_flight.plane_drag_coefficient == 5);
  CHECK(g_flight.plane_brake_drag == 159);
  CHECK(g_flight.autopilot_brake_period_mask == 0x20);

  FlightModelInitialize(0, 0, 1, 3, 0);
  CHECK(g_flight.fuel == 0x3926);
  FlightModelInitialize(0, 0, kMissionZuluAlert, 3, 0);
  CHECK(g_flight.fuel == 0x20a8);
  CHECK((g_flight.player_state_flags & kPlayerStateOnRunway) != 0);
  CHECK(g_player.position.x.i == 0);
  CHECK(g_player.position.y.i == -3000);
  CHECK(g_player.position.z.i == 0);
  CHECK(g_flight.altitude == 3000);
  CHECK(g_flight.pitch_raw == 0xf000);
  CHECK(g_player.pitch == 0x0780);
  CHECK(g_flight.engine_thrust == 500);
  CHECK(g_flight.airspeed == 3200);
  CHECK(g_flight.brakes_flags == 0);
  CHECK(g_flight.landing_gear_flags == 0);
  // Gear up, in the player's Entity (fly.inc ef9e).
  CHECK(PlayerEntity()->flags == 0);
}

// The switches for brakes, flaps, gear and supercruise. The gear cannot be
// raised on the ground, a jammed control does not move, and supercruise needs
// fuel. The throttle key ends supercruise even if there is no fuel to change
// the thrust. Instruction-derived: commands.inc 9e57..9f1c and 9f6e..9f82.
static void CheckDiscreteFlightControls(void) {
  FlightModelInitialize(0, 0, 1, 0, 0);
  FlightModelToggleBrakes();
  CHECK(g_flight.brakes_flags == 0);
  FlightModelToggleFlaps();
  CHECK(g_flight.flaps_flags == kFlightControlExtended);
  g_flight.flaps_flags = kFlightControlJammed | kFlightControlExtended;
  FlightModelToggleFlaps();
  CHECK(g_flight.flaps_flags ==
        (kFlightControlJammed | kFlightControlExtended));

  FlightModelToggleLandingGear();
  CHECK(g_flight.landing_gear_flags == kFlightControlExtended);
  CHECK(PlayerEntity()->flags == 1);
  g_player.position.y.i = -21;
  FlightModelToggleLandingGear();
  CHECK(g_flight.landing_gear_flags == 0);
  CHECK(PlayerEntity()->flags == 0);
  g_flight.landing_gear_flags = kFlightControlJammed | kFlightControlExtended;
  FlightModelToggleLandingGear();
  CHECK(g_flight.landing_gear_flags ==
        (kFlightControlJammed | kFlightControlExtended));
  CHECK(PlayerEntity()->flags == 0);

  // The gear is kept twice, in the controls and in the player's Entity, and the
  // key flips each by itself. Being hit by a script's burst can make the two
  // disagree, as here (commands.inc 9f11..9f1c, combat.inc 4101).
  g_flight.landing_gear_flags = 0;
  PlayerEntity()->flags = 3;
  FlightModelToggleLandingGear();
  CHECK(g_flight.landing_gear_flags == kFlightControlExtended);
  CHECK(PlayerEntity()->flags == 2);

  g_flight.player_state_flags = 0;
  g_flight.fuel = 0;
  FlightModelEngageSupercruise();
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) == 0);
  g_flight.fuel = 1;
  FlightModelEngageSupercruise();
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) != 0);
  g_flight.fuel = 0;
  g_flight.engine_thrust = 100;
  CHECK(FlightModelApplyManualThrottleDelta(5) == 100);
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) == 0);
}

// The autopilot holds the speed at which it was switched on, by putting the
// brakes out and in, and levels the wings. On the ground it leaves the brakes
// alone. Instruction-derived: commands.inc 9ec7..9ee2 and 9f2f..9f34, and
// flight.inc 4f14..4f3a.
static void CheckAutopilotAndLevelWings(void) {
  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.autopilot_brake_period_mask = 0x40;
  g_flight.brakes_flags = 0;
  FlightModelToggleAutopilot();
  CHECK(g_flight.autopilot_flags == kFlightControlExtended);
  CHECK(g_flight.autopilot_speed == g_flight.airspeed);
  CHECK((g_flight.player_state_flags & kPlayerStateLevelWings) != 0);

  g_flight.autopilot_speed = (uint16_t)(g_flight.airspeed + 1);
  g_flight.brakes_flags = kFlightControlExtended;
  g_frame_delta = 0x0100;
  g_game_tick_periods_elapsed = 0x0040;
  FlightModelStep();
  CHECK((g_flight.brakes_flags & kFlightControlExtended) == 0);

  g_flight.autopilot_speed = g_flight.airspeed;
  g_game_tick_periods_elapsed = 0x0040;
  FlightModelStep();
  CHECK((g_flight.brakes_flags & kFlightControlExtended) != 0);

  g_flight.altitude = 0xffff;
  g_flight.autopilot_speed = kFlightModelMaximumAirspeed;
  g_flight.brakes_flags = kFlightControlExtended;
  g_game_tick_periods_elapsed = 0x0040;
  FlightModelStep();
  CHECK((g_flight.brakes_flags & kFlightControlExtended) != 0);

  FlightModelToggleAutopilot();
  CHECK(g_flight.autopilot_flags == 0);
  CHECK((g_flight.brakes_flags & kFlightControlExtended) == 0);
  g_flight.player_state_flags = 0;
  FlightModelSetLevelWings();
  CHECK((g_flight.player_state_flags & kPlayerStateLevelWings) != 0);
}

// Flying too fast with flaps or gear out first gives a warning and then jams
// them, each at a speed of its own. Tried at exactly those speeds. Conformance
// oracle: flight.inc 4eba..4eea.
static void CheckControlSurfaceWarnings(void) {
  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.flaps_flags = kFlightControlExtended;
  g_flight.airspeed = 0x0820;
  g_frame_delta = 0x0100;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.flaps_flags ==
        (kFlightControlExtended | kFlightControlOverspeed));

  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.flaps_flags = kFlightControlExtended;
  g_flight.airspeed = 0x0b68;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.flaps_flags == (kFlightControlJammed | kFlightControlExtended |
                                 kFlightControlOverspeed));

  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.landing_gear_flags = kFlightControlExtended;
  g_flight.airspeed = 0x0790;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.landing_gear_flags ==
        (kFlightControlExtended | kFlightControlOverspeed));

  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.landing_gear_flags = kFlightControlExtended;
  g_flight.airspeed = 0x0a28;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.landing_gear_flags ==
        (kFlightControlJammed | kFlightControlExtended |
         kFlightControlOverspeed));
}

// Brakes and flaps slow the aircraft by the right amount. The test takes the
// difference between two frames, one with and one without, so the rest of the
// flight model does not matter. Conformance oracle: IntegrateAirspeed
// (flight.inc 52c2..52d8), which subtracts 153 for the first aircraft's brakes
// and 15 for flaps, four times the frame.
static void CheckBrakeAndFlapDrag(void) {
  FlightModelState clean;
  FlightModelState configured;
  uint32_t clean_speed;
  uint32_t configured_speed;

  SeedOriginalVector(&clean, &g_flight_controls, 0, 0);
  configured = clean;
  configured.brakes_flags = kFlightControlExtended;
  configured.plane_brake_drag = 153;
  StepCopy(&clean);
  StepCopy(&configured);
  clean_speed = ((uint32_t)clean.airspeed << 16) | clean.airspeed_fraction;
  configured_speed =
      ((uint32_t)configured.airspeed << 16) | configured.airspeed_fraction;
  CHECK(clean_speed - configured_speed == 1566720UL);

  SeedOriginalVector(&clean, &g_flight_controls, 0, 0);
  clean.airspeed = 0x0700;
  configured = clean;
  configured.flaps_flags = kFlightControlExtended;
  StepCopy(&clean);
  StepCopy(&configured);
  clean_speed = ((uint32_t)clean.airspeed << 16) | clean.airspeed_fraction;
  configured_speed =
      ((uint32_t)configured.airspeed << 16) | configured.airspeed_fraction;
  CHECK(clean_speed - configured_speed == 153600UL);
}

// With the flaps out the aircraft flies at 600 without stalling, and without
// them it stalls. Conformance oracle: ComputeAeroLiftAndStall (flight.inc
// 5331..534d), which lowers the stall speed by 23 * 32 for flaps that are out
// and not jammed.
static void CheckFlapStallBenefit(void) {
  FlightModelState clean;
  FlightModelState flaps;

  SeedOriginalVector(&clean, &g_flight_controls, 0, 0);
  clean.airspeed = 600;
  flaps = clean;
  flaps.flaps_flags = kFlightControlExtended;
  StepCopy(&clean);
  StepCopy(&flaps);
  CHECK((clean.panel_lamp_flags & kPanelLampStall) != 0);
  CHECK((flaps.panel_lamp_flags & kPanelLampStall) == 0);
}

// Supercruise raises the thrust by itself, four a tick, and switches off when
// the thrust reaches its maximum. Conformance oracle: flight.inc 4eed..4f03.
static void CheckSupercruiseRamp(void) {
  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.engine_thrust = 0;
  g_flight.player_state_flags = kPlayerStateSupercruise;
  g_frame_delta = 0x0500;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.engine_thrust == 20);
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) != 0);

  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.engine_thrust = 490;
  g_flight.player_state_flags = kPlayerStateSupercruise;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.engine_thrust == kFlightModelMaximumThrust);
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) == 0);
}

// No stick: the keys are read (ReadFlightControls, flight.inc 55a8).
static const JoystickState kNoStick = {0};

// Reads the controls once with the '.' key held.
static FlightControlState StepControls(uint16_t frame_delta,
                                       uint8_t player_state_flags) {
  InputState input;

  memset(&input, 0, sizeof(input));
  input.KbKeysDown[9] = 0x10;
  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  g_flight.player_state_flags = player_state_flags;
  g_frame_delta = frame_delta;
  ReadFlightControls(&input, &kNoStick, 0);
  g_flight.player_state_flags = 0;
  return g_flight_controls;
}

// With control damping on, a slow frame does not make the controls jump: a
// frame longer than 0x0800 (8 ticks) steers like one of 0x0800, and a shorter
// one is not changed. Instruction-derived: flight.inc 558b..559c.
static void CheckControlDamping(void) {
  static const uint16_t kDeltas[3][2] = {
      {0x1000, 0x0800}, {0x0500, 0x0500}, {0x0800, 0x0800}};
  FlightControlState damped;
  FlightControlState plain;
  uint8_t index;

  for (index = 0; index < 3; ++index) {
    damped = StepControls(kDeltas[index][0], kPlayerStateControlDamping);
    plain = StepControls(kDeltas[index][1], 0);
    CHECK(damped.damped_roll == plain.damped_roll);
    CHECK(damped.roll_rate == plain.roll_rate);
  }
  // Without damping the long frame counts in full.
  damped = StepControls(0x1000, kPlayerStateControlDamping);
  plain = StepControls(0x1000, 0);
  CHECK(plain.roll_rate != damped.roll_rate);
}

// The arrow keys: each moves one axis in its own direction, and in a stall the
// controls are dead. Instruction-derived: flight.inc 561d..5675 and 56dd..56ed.
static void CheckKeyboardAxes(void) {
  InputState input;

  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  memset(&input, 0, sizeof(input));
  input.KbKeysDown[9] = 0x80;
  g_frame_delta = 0x0500;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.pitch_rate < 0);
  CHECK(g_flight_controls.roll_rate == 0);

  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  memset(&input, 0, sizeof(input));
  input.KbKeysDown[10] = 0x80;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.pitch_rate > 0);
  CHECK(g_flight_controls.roll_rate == 0);

  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  memset(&input, 0, sizeof(input));
  input.KbKeysDown[9] = 0x10;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.roll_rate > 0);
  CHECK(g_flight_controls.pitch_rate == 0);

  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  memset(&input, 0, sizeof(input));
  input.KbKeysDown[9] = 0x04;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.roll_rate < 0);
  CHECK(g_flight_controls.pitch_rate == 0);

  ReadFlightControls(&input, &kNoStick, kPanelLampStall);
  CHECK(g_flight_controls.roll_rate == 0);
  CHECK(g_flight_controls.pitch_scaled == 0);
  CHECK(g_flight_controls.pitch_rate == 0);
}

// The mouse steers by how far it has moved since the last frame, doubled.
// Moving it takes precedence over a held key, and when it rests the keys work
// again. Instruction-derived: flight.inc 5571..55a5.
static void CheckMouseControls(void) {
  InputState input;

  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  memset(&input, 0, sizeof(input));
  input.KbKeysDown[9] = 0x80;
  input.MouseX = 10;
  input.MouseY = -3;
  g_frame_delta = 0x0500;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.roll_rate == -20);
  CHECK(g_flight_controls.pitch_scaled == 6);
  CHECK(g_flight_controls.pitch_rate == (int16_t)(((int32_t)6 << 15) / 0x0500));
  CHECK(g_flight_controls.pitch_target_previous == 0);
  CHECK(g_flight_controls.damped_pitch == 0);
  CHECK(g_flight_controls.mouse_x_previous == 10);
  CHECK(g_flight_controls.mouse_y_previous == -3);

  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.pitch_target_previous != 0);

  // A very fast movement would overflow the division by the frame time, so the
  // pitch rate stops at its largest value, with the right sign (56f9..571d,
  // 570d).
  input.MouseY = -0x100;
  g_flight_controls.mouse_y_previous = 0;
  g_frame_delta = 0x0200;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.pitch_scaled == 0x200);
  CHECK(g_flight_controls.pitch_rate == 0x7fff);
  input.MouseY = 0x101;
  g_flight_controls.mouse_y_previous = 0;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.pitch_rate == (int16_t)0x8000);
  input.MouseY = 0x100;
  g_flight_controls.mouse_y_previous = 0;
  ReadFlightControls(&input, &kNoStick, 0);
  CHECK(g_flight_controls.pitch_rate == (int16_t)0x8000);

  // In a stall the mouse does nothing either, but its position is still
  // followed.
  input.MouseX = 0x7ff0;
  g_flight_controls.mouse_x_previous = -0x7ff0;
  ReadFlightControls(&input, &kNoStick, kPanelLampStall);
  CHECK(g_flight_controls.roll_rate == 0);
  CHECK(g_flight_controls.pitch_scaled == 0);
  CHECK(g_flight_controls.mouse_x_previous == 0x7ff0);
}

// The stick has a dead zone and takes precedence over a held key. A centre that
// is far too small for the reading makes the division overflow, and then the
// keys are read, though the reading is kept.
//
// Instruction-derived: flight.inc 55a8..561a. A frame of 0x0800 scales by 0xe0
// / 0x100 and has a dead zone of 0x20. A roll of -0x80 becomes 0x80, halved to
// 0x40 because the last reading was 0, so 0x38. A pitch of 0x40 becomes 0x20
// and then 0x1c, inside the dead zone.
static void CheckStickControls(void) {
  JoystickState stick = {3, {-0x80, 0x40, 0, 0}, {0x100, 0x100, 0, 0}};
  InputState input;

  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  memset(&input, 0, sizeof(input));
  input.KbKeysDown[9] = 0x80;
  g_frame_delta = 0x0800;
  ReadFlightControls(&input, &stick, 0);
  CHECK(g_flight_controls.roll_rate == 0x38);
  CHECK(g_flight_controls.pitch_scaled == 0);
  CHECK(g_flight_controls.pitch_rate == 0);
  CHECK(g_flight_controls.pitch_target_previous == 0);
  CHECK(g_flight_controls.roll_axis_previous == 0x80);
  CHECK(g_flight_controls.pitch_axis_previous == 0x40);

  stick.Axes[0] = 0x7000;
  stick.Centres[0] = 0x10;
  ReadFlightControls(&input, &stick, 0);
  CHECK(g_flight_controls.roll_axis_previous == -0x7000);
  CHECK(g_flight_controls.pitch_axis_previous == 0x40);
  CHECK(g_flight_controls.pitch_target_previous != 0);
  CHECK(g_flight_controls.roll_rate == 0);

  // The second stick alone does not steer, and a mouse that moves comes before
  // the stick.
  stick.AxisMask = 0x0c;
  stick.Centres[0] = 0x100;
  ReadFlightControls(&input, &stick, 0);
  CHECK(g_flight_controls.roll_axis_previous == -0x7000);
  stick.AxisMask = 3;
  input.MouseX = 1;
  ReadFlightControls(&input, &stick, 0);
  CHECK(g_flight_controls.roll_rate == -2);
  CHECK(g_flight_controls.roll_axis_previous == -0x7000);
}

// When the fuel runs out the thrust dies away, by half the frame's ticks. The
// fraction of the fuel is kept as it is. Instruction-derived: flight.inc
// 4fa5..4fc8.
static void CheckFuelExhaustion(void) {
  memset(&g_flight, 0, sizeof(g_flight));
  memset(&g_flight_controls, 0, sizeof(g_flight_controls));
  g_flight.altitude = kFlightModelGroundAltitude;
  g_player.position.y.i = -kFlightModelGroundAltitude;
  g_flight.heading_raw = 0x8000;
  g_player.heading = 0x0400;
  g_flight.load_factor = 10;
  g_flight.engine_thrust = 10;
  g_flight.plane_drag_coefficient = 6;
  g_frame_delta = 0x0500;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.fuel == 0);
  CHECK(g_flight.fuel_fraction == 0xfce0);
  CHECK(g_flight.engine_thrust == 8);
}

// What damage does to the engine and the fuel. A damaged engine burns no fuel
// and loses thrust. Critical damage and fire each leak eight units of fuel a
// tick, and only fire ends supercruise. Conformance oracle: flight.inc
// 4f9a..4fc8 and UpdateDamageEffects (combat.inc 4220..423a).
static void CheckDamageEffects(void) {
  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.engine_thrust = 10;
  g_flight.fuel = 100;
  g_flight.fuel_fraction = 0x1234;
  g_flight.damaged_systems_flags = 0x0008;
  g_frame_delta = 0x0500;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.engine_thrust == 8);
  CHECK(g_flight.fuel == 100);
  CHECK(g_flight.fuel_fraction == 0x1234);
  CHECK(FlightModelApplyManualThrottleDelta(5) == 8);
  FlightModelEngageSupercruise();
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) == 0);

  memset(&g_flight, 0, sizeof(g_flight));
  g_flight.fuel = 100;
  g_flight.damaged_systems_flags = 0x0020;
  g_flight.player_state_flags = kPlayerStateSupercruise;
  g_game_tick = 10;
  FlightModelUpdateDamage();
  CHECK(g_flight.fuel == 60);
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) != 0);
  // The message is posted for an odd time, 0x7f28 ticks. Its low byte is
  // whatever is left in a register: here the fuel just lost, 40 (combat.inc
  // 4251..4253).
  CHECK(g_panel_message_expiry[kPanelMessageStructureDamage] ==
        (uint16_t)(0x7f28 + 10));
  g_flight.damaged_systems_flags = 0x0080;
  FlightModelUpdateDamage();
  CHECK(g_flight.fuel == 20);
  CHECK((g_flight.player_state_flags & kPlayerStateSupercruise) == 0);
  // On fire the message is EJECT, and the low byte left over is the number of
  // the alarm sound, 0x1b (424f, 4246).
  CHECK(g_panel_message_expiry[kPanelMessageEject] == (uint16_t)(0x7f1b + 10));
  // Other damage leaks no fuel (4214..421d).
  g_flight.damaged_systems_flags = 0x0002;
  FlightModelUpdateDamage();
  CHECK(g_flight.fuel == 20);
}

// The war zone is a square from -32768 to 32767 on both axes. Positions beyond
// it do not fit in 16 bits, so a third byte is kept. A port that forgets that
// byte lets the pilot fly off one edge and come in at the other.
//
// Conformance oracle: @@UpdateWarZoneFlag (flight.inc 5244..525f), which
// compares bit 16 of the 24-bit position with bit 15.
static void CheckWarZoneFlag(void) {
  // The south-east corner, still inside.
  memset(&g_flight, 0, sizeof(g_flight));
  g_player.position.x.i = 0x7fff;
  g_player.position.z.i = (int16_t)0x8000;
  g_flight.position_z_top = 0xff;
  FlightModelUpdateWarZoneFlag();
  CHECK((g_flight.player_state_flags & kPlayerStateOutOfWarZone) == 0);

  // One unit further east.
  g_player.position.x.i = (int16_t)0x8000;
  g_flight.position_x_top = 0;
  FlightModelUpdateWarZoneFlag();
  CHECK((g_flight.player_state_flags & kPlayerStateOutOfWarZone) != 0);

  // The same 16 bits with the other top byte are the west edge, which is
  // inside.
  g_flight.position_x_top = 0xff;
  FlightModelUpdateWarZoneFlag();
  CHECK((g_flight.player_state_flags & kPlayerStateOutOfWarZone) == 0);

  // One unit south of the south-west corner.
  g_player.position.z.i = 0x7fff;
  g_flight.position_z_top = 0xff;
  FlightModelUpdateWarZoneFlag();
  CHECK((g_flight.player_state_flags & kPlayerStateOutOfWarZone) != 0);

  // Only this one flag changes, whether it is set or cleared (5251).
  g_flight.player_state_flags =
      (uint8_t)(kPlayerStateSupercruise | kPlayerStateLevelWings);
  FlightModelUpdateWarZoneFlag();
  CHECK(g_flight.player_state_flags ==
        (uint8_t)(kPlayerStateOutOfWarZone | kPlayerStateSupercruise |
                  kPlayerStateLevelWings));
  g_player.position.z.i = (int16_t)0x8000;
  FlightModelUpdateWarZoneFlag();
  CHECK(g_flight.player_state_flags ==
        (uint8_t)(kPlayerStateSupercruise | kPlayerStateLevelWings));
}

// The G-load moves towards its target by two tenths in this frame. But from a
// very low value it moves away from it, because the original works in signed
// bytes and the difference overflows. Here the target is 10 (1 G), so -5
// becomes -3, and -120 becomes -122.
//
// Conformance: @@RateLimitGLoad (flight.inc 5051..506b), worked by hand. The
// target on the ground below an airspeed of 0x230 is set at 504f.
static void CheckGLoadRateLimit(void) {
  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.altitude = kFlightModelGroundAltitude;
  g_flight.airspeed = 0x0100;
  g_flight.load_factor = -5;
  g_frame_delta = 0x0200;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.load_factor == -3);

  SeedOriginalVector(&g_flight, &g_flight_controls, 0, 0);
  g_flight.altitude = kFlightModelGroundAltitude;
  g_flight.airspeed = 0x0100;
  g_flight.load_factor = -120;
  g_frame_delta = 0x0200;
  g_game_tick_periods_elapsed = 0;
  FlightModelStep();
  CHECK(g_flight.load_factor == -122);
}

// SarI32_8 divides by 256 and rounds down, for negative numbers too. Its fast
// version and its plain reference version must agree. Expected values follow
// from the original's byte moves (render3d.inc c0e9..c0f1).
static void CheckSarI32_8Reference(void) {
  static const uint32_t bits[] = {0, 0x12345678UL, 0x7fffffffUL,
                                 0x80000000UL, 0xfffffe00UL, 0xffffffffUL};
  static const uint32_t expected[] = {0, 0x00123456UL, 0x007fffffUL,
                                     0xff800000UL, 0xfffffffeUL, 0xffffffffUL};
  uint16_t index;
  for (index = 0; index < sizeof(bits) / sizeof(bits[0]); ++index) {
    CHECK((uint32_t)SarI32_8(bits[index]) == expected[index]);
    CHECK((uint32_t)SarI32_8Reference(bits[index]) == expected[index]);
  }
}

int main(void) {
  CheckSarI32_8Reference();
  CheckOriginalTransitions();
  CheckThrottleSaturation();
  CheckInitialControlState();
  CheckDiscreteFlightControls();
  CheckAutopilotAndLevelWings();
  CheckControlSurfaceWarnings();
  CheckBrakeAndFlapDrag();
  CheckFlapStallBenefit();
  CheckSupercruiseRamp();
  CheckKeyboardAxes();
  CheckControlDamping();
  CheckMouseControls();
  CheckStickControls();
  CheckFuelExhaustion();
  CheckDamageEffects();
  CheckWarZoneFlag();
  CheckGLoadRateLimit();
  if (failures != 0) {
    return 1;
  }
  puts("retal-c player tests passed");
  return 0;
}
