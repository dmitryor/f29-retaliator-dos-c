// combat_test.c: Weapons, targeting, missiles, damage, the player's collisions,
// the SAMs, the scripts that move convoys and tanks, and the head-to-head link
// (s_combat.c, s_objects.c, s_link.c).
//
// Expected values are worked out from the instructions of the original that
// each test cites. "Conformance" marks those. A test labelled
// "characterization" or "port-safety" only pins what this port does. Citations
// without a file name are to combat.inc.
//
// Random numbers matter here, because one draw too many or too few changes
// every later one of the flight. So several tests start from the seed 0x1234,
// which gives 0x5582 and then 0x0d48, and check the seed afterwards.

#include "s_combat.h"

#include <stdio.h>
#include <string.h>

#include "a_catalogue.h"
#include "cockpit.h"
#include "cockpit_stub.h"
#include "m_math.h"
#include "m_segments.h"
#include "m_value.h"
#include "r_render3d.h"
#include "i_serial.h"
#include "scene_fixture.h"
#include "s_armament.h"
#include "s_condition.h"
#include "s_entity.h"
#include "s_link.h"
#include "s_objects.h"
#include "s_player.h"
#include "s_local.h"
#include "s_panelmsg.h"
#include "s_sortie.h"

static unsigned failures;
// One scene serves every test: the data group has no room for a second.
static SceneFixture fixture;
static uint8_t empty_container[2];

#define CHECK(condition)                                              \
  do {                                                                \
    if (!(condition)) {                                               \
      printf("combat test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                     \
    }                                                                 \
  } while (0)

static uint16_t AddBlob(uint8_t *container, uint16_t cursor,
                        uint16_t object_class, int16_t strength) {
  uint8_t *blob;

  StoreLe16(container + cursor, kModelDescriptorSize);
  blob = container + cursor + 2;
  memset(blob, 0, kModelDescriptorSize);
  StoreLe16(blob + 0x12, 16);
  StoreLe16(blob + 0x16, 4);
  StoreLe16(blob + 0x18, 4);
  StoreLe16(blob + 0x1a, 4);
  StoreLe16(blob + 0x1c, object_class);
  StoreLe16(blob + 0x20, (uint16_t)strength);
  return (uint16_t)(cursor + 2 + kModelDescriptorSize);
}

// A scene with 18 models and nothing standing in it. Every model has a strength
// of 50, except the last, which has 25. The tests add what they need with
// AddTarget.
static void BuildScene(void) {
  static uint8_t base[18 * (2 + kModelDescriptorSize) + 2];
  static uint8_t ground[2];
  static const uint8_t mission[] = {0xff, 0, 0xff};
  SceneLoadInputs inputs = {0};
  uint16_t cursor = 0;
  uint8_t index;
  GeometryView views[4];

  memset(base, 0, sizeof(base));
  for (index = 0; index < 18; ++index) {
    cursor = AddBlob(base, cursor, (uint16_t)(0x03e0 + index),
                     index == 17 ? 25 : 50);
  }
  StoreLe16(base + cursor, 0);
  StoreLe16(ground, 0);
  views[0].bytes = base;
  views[0].length = sizeof(base);
  views[1].bytes = ground;
  views[1].length = sizeof(ground);
  views[2].bytes = empty_container;
  views[2].length = sizeof(empty_container);
  views[3] = views[2];
  SceneFixtureConfigure(&fixture, &views[0], &views[1], &views[2], &views[3]);
  inputs.dispatch = &kMissionObjectDispatch;
  inputs.mission_id = 2;
  SceneFixtureInitialize(&fixture);
  SceneFixtureStoreMission(&fixture, mission, sizeof(mission));
  SceneLoad(&inputs);
}

// Adds an object with 50 hit points at a place given as the camera sees it.
static EntityPtr AddTarget(uint16_t obj_class, int16_t view_x, int16_t view_y,
                           int16_t view_z) {
  uint16_t index = g_scene.entity_count++;
  uint16_t byte_index;
  SceneEntityRecord *record = &g_scene.entities[index];
  uint8_t __based(RETAL_SEG3_SEGMENT) * bytes;
  EntityPtr entity;

  memset(record, 0, sizeof(*record));
  record->entity = (EntityPtr)g_scene.arena_used;
  bytes = (uint8_t __based(RETAL_SEG3_SEGMENT) *)(uint16_t)record->entity;
  for (byte_index = 0; byte_index < kEntityFullSize; ++byte_index) {
    bytes[byte_index] = 0;
  }
  g_scene.arena_used = (uint16_t)(g_scene.arena_used + kEntityFullSize);
  entity = record->entity;
  entity->hit_points = 50;
  entity->obj_class = obj_class;
  entity->view.x.i = view_x;
  entity->view.y.i = view_y;
  entity->view.z.i = view_z;
  return record->entity;
}

// Puts all three MFDs into one mode. Damage turns one of them to mode 0.
static void SetMfdModes(uint8_t mode) {
  uint16_t index;

  for (index = 0; index < kMfdCount; ++index) {
    g_mfd_panels[index].mode = mode;
  }
}

static uint16_t WorkingMfds(void) {
  uint16_t index;
  uint16_t count = 0;

  for (index = 0; index < kMfdCount; ++index) {
    count += (g_mfd_panels[index].mode & 0x7f) != 0;
  }
  return count;
}

// What the target search looks at: the objects in view and those the culling
// left out.
static void UseProjection(EntityPtr pass, EntityPtr fail) {
  memset(&g_scene_render, 0, sizeof(g_scene_render));
  g_scene_render.pass_head = pass;
  g_scene_render.fail_head = fail;
}

// Selecting a weapon drops the target lock. A weapon with nothing left cannot
// be selected and changes nothing, and with the weapon system damaged the
// selection stays but the lock is dropped.
static void CheckDirectSelection(void) {
  ArmamentLoadout loadout;

  BuildScene();
  memset(&loadout, 0, sizeof(loadout));
  loadout.weapon_counts[1] = 2;
  CombatInitialize(&loadout, 1, 3, kMissionZuluAlert, 0);
  g_combat.active_target = (EntityPtr)7;
  CombatSelectWeapon(2);
  CHECK(g_combat.selected_weapon == 0);
  CHECK(g_combat.active_target == (EntityPtr)7);
  CombatSelectWeapon(1);
  CHECK(g_combat.selected_weapon == 1);
  CHECK(g_combat.active_target == 0);

  g_combat.active_target = (EntityPtr)7;
  g_flight.damaged_systems_flags = 0x0200;
  CombatSelectWeapon(9);
  CHECK(g_combat.selected_weapon == 1);
  CHECK(g_combat.active_target == 0);
  g_flight.damaged_systems_flags = 0;
  // The weapons display is drawn afresh only for a selection that went through
  // (SetSelectedWeaponPlaySfx, commands.inc 9eb1..9eb5).
  g_repaint_loadout_calls = 0;
  CombatSelectWeapon(9);
  CHECK(g_combat.selected_weapon == 9);
  CHECK(g_repaint_loadout_calls == 1);
  // Cycling with no other weapon loaded comes back to the same one. The lock is
  // dropped but nothing is drawn afresh (commands.inc 9e9e..9ea0).
  g_combat.loadout.weapon_counts[1] = 0;
  g_combat.active_target = (EntityPtr)7;
  g_repaint_loadout_calls = 0;
  CombatCycleWeapon();
  CHECK(g_combat.selected_weapon == 9);
  CHECK(g_combat.active_target == 0);
  CHECK(g_repaint_loadout_calls == 0);
}

// Firing and dropping decoys spend the stores, and stop when no missile, round
// or decoy is free.
static void CheckPoolsAndCounts(void) {
  ArmamentLoadout loadout;
  EntityPtr sam;
  uint8_t index;

  BuildScene();
  ClearLoadout(&loadout);
  loadout.weapon_counts[0] = 9;
  loadout.WeaponPylonLoadoutCounts[0][3] = 9;
  loadout.PylonLoadoutCountsAscii[3] = '9';
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  CombatInitialize(&loadout, 1, 5, kMissionZuluAlert, 0);
  for (index = 0; index < kCombatPlayerMissileCount; ++index) {
    CombatFireSelectedWeapon();
  }
  CHECK(g_combat.loadout.weapon_counts[0] == 1);
  CombatFireSelectedWeapon();
  CHECK(g_combat.loadout.weapon_counts[0] == 1);
  CHECK(g_scene.player_missile_pool.free_list == 0);

  g_combat.selected_weapon = 9;
  for (index = 0; index < kCombatCannonSlotCount; ++index) {
    CombatFireSelectedWeapon();
  }
  CHECK(g_combat.loadout.weapon_counts[kArmamentPodOrCannonSlot] == 1);
  CombatFireSelectedWeapon();
  CHECK(g_combat.loadout.weapon_counts[kArmamentPodOrCannonSlot] == 1);
  // Each release has the weapons display drawn afresh, and the refused shot
  // below does not. Conformance: 3966..396f, 3a55..3a60 and @@DropPlayerDecoy
  // (3e59..3e5b).
  g_repaint_loadout_calls = 0;
  CombatReleaseChaff();
  CombatReleaseFlare();
  CHECK(g_combat.chaff_remaining == 8);
  CHECK(g_combat.flare_remaining == 8);
  CHECK(g_repaint_loadout_calls == 2);
  CombatFireSelectedWeapon();
  CHECK(g_repaint_loadout_calls == 2);

  // All nine chaff clouds are still out when the stores are filled up again.
  // Releasing another one spends it but does not lure the SAM away: with no
  // cloud free, the original looks for missiles that chase nothing (3e3a, 3e98,
  // and ActivatePoolEntity, objects.inc 30fa..310b).
  sam = AddTarget(kEntityClassAmraam, 0, 0, 0);
  MissileNav(sam)->target_node = PlayerEntity();
  for (index = 0; index < kCombatDecoyCount - 1; ++index) {
    CombatReleaseChaff();
  }
  CHECK(g_scene.chaff_pool.free_list == 0);
  CombatRestart(&loadout, 1, 5);
  g_scene.sam_missile_pool.active.entity_list = sam;
  CombatReleaseChaff();
  CHECK(g_combat.chaff_remaining == 8);
  CHECK(g_head_to_head.pending_decoy_command == 2);
  CHECK(MissileNav(sam)->target_node == PlayerEntity());
}

// Each weapon's kind of target, range, speed and lifetime, and what a missile
// has when it leaves the aircraft. Conformance oracle: the weapon tables of
// data_cseg.inc.
static void CheckWeaponTablesAndLaunch(void) {
  static const uint8_t kTargetClass[10] = {0, 0, 0, 0, 0,
                                           1, 3, 1, 1, 2};
  static const uint16_t kLifetime[9] = {400, 240, 225, 250, 150,
                                        400, 425, 900, 920};
  static const uint16_t kMaxRange[10] = {5600, 3120, 2193, 2437, 2333,
                                         2600, 2762, 5850, 10000, 3120};
  static const int16_t kSpeed[9] = {15250, 13875, 12437, 12750, 12250,
                                    10625, 8666, 8125, 12500};
  ArmamentLoadout loadout;
  uint8_t slot;

  BuildScene();
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  for (slot = 0; slot < 10; ++slot) {
    g_combat.selected_weapon = slot;
    CHECK(CombatWeaponTargetKind() == kTargetClass[slot]);
    g_combat.selected_weapon = slot;
    CHECK(CombatWeaponMaxRange() == kMaxRange[slot]);
  }
  for (slot = 0; slot < 9; ++slot) {
    EntityPtr missile;

    ClearLoadout(&loadout);
    loadout.weapon_counts[slot] = 1;
    CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
    // Lifetimes count from the present tick (3a9e, 3aa9).
    g_game_tick = 37;
    g_combat.selected_weapon = slot;
    CombatFireSelectedWeapon();
    missile = g_scene.player_missile_pool.active.entity_list;
    CHECK(missile != 0);
    if (missile != 0) {
      CHECK(missile->speed == kSpeed[slot]);
      CHECK(missile->expiry_tick == (uint16_t)(37 + kLifetime[slot]));
      CHECK(missile->hit_points == 50);
      CHECK(MissileNav(missile)->steer_tick == (uint16_t)(37 + 5));
      CHECK(SteerView(missile)->turn_limit == 0xff);
    }
  }
  ClearLoadout(&loadout);
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_game_tick = 37;
  g_combat.selected_weapon = 9;
  CombatFireSelectedWeapon();
  // A cannon round flies for 110 ticks (1.1 seconds). Firing sets no strength
  // for it: the round has its class and its model from the start of the flight
  // (3924..392d, InitCannonAndExplosionPools 38ae).
  CHECK((((EntityPtr)kSceneCannonRoundEntities)->flags & kCannonRoundReady) ==
        0);
  CHECK(((EntityPtr)kSceneCannonRoundEntities)->expiry_tick == 147);
  CHECK(((EntityPtr)kSceneCannonRoundEntities)->obj_class ==
        kEntityClassCannonRound);
  // A round past its time can be fired again at once, but it still moves and
  // can still hit during that tick. Conformance: TickCannonRounds (3b0a..3b37).
  g_game_tick = 148;
  g_frame_delta = 0x0100;
  g_game_tick_periods_elapsed = 0;
  CombatIntegrate();
  CHECK((((EntityPtr)kSceneCannonRoundEntities)->flags & kCannonRoundReady) !=
        0);
  CHECK(g_scene.cannon_spatial_root == (EntityPtr)kSceneCannonRoundEntities);
  g_game_tick_periods_elapsed = 0;
  CombatIntegrate();
  CHECK(g_scene.cannon_spatial_root == 0);
}

// Which object a weapon locks on to, when a lock is lost, and how a missile
// steers to its target.
//
// Conformance oracle: TickTargetAcquisition and KeyChangeTargetLock
// (collision.inc 9598..966f) and TickMissiles' guidance (3c4a..3cb4).
static void CheckTargetLockAndGuidance(void) {
  Entity before_guidance;
  ArmamentLoadout loadout;
  EntityPtr missile;
  EntityPtr target_0;
  EntityPtr target_1;
  EntityPtr unprojected;
  uint16_t no_lead_roll;
  uint16_t pitch;
  uint16_t heading;
  uint16_t roll;

  BuildScene();
  target_0 = AddTarget(7, 10, 0, 100);
  target_1 = AddTarget(8, -10, 0, 200);
  unprojected = AddTarget(7, 0, 0, 0);
  target_0->next_sibling = target_1;
  ClearLoadout(&loadout);
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_combat.selected_weapon = 5;
  UseProjection(target_0, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == target_1);
  CHECK(g_combat.active_target != unprojected);
  target_1->view.x.i = 200;
  UseProjection(target_0, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == target_1);
  CombatChangeTargetLock();
  CHECK(g_combat.active_target == target_0);
  CombatClearTargetLock();
  CHECK(g_combat.active_target == 0);
  // The change-target key tests the weapon's kind only for air and for the CSW.
  // So with the cannon it finds a ground target, although the cannon loses any
  // lock at the next tick. The CSW leaves the lock as it was.
  // (KeyChangeTargetLock, collision.inc 964b..966f and 95b2..95c7; 9598..959d
  // for the cannon.)
  g_combat.selected_weapon = 9;
  UseProjection(target_0, 0);
  CombatChangeTargetLock();
  CHECK(g_combat.active_target == target_0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == 0);
  g_combat.selected_weapon = 6;
  g_combat.active_target = target_1;
  UseProjection(target_0, 0);
  CombatChangeTargetLock();
  CHECK(g_combat.active_target == target_1);
  g_combat.active_target = 0;
  g_combat.selected_weapon = 5;
  UseProjection(target_0, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == target_0);
  UseProjection(target_1, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == 0);
  UseProjection(target_1, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == 0);

  g_combat.selected_weapon = 5;
  UseProjection(0, target_0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == 0);

  // A ground target with negative hit points cannot be locked, but a fighter
  // that is going down can. The search for air targets looks at a flag that
  // only cannon rounds have, and not at the hit points (collision.inc 95d4,
  // 9619).
  target_0->hit_points = -1;
  target_0->flags = 0;
  UseProjection(target_0, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == 0);
  target_0->obj_class = kEntityClassMig29;
  g_combat.selected_weapon = 4;
  UseProjection(0, target_0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == target_0);

  // The Backwinder fires backwards, so it first searches what is out of view,
  // and then what is in view. The last find wins (collision.inc 960d..966f).
  target_1->obj_class = kEntityClassSu27;
  target_0->view.x.i = 0;
  target_1->view.x.i = 0;
  g_combat.active_target = 0;
  UseProjection(target_1, target_0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == target_1);

  // A fired missile chases the locked target and warns it, and aims a little
  // ahead of a fighter that is moving.
  UseProjection(target_0, 0);
  target_0->view.x.i = 0;
  target_0->view.y.i = 0;
  target_0->view.z.i = 100;
  g_combat.loadout.weapon_counts[0] = 1;
  g_combat.selected_weapon = 0;
  g_combat.active_target = target_0;
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  g_game_tick = 10;
  CombatFireSelectedWeapon();
  CHECK((FighterView(target_0)->ai_flags & kAiFlagMissileInbound) != 0);
  missile = g_scene.player_missile_pool.active.entity_list;
  CHECK(missile != 0);
  if (missile == 0) {
    return;
  }
  CHECK(MissileNav(missile)->target_node == target_0);
  target_0->pos.x.i = missile->pos.x.i;
  target_0->pos.y.i = missile->pos.y.i;
  target_0->pos.z.i = (int16_t)(missile->pos.z.i + 2000);
  before_guidance = *missile;
  target_0->rot.forward.x = 0;
  g_game_tick = 20;
  g_frame_delta = 0x0a00;
  CombatUpdate();
  no_lead_roll = missile->roll_idx;
  *missile = before_guidance;
  target_0->rot.forward.x = 0x7f00;
  CombatUpdate();
  CHECK(missile->roll_idx != no_lead_roll);

  // With nothing in view there is no lock, and the missile must fly straight
  // on. A search through all objects would find one that was never drawn, and
  // send the missile off to it.
  target_0->pos.z.i = 10000;
  ClearLoadout(&loadout);
  loadout.weapon_counts[0] = 1;
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  UseProjection(0, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == 0);
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  CombatFireSelectedWeapon();
  missile = g_scene.player_missile_pool.active.entity_list;
  CHECK(missile != 0);
  if (missile == 0) {
    return;
  }
  CHECK(MissileNav(missile)->target_node == 0);
  pitch = missile->pitch_idx;
  heading = missile->heading_idx;
  roll = missile->roll_idx;
  g_game_tick = 1;
  g_frame_delta = 0x0200;
  CombatUpdate();
  missile = g_scene.player_missile_pool.active.entity_list;
  CHECK(missile != 0);
  if (missile != 0) {
    CHECK(missile->pitch_idx == pitch);
    CHECK(missile->heading_idx == heading);
    CHECK(missile->roll_idx == roll);
  }
}

// An enemy fighter's radar missile from launch to impact, the warning lamps it
// lights, and the damage it leaves behind.
//
// Behavior coverage, following InitAiFighterSpawn (objects.inc 351b..351e,
// 377f..37dc), the player's collisions (fly.inc f0da..f0f2) and
// UpdateDamageEffects (4214..42bc).
static void CheckAiMissilesAndPlayerDamage(void) {
  ArmamentLoadout loadout;
  EntityPtr fighter;
  EntityPtr missile;

  BuildScene();
  // No fighter is spawned here, so the missiles they would bring are added by
  // hand. objects_test.c checks how many each brings.
  SceneAllocatePoolNodes(&g_scene.ai_missile_pool, 2, kSceneOrientedEntitySize);
  fighter = AddTarget(0x0052, 0, 0, 100);
  SceneRecordForEntity(fighter)->group = kSceneGroupAiFighter;
  fighter->pos.y.i = -100;
  fighter->pos.z.i = 1024;
  fighter->speed = 0x0fa0;
  fighter->expiry_tick = 0xffff;
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  ClearLoadout(&loadout);
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_game_tick = 10;
  g_frame_delta = 0;
  g_current_pilot_rank = 1;
  g_current_theatre = 0;
  g_player_alive_flag = 1;
  g_flight.airspeed = 3200;
  g_flight.player_state_flags = 0;
  g_flight.panel_lamp_flags = 0;
  g_game_tick_periods_elapsed = 0;
  CombatUpdateAiFighters(0);
  LaunchAiMissile(fighter, 1);
  missile = g_scene.ai_missile_pool.active.entity_list;
  CHECK(missile != 0);
  if (missile == 0) {
    return;
  }
  // Whatever its model, a missile fired at the player has the speed and the
  // lifetime of the cannon's row in the tables. The radar one looks like weapon
  // 1.
  CHECK(missile->speed == 12750);
  CHECK(missile->expiry_tick == 260);
  CHECK(MissileNav(missile)->steer_tick == 10);
  CHECK(SteerView(missile)->turn_limit == 0xff);
  CHECK(missile->model_desc == g_scene.base_models[9].blob.offset);
  CHECK(MissileNav(missile)->target_node == PlayerEntity());
  // The launch lamp stays on for 80 ticks after the launch, and the lock lamp
  // for 50 ticks after the lock was last seen.
  g_current_mission_id = kMissionZuluAlert;
  g_flight.panel_lamp_flags = 0;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0x10);
  g_game_tick = 89;
  g_current_mission_id = kMissionZuluAlert;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0x10);
  g_game_tick = 90;
  g_current_mission_id = kMissionZuluAlert;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0);
  g_scene.enemy_has_lock = 1;
  g_game_tick = 100;
  g_current_mission_id = kMissionZuluAlert;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0x20);
  g_scene.enemy_has_lock = 0;
  g_game_tick = 149;
  g_current_mission_id = kMissionZuluAlert;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0x20);
  g_game_tick = 150;
  g_current_mission_id = kMissionZuluAlert;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0);
  // They stay out however long the flight lasts. More than 0x8000 ticks after
  // a lamp went out, its time must not look like the future (fly.inc f206 and
  // f21f).
  g_game_tick = 0x7000;
  CombatUpdateThreatLamps();
  g_game_tick = 0xe000;
  CombatUpdateThreatLamps();
  CHECK(g_flight.panel_lamp_flags == 0);
  g_game_tick = 150;

  // The missile hits within 0x28 units (160 feet) of the player on every axis.
  // It uses itself up, costs one random number and does not end the flight. The
  // random word 0x5582 becomes a damage of 0x5500, because an undamaged
  // aircraft takes only some of its low byte (fly.inc f0ad..f0bb,
  // PoolSweptHitVisitor 97a1).
  {
    Vec3 old_pos;

    old_pos.x = g_player.position.x.i;
    old_pos.y = g_player.position.y.i;
    old_pos.z = g_player.position.z.i;
    missile->pos = g_player.position;
    missile->pos.z.i = (int16_t)(g_player.position.z.i + 0x30);
    RebuildSpatialTree(&g_scene.ai_missile_pool.active);
    g_last_random = 0x1234;
    g_flight_exit_event = 0;
    g_collision_disable_flags = 0;
    g_flight.old_pos = old_pos;
    CombatCheckPlayerCollision();
    CHECK(g_scene.ai_missile_pool.active.entity_list != 0);
    CHECK(g_last_random == 0x1234);
    missile->pos.z.i = (int16_t)(g_player.position.z.i + 0x20);
    RebuildSpatialTree(&g_scene.ai_missile_pool.active);
    g_collision_disable_flags = 0;
    g_flight.old_pos = old_pos;
    CombatCheckPlayerCollision();
    CHECK(g_scene.ai_missile_pool.active.entity_list == 0);
    CHECK(g_flight.damaged_systems_flags == 0x5500);
    CHECK(g_combat.explosions[0].active == 1);
    CHECK(g_flight_exit_event == 0);
    CHECK(g_last_random == 0x5582);
  }
  g_flight.damaged_systems_flags = 0;

  // An undamaged aircraft keeps putting off total failure, to 0x600 ticks (15
  // seconds) from now.
  g_flight.damaged_systems_flags = 0;
  g_game_tick = 100;
  g_flight.panel_lamp_flags = 0;
  CombatUpdatePlayerDamage();
  CHECK(g_flight.panel_lamp_flags == 0);
  CHECK(g_combat.total_failure_deadline_tick == 0x0664);

  // Damage that is neither critical nor a fire draws no random number and
  // leaves both timers alone (4214..421d).
  g_flight.damaged_systems_flags = kDamagedSysComms;
  g_last_random = 0x1234;
  g_game_tick = 0x0200;
  g_flight.panel_lamp_flags = 0;
  CombatUpdatePlayerDamage();
  CHECK(g_flight.panel_lamp_flags == 0);
  CHECK(g_last_random == 0x1234);
  CHECK(g_combat.next_hud_glitch_tick == 100);
  CHECK(g_combat.total_failure_deadline_tick == 0x0664);

  // Critical damage makes something happen every so often: a burst at the
  // aircraft, perhaps a FIRE lamp, and a random wait for the next one. The word
  // 0x5582 lights the lower lamp and gives the shortest wait, 10 ticks, doubled
  // because the aircraft is not also on fire (427c..42ad).
  {
    uint8_t cursor = g_combat.explosion_write_cursor;

    // A burst stands on whole units, so these fractions must not reach it
    // (40bc, 40c2, 40c8).
    g_player.position.x.f = 0x1234;
    g_player.position.y.f = 0x5678;
    g_player.position.z.f = 0x9abc;
    g_combat.explosions[cursor].flags = 0xa7;
    g_flight.damaged_systems_flags = kDamagedSysCritical;
    g_flight.panel_lamp_flags = 0;
    CombatUpdatePlayerDamage();
    CHECK(g_flight.panel_lamp_flags == 0x40);
    CHECK(g_last_random == 0x5582);
    CHECK(g_combat.next_hud_glitch_tick == 0x0214);
    CHECK(g_combat.explosions[cursor].active == 1);
    CHECK(g_combat.explosions[cursor].position.y.i == -100);
    CHECK(g_combat.explosions[cursor].position.x.f == 0);
    CHECK(g_combat.explosions[cursor].position.y.f == 0);
    CHECK(g_combat.explosions[cursor].position.z.f == 0);
    CHECK(g_combat.explosions[cursor].flags == 0xa4);
    CHECK(g_combat.explosions[cursor].expiry_tick == 0x0200 + 0x3f);
  }

  // After 15 seconds of critical damage every system fails. The FIRE lamps show
  // only at the next of those bursts (4267..4273, 427a, 428a). By then the
  // aircraft is on fire as well, so the wait is not doubled.
  g_combat.next_hud_glitch_tick = 0x0700;
  g_game_tick = 0x0663;
  g_flight.panel_lamp_flags = 0;
  CombatUpdatePlayerDamage();
  CHECK(g_flight.panel_lamp_flags == 0);
  CHECK((uint8_t)g_flight.damaged_systems_flags == kDamagedSysCritical);
  g_last_random = 0;
  SetMfdModes(1);
  g_game_tick = 0x0664;
  g_flight.panel_lamp_flags = 0;
  CombatUpdatePlayerDamage();
  CHECK(g_flight.panel_lamp_flags == 0);
  CHECK((uint8_t)g_flight.damaged_systems_flags == 0xff);
  CHECK(WorkingMfds() == 2);
  g_game_tick = 0x0700;
  g_flight.panel_lamp_flags = 0;
  CombatUpdatePlayerDamage();
  CHECK(g_flight.panel_lamp_flags == kPanelLampFire);
  CHECK(g_combat.next_hud_glitch_tick ==
        (uint16_t)(0x0700 + (g_last_random & 0x38) + 0x0a));
}

// What ECM and decoys do to an enemy missile, which target is found behind the
// aircraft, and which object a cannon round hits first.
//
// Conformance: InitMissileAtPlayer (3a8a..3a96), the seeker (3c4a..3cae),
// KeyReleaseChaff and KeyReleaseFlare (3e20..3eae), and ScanRootsForSweptHit
// (collision.inc 96af..9787).
static void CheckRankEcmDecoyAndScanOrder(void) {
  ArmamentLoadout loadout;
  EntityPtr first;
  EntityPtr second;
  EntityPtr chaff_decoy;
  EntityPtr fighter;
  EntityPtr behind;
  EntityPtr nearer_static;
  EntityPtr static_target;
  EntityPtr later_fighter;

  ClearLoadout(&loadout);
  // No fighter is spawned here, so its missiles are added by hand.
  // objects_test.c checks the number that the scene load provides.
  BuildScene();
  SceneAllocatePoolNodes(&g_scene.ai_missile_pool, 4, kSceneOrientedEntitySize);
  fighter = AddTarget(0x0052, 0, 0, 100);
  SceneRecordForEntity(fighter)->group = kSceneGroupAiFighter;
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -100;
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_game_tick = 7;
  g_frame_delta = 0;
  g_current_pilot_rank = 1;
  g_current_theatre = 0;
  g_player_alive_flag = 1;
  g_flight.airspeed = 3200;
  g_flight.player_state_flags = 0;
  g_flight.panel_lamp_flags = kPanelLampEcm;
  g_game_tick_periods_elapsed = 0;
  CombatUpdateAiFighters(0);
  // A missile that has flown before starts with no steering left over
  // (3ad8..3add).
  SteerView(g_scene.ai_missile_pool.free_list)->pitch_idx_frac = 0x1234;
  SteerView(g_scene.ai_missile_pool.free_list)->roll_idx_frac = 0x5678;
  LaunchAiMissile(fighter, 1);
  first = g_scene.ai_missile_pool.active.entity_list;
  CHECK(first != 0);
  if (first == 0) {
    return;
  }
  CHECK(SteerView(first)->pitch_idx_frac == 0);
  CHECK(SteerView(first)->roll_idx_frac == 0);
  // With ECM on the missile starts steering 0x14 ticks (0.2 seconds) later and
  // turns half as fast.
  CHECK(MissileNav(first)->steer_tick == (uint16_t)(7 + 0x14));
  CHECK(SteerView(first)->turn_limit == (uint8_t)(0xff >> 1));
  first->obj_class = 0x03e0;
  g_game_tick = 8;
  g_current_pilot_rank = 1;
  g_current_theatre = 0;
  g_player_alive_flag = 1;
  g_flight.airspeed = 3200;
  g_flight.player_state_flags = 0;
  g_flight.panel_lamp_flags = kPanelLampEcm;
  g_game_tick_periods_elapsed = 0;
  CombatUpdateAiFighters(0);
  LaunchAiMissile(fighter, 1);
  second = g_scene.ai_missile_pool.active.entity_list;
  CHECK(second != first);
  second->obj_class = kEntityClassAsraam;
  g_game_tick = 8;
  // A decoy lures one missile, the first in the list that it can. An ASRAAM is
  // not lured by chaff, so the older missile goes after the chaff and the newer
  // one keeps chasing the player until the flare (3e94..3eae).
  //
  // The decoys keep whatever class they had, 0x1234 and 0x5678 here
  // (3e6c..3e94).
  g_scene.chaff_pool.free_list->obj_class = 0x1234;
  g_scene.flare_pool.free_list->obj_class = 0x5678;
  CombatReleaseChaff();
  chaff_decoy = g_scene.chaff_pool.active.entity_list;
  CHECK(chaff_decoy != 0);
  CHECK(chaff_decoy->expiry_tick == (uint16_t)(8 + 0x100));
  CHECK(chaff_decoy->obj_class == 0x1234);
  CHECK(MissileNav(first)->target_node == chaff_decoy);
  CHECK(MissileNav(second)->target_node == PlayerEntity());
  CombatReleaseFlare();
  CHECK(g_scene.flare_pool.active.entity_list->obj_class == 0x5678);
  CHECK(MissileNav(second)->target_node ==
        g_scene.flare_pool.active.entity_list);

  // A missile finds the player through the player's own Entity, which a flight
  // refreshes every frame.
  PlayerEntity()->pos = g_player.position;
  PlayerEntity()->obj_class = 0;
  MissileNav(first)->target_node = PlayerEntity();
  first->pos = g_player.position;
  first->pos.z.i = (int16_t)(g_player.position.z.i - 400);
  first->old_pos.z = first->pos.z.i;
  first->pitch_idx = 0;
  first->heading_idx = 0xfe00;
  // The player is now more than a quarter turn off the missile's course, so it
  // gives up for good.
  MissileNav(first)->steer_tick = 0;
  g_game_tick = 28;
  g_game_tick_periods_elapsed = 0;
  CombatIntegrate();
  CHECK(MissileNav(first)->target_node == 0);

  // An air-to-air missile locks on to a fighter although it stands behind the
  // camera.
  behind = AddTarget(0x0052, 0, 0, -10);
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_combat.selected_weapon = 0;
  UseProjection(behind, 0);
  CombatAcquireTarget();
  CHECK(g_combat.active_target == behind);

  // Several things stand where the cannon round is. The first one found in the
  // static group's tree is hit, and only that one, although a fighter is there
  // too.
  static_target = AddTarget(0x0011, 0, 0, 0);
  nearer_static = AddTarget(0x0011, 0, 0, 0);
  later_fighter = AddTarget(0x0052, 0, 0, 0);
  SceneRecordForEntity(static_target)->group = kSceneGroupStatic;
  SceneRecordForEntity(nearer_static)->group = kSceneGroupStatic;
  SceneRecordForEntity(later_fighter)->group = kSceneGroupAiFighter;
  static_target->next = nearer_static;
  nearer_static->next = 0;
  later_fighter->next = 0;
  static_target->model_desc = g_scene.base_models[0].blob.offset;
  nearer_static->model_desc = g_scene.base_models[0].blob.offset;
  later_fighter->model_desc = g_scene.base_models[0].blob.offset;
  g_scene.groups[kSceneGroupStatic].entity_list = static_target;
  g_scene.groups[kSceneGroupStatic].spatial_root = static_target;
  g_scene.groups[kSceneGroupAiFighter].entity_list = later_fighter;
  g_scene.groups[kSceneGroupAiFighter].spatial_root = later_fighter;
  static_target->pos = g_player.position;
  static_target->pos.x.i = 1;
  static_target->tree_low = nearer_static;
  nearer_static->pos = g_player.position;
  later_fighter->pos = g_player.position;
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_combat.selected_weapon = 9;
  CombatFireSelectedWeapon();
  g_current_mission_id = kMissionZuluAlert;
  CombatResolveHits();
  CHECK(static_target->hit_points == 50);
  CHECK(nearer_static->hit_points == 25);
  CHECK(later_fighter->hit_points == 50);
}

// Flying into something ends the flight, but ramming a fighter only damages the
// aircraft. The object that was rammed is not hurt. Each case also checks how
// many random numbers are drawn.
//
// Conformance: fly.inc f09f..f0f5, with PrepareSweptHitScan (collision.inc
// 9672..96ae) and ScanRootsForSweptHit (96af..9787).
static void CheckPlayerCollisionBlock(void) {
  ArmamentLoadout loadout;
  FpVec3 position;
  Vec3 old_pos;
  EntityPtr obstacle;

  BuildScene();
  ClearLoadout(&loadout);
  memset(&position, 0, sizeof(position));
  memset(&old_pos, 0, sizeof(old_pos));
  position.x.i = 100;
  position.y.i = -200;
  position.z.i = 300;
  old_pos.x = position.x.i;
  old_pos.y = position.y.i;
  old_pos.z = position.z.i;

  obstacle = AddTarget(0x0011, 0, 0, 0);
  SceneRecordForEntity(obstacle)->group = kSceneGroupStatic;
  obstacle->model_desc = g_scene.base_models[0].blob.offset;
  obstacle->pos = position;
  g_scene.groups[kSceneGroupStatic].entity_list = obstacle;
  g_scene.groups[kSceneGroupStatic].spatial_root = obstacle;

  // An object on the ground: the flight ends, no display fails, and one random
  // number is drawn (f0a7 for the object's own damage).
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  SetMfdModes(1);
  g_last_random = 0x1234;
  g_flight_exit_event = 0;
  g_collision_disable_flags = 0;
  g_player.position = position;
  g_flight.old_pos = old_pos;
  CombatCheckPlayerCollision();
  CHECK(g_flight_exit_event == kFlightExitCollision);
  CHECK(g_flight.damaged_systems_flags == 0x5500);
  CHECK(g_last_random == 0x5582);
  CHECK(WorkingMfds() == 3);
  CHECK(obstacle->hit_points == 50);
  CHECK(g_combat.explosions[0].active == 1);
  CHECK(g_combat.explosions[0].position.x.i == 100);
  CHECK(g_combat.explosions[0].position.z.i == 300);

  // A fighter: the flight goes on, but the whole random word is damage and a
  // display always fails, which draws a second number (f0c2..f0d3).
  obstacle->obj_class = 0x0052;
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  SetMfdModes(0x81);
  g_last_random = 0x1234;
  g_flight_exit_event = 0;
  g_collision_disable_flags = 0;
  g_player.position = position;
  g_flight.old_pos = old_pos;
  CombatCheckPlayerCollision();
  CHECK(g_flight_exit_event == 0);
  CHECK(g_flight.damaged_systems_flags == 0x5582);
  CHECK(g_last_random == 0x0d48);
  // The question EJECT, bit 7, stays (42d7).
  CHECK(g_mfd_panels[kMfdLeft].mode == 0x80);
  CHECK(g_mfd_panels[kMfdCenter].mode == 0x81);
  CHECK(g_mfd_panels[kMfdRight].mode == 0x81);

  // Port-safety: with collisions switched off (/N, an option of the port)
  // nothing is hit and nothing is drawn.
  obstacle->obj_class = 0x0011;
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  g_last_random = 0x1234;
  g_flight_exit_event = 0;
  g_collision_disable_flags = kCollisionDisableAll;
  g_player.position = position;
  g_flight.old_pos = old_pos;
  CombatCheckPlayerCollision();
  CHECK(g_flight_exit_event == 0);
  CHECK(g_last_random == 0x1234);
  CHECK(g_flight.damaged_systems_flags == 0);
  g_flight_exit_event = 0;
}

// Of two missiles close enough to hit, the one that comes first in the search
// tree does, and that is not the one launched last. A port that walks the list
// of launches would use up the wrong one.
//
// Conformance: ScanPoolForSweptHit (collision.inc 9788). ActivatePoolEntity
// (objects.inc 30fa) puts the newer missile first in the list and so at the
// tree's root, and the older one below it on the low side, which the search
// visits first.
static void CheckMissilePoolTreeOrder(void) {
  ArmamentLoadout loadout;
  FpVec3 position;
  Vec3 old_pos;
  EntityPtr older;
  EntityPtr newer;

  BuildScene();
  ClearLoadout(&loadout);
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  SceneAllocatePoolNodes(&g_scene.ai_missile_pool, 2, kSceneOrientedEntitySize);
  memset(&position, 0, sizeof(position));
  memset(&old_pos, 0, sizeof(old_pos));

  older = ActivatePoolEntity(&g_scene.ai_missile_pool);
  newer = ActivatePoolEntity(&g_scene.ai_missile_pool);
  CHECK(g_scene.ai_missile_pool.active.entity_list == newer);
  older->pos.x.i = -10;
  newer->pos.x.i = 10;
  older->expiry_tick = 0xffff;
  newer->expiry_tick = 0xffff;
  RebuildSpatialTree(&g_scene.ai_missile_pool.active);
  CHECK(g_scene.ai_missile_pool.active.spatial_root == newer);
  CHECK(newer->tree_low == older);

  g_collision_disable_flags = 0;

  g_player.position = position;
  g_flight.old_pos = old_pos;
  CombatCheckPlayerCollision();
  CHECK(g_scene.ai_missile_pool.active.entity_list == newer);
  CHECK(g_scene.ai_missile_pool.free_list == older);
  g_flight_exit_event = 0;
}

// A missile that cannot turn as far as it wants draws a random number for a
// change of speed that missiles never get. The number must be drawn all the
// same, once every 128 ticks, or every later random number of the flight is
// different.
//
// Conformance: the draw (3d0b) comes before the test of the chance (3d0e). A
// turn within the limit takes @@RaiseTurnLimit and draws nothing (3cf4, 3cf8,
// 3d03).
static void CheckSteeringDrawParity(void) {
  static SceneEntityPool pool;
  EntityPtr entity;
  int16_t speed_before;

  BuildScene();
  memset(&pool, 0, sizeof(pool));
  SceneAllocatePoolNodes(&pool, 1, kSceneOrientedEntitySize);
  entity = pool.free_list;
  entity->speed = 0x1000;

  // The wanted turn, 0x100, is beyond the limit. No 128-tick period has passed,
  // so nothing is drawn.
  SteerView(entity)->turn_limit = 0x10;
  SetSteeringJitter(0, 0, 0);
  g_last_random = 0x1234;
  g_frame_delta = 0x0500;
  CHECK(SteerAndRotateEntity(entity, 0, 0x0100, 4) == 1);
  CHECK(g_last_random == 0x1234);

  // A period has passed: a number is drawn, but with a chance of 0 the speed
  // stays.
  SteerView(entity)->turn_limit = 0x10;
  speed_before = entity->speed;
  SetSteeringJitter(0, 0x0080, 0);
  g_last_random = 0x1234;
  CHECK(SteerAndRotateEntity(entity, 0, 0x0100, 4) == 1);
  CHECK(g_last_random == 0x5582);
  CHECK(entity->speed == speed_before);

  // A turn within the limit raises the limit and draws nothing.
  SteerView(entity)->turn_limit = 0x10;
  SetSteeringJitter(0, 0x0080, 0);
  g_last_random = 0x1234;
  CHECK(SteerAndRotateEntity(entity, 0, 0x0010, 4) == 0);
  CHECK(SteerView(entity)->turn_limit == 0x34);
  CHECK(g_last_random == 0x1234);

  // With a chance of 0x63 the number counts: its high byte 0x55 is below that,
  // and its low byte 0x82 becomes the new turn limit.
  SteerView(entity)->turn_limit = 0x10;
  SetSteeringJitter(0x63, 0x0080, 0);
  g_last_random = 0x1234;
  CHECK(SteerAndRotateEntity(entity, 0, 0x0100, 4) == 1);
  CHECK(SteerView(entity)->turn_limit == 0x82);
}

// A SAM site fires only when four things hold, each tried here on both sides
// where it has a limit: the first 20 seconds are over, a period of 128 ticks
// has just passed, the player is not within 75 units (300 feet) of the ground,
// and the site is near enough. The site itself becomes the missile, so it can
// fire only once.
//
// Conformance: TryLaunchSam (3ef1..3f5e). A signed comparison of the height, a
// copy of the site instead of the site, and the wrong one of two sites would
// all be caught.
static void CheckSamLaunch(void) {
  ArmamentLoadout loadout;
  SceneSpatialGroup *launch;
  EntityPtr near_site;
  EntityPtr far_site;

  BuildScene();
  ClearLoadout(&loadout);
  CombatInitialize(&loadout, 0, 100, kMissionZuluAlert, 0);
  memset(&g_player, 0, sizeof(g_player));
  g_player.position.y.i = -2000;

  // Two sites, 500 units to either side of the player. near_site is first in
  // the list and at the tree's root, but far_site is on the low side below it
  // and so is found first.
  far_site = AddTarget(0x0064, 0, 0, 0);
  near_site = AddTarget(0x0064, 0, 0, 0);
  far_site->pos.x.i = -500;
  near_site->pos.x.i = 500;
  far_site->model_desc = g_scene.base_models[7].blob.offset;
  near_site->model_desc = g_scene.base_models[7].blob.offset;
  SceneRecordForEntity(far_site)->group = kSceneGroupSamLaunch;
  SceneRecordForEntity(near_site)->group = kSceneGroupSamLaunch;
  launch = &g_scene.groups[kSceneGroupSamLaunch];
  far_site->next = 0;
  near_site->next = far_site;
  launch->entity_list = near_site;
  RebuildSpatialTree(launch);
  CHECK(launch->spatial_root == near_site);
  CHECK(near_site->tree_low == far_site);

  g_game_tick = 1999;

  g_current_pilot_rank = 1;

  g_flight.panel_lamp_flags = 0;

  // One tick too early (3ef4).
  g_game_tick_periods_elapsed = 0x0080;
  TryLaunchSam();
  CHECK(g_scene.sam_missile_pool.active.entity_list == 0);
  g_game_tick = 2000;
  g_current_pilot_rank = 1;
  g_flight.panel_lamp_flags = 0;
  // In time, but between two periods (3efa).
  g_game_tick_periods_elapsed = 0x0040;
  TryLaunchSam();
  CHECK(g_scene.sam_missile_pool.active.entity_list == 0);
  // 75 units up is still too low (3f01).
  g_player.position.y.i = -75;
  g_current_pilot_rank = 1;
  g_flight.panel_lamp_flags = 0;
  g_game_tick_periods_elapsed = 0x0080;
  TryLaunchSam();
  CHECK(g_scene.sam_missile_pool.active.entity_list == 0);
  g_player.position.y.i = -76;
  g_current_pilot_rank = 0;
  g_flight.panel_lamp_flags = 0;
  // 76 units up is enough. The lowest rank's sites reach 1024 units, which
  // takes in both, and each rank adds as much again (3f08).
  g_game_tick_periods_elapsed = 0x0080;
  TryLaunchSam();
  CHECK(g_scene.sam_missile_pool.active.entity_list == far_site);

  // The site has left its group's list and tree and is in those of the
  // missiles.
  CHECK(launch->entity_list == near_site);
  CHECK(near_site->next == 0);
  CHECK(launch->spatial_root == near_site);
  CHECK(g_scene.sam_missile_pool.active.spatial_root == far_site);
  CHECK(SceneRecordForEntity(far_site)->group == kSceneNoGroup);
  // It chases the player with the cannon row's lifetime and speed (3f4a), and
  // is announced as radar-guided (3f4d).
  CHECK(MissileNav(far_site)->target_node == PlayerEntity());
  CHECK(far_site->expiry_tick == (uint16_t)(2000 + 250));
  CHECK(far_site->speed == 12750);
  CHECK(far_site->model_desc == g_scene.base_models[7].blob.offset);
  CHECK(g_combat.incoming_missile_message == kIncomingRadarGuided);
  CHECK(g_combat.missile_launch_alert == 1);

  // Only one site fires at a time (3f20), so the other one goes at the next
  // period, and then none is left.
  g_game_tick = 2001;

  g_current_pilot_rank = 0;

  g_flight.panel_lamp_flags = 0;

  // 3f20 aborts the whole walk, so a second edge fires the one remaining
  // site and no more.
  g_game_tick_periods_elapsed = 0x0080;
  TryLaunchSam();
  CHECK(g_scene.sam_missile_pool.active.entity_list == near_site);
  CHECK(launch->entity_list == 0);
  CHECK(launch->spatial_root == 0);
  g_game_tick = 2002;
  g_current_pilot_rank = 0;
  g_flight.panel_lamp_flags = 0;
  g_game_tick_periods_elapsed = 0x0080;
  TryLaunchSam();
  CHECK(g_scene.sam_missile_pool.active.entity_list == near_site);
}

// Appends one object to a scene file: its type and its place.
static uint16_t AddGroundRecord(uint8_t *stream, uint16_t cursor, uint8_t type,
                                int16_t x, int16_t y, int16_t z) {
  stream[cursor++] = type;
  StoreLe16(stream + cursor, (uint16_t)x ^ 0x8000);
  StoreLe16(stream + cursor + 2, (uint16_t)y);
  StoreLe16(stream + cursor + 4, (uint16_t)z ^ 0x8000);
  return (uint16_t)(cursor + 6);
}

// Destroying an object turns it into its wreck, and damage beyond its strength
// carries over to the wreck. The original adds the two and repeats while the
// sum does not wrap past 16 bits. So a hit that kills exactly, with nothing
// left over, goes round 6554 times and leaves the wreck with an odd 4 hit
// points.
//
// The wreck's strength is 10. With 10 hit points and a damage of 10 the sum
// wraps at 65540 - 65536 = 4. With a damage of 20 the -10 left over cancels the
// wreck's 10 at once, for 0.
//
// Conformance: ApplyDamageStageCore (collision.inc 9845..98a7). It keeps to the
// hit model on every pass (9845) and repeats while the addition at 98a4 does
// not carry.
static void CheckDamageStageCarry(void) {
  uint8_t base[192];
  uint8_t ground[96];
  uint8_t wreck[48];
  uint8_t mission[16];
  SceneLoadInputs inputs = {0};
  GeometryView views[4];
  uint16_t cursor;
  uint8_t index;

  memset(base, 0, sizeof(base));
  cursor = 0;
  for (index = 0; index < 5; ++index) {
    cursor = AddBlob(base, cursor, index, 1);
  }
  StoreLe16(base + cursor, 0);

  memset(ground, 0, sizeof(ground));
  cursor = AddBlob(ground, 0, 0x0011, 10);
  StoreLe16(ground + 2 + 0x22, (uint16_t)~1u);
  StoreLe16(ground + cursor, 0);

  memset(wreck, 0, sizeof(wreck));
  cursor = AddBlob(wreck, 0, (uint16_t)~1u, 10);
  StoreLe16(wreck + cursor, 0);

  cursor = 0;
  cursor = AddGroundRecord(mission, cursor, 0, 10, -5, -20);
  cursor = AddGroundRecord(mission, cursor, 0, 20, -5, -20);
  mission[cursor++] = 0xff;
  mission[cursor++] = 0;

  views[0].bytes = base;
  views[0].length = sizeof(base);
  views[1].bytes = ground;
  views[1].length = sizeof(ground);
  views[2].bytes = empty_container;
  views[2].length = sizeof(empty_container);
  views[3].bytes = wreck;
  views[3].length = sizeof(wreck);
  SceneFixtureConfigure(&fixture, &views[0], &views[1], &views[2], &views[3]);
  inputs.dispatch = &kMissionObjectDispatch;
  inputs.mission_id = 2;
  SceneFixtureInitialize(&fixture);
  SceneFixtureStoreMission(&fixture, mission, cursor);
  SceneLoad(&inputs);
  CHECK(g_scene.entity_count == 2);
  CHECK(SceneGetEntity(0)->hit_points == 10);
  SceneApplyDamage(g_scene.entities[0].entity,
                   &g_scene.groups[kSceneGroupStatic], 10);
  CHECK(g_scene.entities[0].group == kSceneGroupWreck);
  CHECK(SceneGetEntity(0)->hit_points == 4);
  SceneApplyDamage(g_scene.entities[1].entity,
                   &g_scene.groups[kSceneGroupStatic], 20);
  CHECK(g_scene.entities[1].group == kSceneGroupWreck);
  CHECK(SceneGetEntity(1)->hit_points == 0);
  CHECK(g_scene.groups[kSceneGroupWreck].spatial_root ==
        g_scene.entities[1].entity);
  // A wreck can be hit again. Then it is gone for good, and the wrecks' tree is
  // built again without it (MoveDestroyedEntity, collision.inc 98f2..992f, and
  // 981c..9821).
  SceneApplyDamage(g_scene.entities[1].entity,
                   &g_scene.groups[kSceneGroupWreck], 1);
  CHECK(g_scene.entities[1].group == kSceneNoGroup);
  // The first one is still a wreck.
  CHECK(g_scene.groups[kSceneGroupWreck].entity_list ==
        g_scene.entities[0].entity);
  CHECK(g_scene.groups[kSceneGroupWreck].spatial_root ==
        g_scene.entities[0].entity);
  CHECK(g_scene.destroyed_list == g_scene.entities[1].entity);
  CHECK(g_scene.entity_class_destroyed[0x0011] == 3);
  CHECK(g_scene.entity_class_alive[0x0011] == 0xff);
}

static FpVec3 anim_player_position;

// Adds an Entity that runs `script` to a group. Its home is where it stands, as
// InstallAnimScript has it (scene.inc 4dac..4dc6).
static EntityPtr AddAnimNode(uint8_t group, uint16_t script, int16_t x,
                             int16_t z) {
  EntityPtr entity = AddTarget(0, 0, 0, 0);
  SceneSpatialGroup *chain = &g_scene.groups[group];

  g_scene.entities[g_scene.entity_count - 1].group = group;
  entity->hit_points = 0;
  entity->pos.x.i = x;
  entity->pos.z.i = z;
  entity->update_fn = script;
  AnimView(entity)->home_x = x;
  AnimView(entity)->home_z = z;
  AnimView(entity)->anim_dest = z;
  if (chain->entity_list == 0) {
    chain->entity_list = entity;
  } else {
    EntityPtr tail = chain->entity_list;

    while (tail->next != 0) {
      tail = tail->next;
    }
    tail->next = entity;
  }
  return entity;
}

static void UseAnimScene(void) {
  SceneFixtureInitialize(&fixture);
  memset(&g_combat, 0, sizeof(g_combat));
  g_combat.area_damage_write = AreaDamageRingStart();
  g_combat.area_damage_read = g_combat.area_damage_write;
  memset(&anim_player_position, 0, sizeof(anim_player_position));
}

// A script can tell its vehicle to wait, in steps of four ticks. It stands
// still until exactly that tick, and then goes on with the script.
//
// Conformance: scene.inc 4898..48a2 for the wait, 46f9..46ff for standing still
// (speed byte 0x80), 4737..4741 for the comparison and 4839..4841 for going
// home. The script is the end of FriendlyTankBattleRoute5 (4c6c): anim_wait 13,
// anim_speed 5, anim_return_home.
static void CheckAnimWaitDwell(void) {
  EntityPtr node;

  UseAnimScene();
  node = AddAnimNode(kSceneGroupTrain, 0x4c6c, 700, -300);
  g_game_tick = 1000;
  g_frame_delta = 0x0200;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK((uint8_t)((uint16_t)node->speed >> 8) == 0x80);
  CHECK(node->expiry_tick == (uint16_t)(1000 + 13 * 4));
  CHECK(AnimView(node)->anim_pc == 3);
  CHECK(node->pos.x.i == 700 && node->pos.z.i == -300);

  g_game_tick = 1051;

  // One tick too early: nothing happens.
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(AnimView(node)->anim_pc == 3);
  CHECK(node->pos.x.bits == 0x02bc0000ul);

  g_game_tick = 1052;

  // The wait is over. The vehicle takes up its speed, is sent home, where it
  // already is, and so begins the script again with its wait. All of that is
  // one frame, and it has not moved.
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK((uint16_t)node->speed == 0x8005);
  CHECK(AnimView(node)->anim_pc == 3);
  CHECK(node->expiry_tick == (uint16_t)(1052 + 13 * 4));
  CHECK(node->pos.x.bits == 0x02bc0000ul);
}

// A script's turn adds to the heading and wraps at a full circle, and the
// vehicle is drawn turned at once.
//
// Conformance: scene.inc 472b..4736, which keeps 11 bits of the sum, and 48b1,
// which builds the rotation again. The script is FriendlyTankBattleRoute3 from
// 4a6c: anim_rotate 0xaa, anim_timed 6, 14.
static void CheckAnimRotateMask(void) {
  EntityPtr node;
  Mat3 expected;

  UseAnimScene();
  node = AddAnimNode(kSceneGroupTrain, 0x4a6c, 0, 0);
  node->heading_idx = 0x07ff;
  g_game_tick = 10;
  g_frame_delta = 0x0200;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(node->heading_idx == 0x00a9);
  CHECK(node->expiry_tick == (uint16_t)(10 + 14 * 4));
  CHECK((uint8_t)((uint16_t)node->speed >> 8) == 6);
  CHECK(AnimView(node)->anim_pc == 6);
  BuildEntityRotationMatrix(&expected, node->pitch_idx, node->heading_idx,
                            node->roll_idx);
  CHECK(expected.forward.x != 0 || expected.forward.z != 0);
  CHECK(_fmemcmp(&expected, &node->rot, sizeof(expected)) == 0);
}

// When the first vehicle of a convoy starts its script again, every vehicle
// behind it with the same script goes home too, and nobody in the group moves
// in that frame. The search tree is still built again.
//
// Conformance: scene.inc 46bf..46f6 and 4809..4838. ConvoyRouteHeat begins with
// that reset (496a), ConvoyRouteLimelight does not (4d0b).
static void CheckAnimResetPosShortCircuit(void) {
  EntityPtr first;
  EntityPtr other;
  EntityPtr third;

  UseAnimScene();
  first = AddAnimNode(kSceneGroupEnemyArmor, kConvoyRouteHeat, 100, 200);
  other = AddAnimNode(kSceneGroupEnemyArmor, kConvoyRouteLimelight, 300, 400);
  third = AddAnimNode(kSceneGroupEnemyArmor, kConvoyRouteHeat, 500, 600);
  first->pos.x.i = 111;
  first->pos.x.f = 0x8000;
  third->pos.z.i = 666;
  third->pos.z.f = 0x4000;
  AnimView(third)->anim_pc = 8;
  g_game_tick = 50;
  g_frame_delta = 0x0200;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(first->pos.x.i == 100 && first->pos.x.f == 0);
  CHECK(AnimView(first)->anim_pc == 1);
  CHECK(third->pos.z.i == 600 && third->pos.z.f == 0);
  CHECK(AnimView(third)->anim_pc == 1);
  // Another script: neither sent home nor moved.
  CHECK(other->pos.x.i == 300 && other->pos.z.i == 400);
  CHECK(AnimView(other)->anim_pc == 0);
  CHECK(other->speed == 0);
  CHECK(g_scene.groups[kSceneGroupEnemyArmor].spatial_root == first);
}

// Only the first vehicle of a group can reset it. For a later one the reset
// does nothing and its script goes on. Conformance: scene.inc 46bf..46c5, with
// Smc_AnimGroupResetSpent (481a, 4825).
static void CheckAnimResetPosSpent(void) {
  EntityPtr lead;
  EntityPtr second;

  UseAnimScene();
  lead = AddAnimNode(kSceneGroupTrain, kConvoyRouteLimelight, 0, 0);
  second = AddAnimNode(kSceneGroupTrain, kConvoyRouteHeat, 1000, 2000);
  second->pos.x.i = 1234;
  g_game_tick = 77;
  g_frame_delta = 0x0200;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  // ConvoyRouteLimelight's first two steps: speed 16, then 20304 units east.
  CHECK((uint8_t)lead->speed == 0x10);
  CHECK(AnimView(lead)->anim_pc == 7);
  // ConvoyRouteHeat without its reset: speed 8, then the first place to drive
  // to.
  CHECK(second->pos.x.i != 1000);
  CHECK((uint8_t)second->speed == 8);
  CHECK(AnimView(second)->anim_pc == 8);
  CHECK(second->expiry_tick == 77);
}

// A relative move turns the vehicle towards a point measured from its home and
// sets off in the same frame. Conformance: scene.inc 4843..484f, 4866..4897 and
// 48a3..48b6.
static void CheckAnimMoveRelPose(void) {
  EntityPtr node;

  UseAnimScene();
  node =
      AddAnimNode(kSceneGroupRouteTraffic, kConvoyRouteLimelight, -4000, 2500);
  g_game_tick = 900;
  g_frame_delta = 0x0200;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK((uint16_t)node->speed == 0x0010);
  CHECK(AnimView(node)->anim_pc == 7);
  CHECK(node->expiry_tick == 900);
  CHECK(AnimView(node)->anim_dest == (int16_t)(-4000 + 20304));
  CHECK(node->pos.x.bits > 0xf0600000ul);
  CHECK(node->pos.z.i == 2500);
  CHECK(g_scene.groups[kSceneGroupRouteTraffic].spatial_root == node);
}

// Tanks fire at a player who flies over them, and the bursts near the player
// set two of the player's flags but none of the burst's own. A burst stands on
// whole units.
//
// Conformance: the Rand5 script at 1000 units up (scene.inc 49d0, 4797..47d6;
// combat.inc 4101, 410e, 40b7..40cb). The seed 0x1234 passes the test against
// the height, and the next number places the burst.
static void CheckScriptedPlayerExplosionFlags(void) {
  EntityPtr player = PlayerEntity();

  UseAnimScene();
  AddAnimNode(kSceneGroupTrain, kEnemyTankBattleRoute0, 0, 0);
  g_player.position = anim_player_position;
  g_player.position.y.i = -1000;
  player->pos = g_player.position;
  player->flags = 0;
  g_combat.explosions[0].flags = 0xa7;
  g_last_random = 0x1234;
  g_game_tick = 900;
  g_frame_delta = 0;
  TickAnimatedGroups();
  CHECK(player->flags == 3);
  CHECK(g_combat.explosions[0].flags == 0xa7);
  CHECK(g_combat.explosions[0].position.y.i == -1000);
  CHECK(g_combat.explosions[0].position.x.f == 0);
  CHECK(g_combat.explosions[0].position.y.f == 0);
  CHECK(g_combat.explosions[0].position.z.f == 0);

  // A burst sets the two bits of its size and keeps the slot's other six, 0xa7
  // to 0xa5 here (4123..412a, 40b7..40cb).
  g_player.position.x.f = 0x1234;
  g_player.position.y.f = 0x5678;
  g_player.position.z.f = 0x9abc;
  g_combat.explosions[g_combat.explosion_write_cursor].flags = 0xa7;
  CombatSpawnExplosion(&g_player.position, kBlastSizeCannon);
  CHECK(g_combat.explosions[2].flags == 0xa5);
  CHECK(g_combat.explosions[2].position.x.f == 0);
  CHECK(g_combat.explosions[2].position.y.f == 0);
  CHECK(g_combat.explosions[2].position.z.f == 0);
}

// What a missile does when it hits the ground depends on its class: the ASALM a
// ring of eight explosions, the MRASM a row of seven, and the CSW damage to
// every vehicle within 1000 units, which it hands out one after another.
//
// Conformance: DispatchImpactByClass (3f62..3fb9), the queue (3fcc..4000), one
// entry every 16 ticks (401c..4052), and the offsets of the explosions (4053,
// 406f).
static void CheckImpactByClassAndAreaDamage(void) {
  EntityPtr weapon;
  EntityPtr near_node;
  AreaDamageEntryPtr ring = AreaDamageRingStart();

  UseAnimScene();
  weapon = AddTarget(kEntityClassAsalm, 0, 0, 0);
  weapon->pos.x.f = 0x8000;
  DispatchImpactByClass(weapon, kEntityClassAsalm);
  // Eight explosions into eight slots: the last one pushes out the first, so
  // seven are left (40d4..40f6).
  CHECK(g_combat.explosion_write_cursor == 0);
  CHECK(g_combat.explosion_read_cursor == 1);
  CHECK(g_combat.explosions[7].position.x.i == 141);
  CHECK(g_combat.explosions[7].position.z.i == -141);
  CHECK(g_combat.explosions[7].position.x.f == 0);
  g_combat.explosion_write_cursor = 0;
  g_combat.explosion_read_cursor = 0;
  DispatchImpactByClass(weapon, kEntityClassMrasm);
  CHECK(g_combat.explosion_write_cursor == 7);
  CHECK(g_combat.explosions[0].position.z.i == -600);
  g_combat.explosion_write_cursor = 0;
  g_combat.explosion_read_cursor = 0;
  DispatchImpactByClass(weapon, 0x0060);
  CHECK(g_combat.explosion_write_cursor == 1);

  // A CSW with nothing near: half the ring, and nothing queued.
  g_combat.explosion_write_cursor = 0;
  g_combat.explosion_read_cursor = 0;
  DispatchImpactByClass(weapon, kEntityClassCsw);
  CHECK(g_combat.explosion_write_cursor == 5);
  CHECK(g_combat.explosions[1].position.x.i == 141);
  CHECK(g_combat.explosions[1].position.z.i == 141);
  CHECK(g_combat.area_damage_write == ring);

  // A vehicle within reach is queued, and there is no explosion yet.
  near_node = AddAnimNode(kSceneGroupTrain, kConvoyRouteLimelight, 300, -300);
  RebuildSpatialTree(&g_scene.groups[kSceneGroupTrain]);
  g_combat.explosion_write_cursor = 0;
  g_combat.explosion_read_cursor = 0;
  DispatchImpactByClass(weapon, kEntityClassCsw);
  CHECK(g_combat.explosion_write_cursor == 0);
  CHECK(g_combat.area_damage_write == ring + 1);
  CHECK(ring[0].node == near_node);
  CHECK(ring[0].damage_strength == 210);
  CHECK(ring[0].spatial_group == &g_scene.groups[kSceneGroupTrain]);
  CHECK((near_node->flags & 0x40) != 0);

  // A vehicle already in the queue is not queued again. That counts as nothing
  // found, so the half ring goes off (3fcc, 3fd5).
  DispatchImpactByClass(weapon, kEntityClassCsw);
  CHECK(g_combat.area_damage_write == ring + 1);
  CHECK(g_combat.explosion_write_cursor == 5);

  // The queue moves only when 16 ticks have passed, one vehicle at a time. The
  // vehicle can be queued again from then on.
  g_game_tick_periods_elapsed = 0x0000;
  ApplyQueuedAreaDamage();
  CHECK(g_combat.area_damage_read == ring);
  g_game_tick_periods_elapsed = 0x0010;
  ApplyQueuedAreaDamage();
  CHECK(g_combat.area_damage_read == ring + 1);
  CHECK((near_node->flags & 0x40) == 0);
  CHECK(g_combat.explosion_write_cursor == 6);
  g_game_tick_periods_elapsed = 0x0010;
  ApplyQueuedAreaDamage();
  CHECK(g_combat.area_damage_read == ring + 1);
}

// In a tank battle each side loses tanks to the other by chance, and the chance
// grows with the number of enemies alive: the friendly side's losses go by all
// the enemy tanks, the enemy's by half of the friendly ones.
//
// The chance is compared with a "random" byte that is often not random: when no
// burst is thrown at the player, it is whatever the test of the player's
// distance left behind. The cases below work that byte out and set the number
// of tanks to just survive and just die.
//
// Conformance: scene.inc 478b..4796 for the chance, 479e and 47b0 for the byte,
// 47d9 for the comparison (unsigned, equal survives), 47dd..47ed for the end of
// the tank's step, and collision.inc 98f2..9903 for the counts.
// EnemyTankBattleRoute0 begins with anim_under_friendly_fire, and
// FriendlyTankBattleRoute3 has anim_under_enemy_fire at 4a63.
static void CheckAnimUnderFireAttrition(void) {
  SceneSpatialGroup *group = &g_scene.groups[kSceneGroupEnemyArmor];
  EntityPtr tank;
  EntityPtr behind;

  // The player is 8008 units away, too far for a burst, and the distance leaves
  // the byte 0x40 (64). 128 friendly tanks make a chance of 64, which spares
  // the tank.
  UseAnimScene();
  tank = AddAnimNode(kSceneGroupEnemyArmor, kEnemyTankBattleRoute0, 0, 0);
  behind = AddAnimNode(kSceneGroupEnemyArmor, kEnemyTankBattleRoute0, 0, 0);
  tank->obj_class = kEntityClassEnemyTank;
  g_scene.entity_class_alive[kEntityClassFriendlyTank] = 128;
  g_scene.entity_class_alive[kEntityClassEnemyTank] = 2;
  g_game_tick = 1000;
  g_frame_delta = 0x0200;
  anim_player_position.x.i = 8008;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == tank && tank->next == behind);
  CHECK(AnimView(tank)->anim_pc == 8 && (uint8_t)tank->speed == 10);
  CHECK(g_combat.explosion_write_cursor == 0);

  // 130 make it 65, and both tanks are blown up in one walk through the group.
  // Only the first is of a class that is counted. They are first put back to
  // the start of their scripts.
  AnimView(tank)->anim_pc = 0;
  tank->expiry_tick = 1000;
  tank->speed = 0x0100;
  tank->pos.z.bits = 0;
  AnimView(behind)->anim_pc = 0;
  behind->expiry_tick = 1000;
  behind->speed = 0x0100;
  behind->pos.z.bits = 0;
  g_scene.entity_class_alive[kEntityClassFriendlyTank] = 130;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == 0);
  CHECK(AnimView(tank)->anim_pc == 0 && AnimView(behind)->anim_pc == 0);
  CHECK(g_combat.explosion_write_cursor == 2);
  CHECK(g_scene.entity_class_alive[kEntityClassEnemyTank] == 1);
  CHECK(g_scene.entity_class_destroyed[kEntityClassEnemyTank] == 1);

  // For a friendly tank all the enemy tanks count: 64 spare it and 65 do not.
  UseAnimScene();
  group = &g_scene.groups[kSceneGroupShipAndFriendlyArmor];
  tank = AddAnimNode(kSceneGroupShipAndFriendlyArmor, 0x4a63, 0, 0);
  g_scene.entity_class_alive[kEntityClassEnemyTank] = 64;
  g_game_tick = 1000;
  anim_player_position.x.i = 8008;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == tank);
  CHECK(AnimView(tank)->anim_pc == 4);
  CHECK(tank->expiry_tick == (uint16_t)(1000 + 17 * 4));
  AnimView(tank)->anim_pc = 0;
  tank->expiry_tick = 1000;
  tank->speed = 0;
  g_scene.entity_class_alive[kEntityClassEnemyTank] = 65;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == 0);
  CHECK(g_combat.explosion_write_cursor == 1);

  // The comparison is unsigned: 0xc8 is more than 0x40.
  UseAnimScene();
  tank = AddAnimNode(kSceneGroupShipAndFriendlyArmor, 0x4a63, 0, 0);
  g_scene.entity_class_alive[kEntityClassEnemyTank] = 0xc8;
  g_game_tick = 1000;
  anim_player_position.x.i = 8008;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == 0);

  // The player is near but more than 5000 units up: again no burst, and the
  // byte is the low byte of the player's Y (-6000 is 0xe890, so 0x90). The tank
  // stands at -3000 to be near enough (47b0).
  UseAnimScene();
  tank = AddAnimNode(kSceneGroupShipAndFriendlyArmor, 0x4a63, 0, 0);
  tank->pos.y.i = -3000;
  g_scene.entity_class_alive[kEntityClassEnemyTank] = 0x90;
  g_game_tick = 1000;
  anim_player_position.y.i = -6000;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == tank);
  CHECK(g_combat.explosion_write_cursor == 0);
  AnimView(tank)->anim_pc = 0;
  tank->expiry_tick = 1000;
  tank->speed = 0;
  g_scene.entity_class_alive[kEntityClassEnemyTank] = 0x91;
  g_player.position = anim_player_position;
  TickAnimatedGroups();
  CHECK(group->entity_list == 0);
  CHECK(g_combat.explosion_write_cursor == 1);
}

// A full queue drops its oldest vehicle, which then can never be queued again,
// because its mark stays. The original also clears one bit in a byte that has
// nothing to do with it: usually part of an address in the queue, and near its
// end part of the first pooled Entity.
//
// Conformance: 3ff0..4019, which clears bit 6 of the byte 0x32 past the write
// position (4007), and the layout in objects.inc 105..110: the queue at
// 0x0f8e..0x1006 and the Entities after it.
static void CheckAreaDamageRingFull(void) {
  AreaDamageEntryPtr ring = AreaDamageRingStart();
  EntityPtr weapon;
  EntityPtr first_pooled;
  EntityPtr dropped;
  EntityPtr near_node;

  UseAnimScene();
  first_pooled = AddTarget(0, 0, 0, 0);
  CHECK(first_pooled == (EntityPtr)kAreaDamageRingEnd);
  weapon = AddTarget(kEntityClassCsw, 0, 0, 0);
  dropped = AddTarget(0, 0, 0, 0);
  dropped->flags = 0x40;
  near_node = AddAnimNode(kSceneGroupTrain, kConvoyRouteLimelight, 10, 10);
  RebuildSpatialTree(&g_scene.groups[kSceneGroupTrain]);

  // Nineteen in the queue, so one more fills it.
  ring[0].node = dropped;
  ring[8].node = (EntityPtr)0x1146;
  g_combat.area_damage_write = ring + 19;
  g_combat.area_damage_read = ring;
  DispatchImpactByClass(weapon, kEntityClassCsw);
  CHECK(ring[19].node == near_node);
  CHECK(g_combat.area_damage_write == ring);
  CHECK(g_combat.area_damage_read == ring + 1);
  CHECK(ring[8].node == (EntityPtr)0x1106);
  CHECK((dropped->flags & 0x40) != 0);

  // Here the stray byte is the low byte of the first pooled Entity's view.x.i,
  // at 0x1020.
  near_node->flags = 0;
  first_pooled->view.x.i = 0x00ff;
  g_combat.area_damage_write = ring + 15;
  g_combat.area_damage_read = ring + 16;
  DispatchImpactByClass(weapon, kEntityClassCsw);
  CHECK(g_combat.area_damage_write == ring + 16);
  CHECK(g_combat.area_damage_read == ring + 17);
  CHECK(first_pooled->view.x.i == 0x00bf);
}

// Head to head, the two players race for a common target. Checks the target's
// name and place, the two scores, and one packet sent and received.
//
// Conformance oracle: ShowNextHeadToHeadTarget (comms.inc cfde..d02a) with its
// tables (d0a8..d142), UpdateHeadToHeadScoreDigits (d1db..d1f8), and
// TickHeadToHeadPackets for a packet sent because none had come: 12 bytes, and
// the next one due in 0x64 ticks, one second (ce9f..cea9). Feeding that packet
// back in as the opponent's is a port-safety characterization, not fidelity
// evidence.
static void CheckHeadToHeadTargetsAndPackets(void) {
  ArmamentLoadout loadout;
  EntityPtr player = PlayerEntity();
  EntityPtr peer;
  uint8_t packet[12];
  uint8_t index;

  g_head_to_head.target_set = 0;
  g_head_to_head.target_index = 0;
  ShowNextHeadToHeadTarget();
  CHECK(memcmp(PanelMessagePool + kTargetMessageGridRef, "5C: BRIDG\xc5", 10) ==
        0);
  CHECK(MissionHeadToHeadTargetX() == 0xd350);
  CHECK(MissionHeadToHeadTargetZ() == 0x08f4);
  ShowNextHeadToHeadTarget();
  CHECK(memcmp(PanelMessagePool + kTargetMessageGridRef, "7F: LANDING CRAF\xd4",
               17) == 0);
  CHECK(g_head_to_head.target_index == 2);
  g_head_to_head.target_set = 14;
  g_head_to_head.target_index = 4;
  ShowNextHeadToHeadTarget();
  CHECK(memcmp(PanelMessagePool + kTargetMessageGridRef, "5D: RADAR SIT\xc5",
               14) == 0);

  g_head_to_head.own_hit_tally = 0x0102;
  g_head_to_head.peer_hit_tally = 0x0003;
  UpdateHeadToHeadScoreDigits();
  CHECK(
      memcmp(PanelMessagePool + PanelMsgPtr_Base[kPanelMessageHeadToHeadScore],
             "SCORE: YOU=04 HIM=02", 20) == 0);

  BuildScene();
  memset(&loadout, 0, sizeof(loadout));
  peer = SceneAllocatePeerAircraft(0);
  CombatInitialize(&loadout, 0, 0, kMissionHeadToHead, 2);
  memset(&g_serial_link, 0, sizeof(g_serial_link));
  // Marked busy, so that the bytes stay in the buffer and no serial port is
  // touched.
  g_serial_link.flags = kLinkFlagTxBusy;
  g_head_to_head.packet_send_deadline = 0;
  // Forget the decoys that the tests above dropped (fly.inc ee4f).
  g_head_to_head.pending_decoy_command = 0;
  g_flight_exit_event = 0;
  player->pos.x.i = 0x1234;
  player->pos.y.i = -20;
  player->pos.z.i = -0x0567;
  // The gear is reported from the player Entity's flags, and not from the
  // flight controls, which say the opposite here (comms.inc cee5).
  player->flags = 3;
  g_flight.landing_gear_flags = 0;
  g_game_tick = 5;
  g_current_mission_id = kMissionZuluAlert;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.tx_limit == 0);
  g_current_mission_id = kMissionHeadToHead;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.tx_limit == 12);
  CHECK(g_serial_link.tx_ring[0] == 0x87);
  CHECK((g_serial_link.tx_ring[4] & 0x80) != 0);
  CHECK(g_head_to_head.packet_send_deadline == 5 + 0x64);
  for (index = 0; index < 12; ++index) {
    packet[index] = g_serial_link.tx_ring[index];
    g_serial_link.rx_ring[index] = packet[index];
  }
  CHECK(LoadLe16(packet + 10) == CalculateCRC16(packet, 10));
  g_serial_link.rx_write = 12;
  g_game_tick = 6;
  g_current_mission_id = kMissionHeadToHead;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.rx_read == 12);
  CHECK(peer->pos.x.i == 0x1234);
  CHECK(peer->pos.y.i == -20);
  CHECK(peer->pos.z.i == -0x0567);
  // The reply to a packet has bit 0 of its type clear.
  CHECK(g_serial_link.tx_limit == 24);
  CHECK(g_serial_link.tx_ring[12] == 0x86);

  // The other way round: flags without the gear bit, controls with gear down
  // (comms.inc cee5; commands.inc 9f16).
  player->flags = 2;
  g_flight.landing_gear_flags = kFlightControlExtended;
  g_game_tick = g_head_to_head.packet_send_deadline;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.tx_limit == 36);
  CHECK((g_serial_link.tx_ring[28] & 0x80) == 0);
}

// An empty link with a busy transmitter, so that replies stay in the buffer.
static void ResetSerialLink(void) {
  memset(&g_serial_link, 0, sizeof(g_serial_link));
  g_serial_link.flags = kLinkFlagTxBusy;
}

// Puts a packet from the opponent into the receive buffer: the type, the
// aircraft at X 0x0100, Z 0x0200 with the given altitude and pitch, an object
// of nine bytes if there is one, and the checksum.
static void QueuePeerPacket(uint8_t type, uint16_t altitude, uint8_t pitch,
                            const uint8_t *node) {
  uint8_t packet[21];
  uint8_t length = node != 0 ? 19 : 10;
  uint8_t index;

  memset(packet, 0, sizeof(packet));
  packet[0] = type;
  StoreLe16(packet + 1, 0x0100);
  StoreLe16(packet + 3, altitude);
  StoreLe16(packet + 5, 0x0200);
  packet[7] = pitch;
  if (node != 0) {
    memcpy(packet + 10, node, 9);
  }
  StoreLe16(packet + length, CalculateCRC16(packet, length));
  for (index = 0; index < length + 2; ++index) {
    g_serial_link.rx_ring[g_serial_link.rx_write++] = packet[index];
  }
}

static void ReceivePeerPacket(uint8_t type, uint16_t altitude, uint8_t pitch,
                              const uint8_t *node) {
  QueuePeerPacket(type, altitude, pitch, node);
  TickHeadToHeadPackets();
}

// What the head-to-head link does when packets are lost, repeated or damaged.
// News that must not be lost, such as a death or a hit, is sent until the other
// side repeats it back, and must count only once.
//
// The altitude word carries that news: a value above 0xffec is below the
// ground, so its low byte is a command instead.
//
// Conformance: TickHeadToHeadPackets (comms.inc cc8c..cfb3). Every expected
// value is worked out by hand from the instructions cited, not from the port's
// output.
static void CheckHeadToHeadLinkReliability(void) {
  ArmamentLoadout loadout;
  EntityPtr player = PlayerEntity();
  EntityPtr peer;
  EntityPtr first;
  EntityPtr second;
  uint16_t seed;
  // A hit on this aircraft. Bit 0x20 of the seventh byte has to match our own
  // critical damage, so that the same hit sent twice counts once.
  uint8_t hit[9] = {0, 0, 0, 0, 0, 0, 0x00, 0, 0x80};

  BuildScene();
  memset(&loadout, 0, sizeof(loadout));
  peer = SceneAllocatePeerAircraft(0);
  CombatInitialize(&loadout, 0, 0, kMissionHeadToHead, 2);
  g_current_mission_id = kMissionHeadToHead;
  g_head_to_head.rx_event_opcode = 0;
  g_head_to_head.pending_decoy_command = 0;
  g_flight_exit_event = 0;
  g_flight.panel_lamp_flags = 0;
  g_flight.damaged_systems_flags = 0;
  g_combat.active_target = 0;
  PanelMessagePool[kLivesDigitChar] = '4';
  PanelMessagePool[kPeerLivesDigitChar] = '4';
  g_game_tick = 0x0100;
  g_head_to_head.packet_send_deadline = 0x7000;

  // 0xffec is on the ground and still an altitude. 0xffed is a command, one
  // that means nothing here, so the altitude stays as it was. (The top two bits
  // of the word are flags, both clear: cd6a, cd6f, cf88.)
  ResetSerialLink();
  peer->pos.y.i = -100;
  ReceivePeerPacket(0x86, 0x3fec, 0, 0);
  CHECK(peer->pos.y.i == -20);
  CHECK(peer->pos.x.i == 0x0100);
  CHECK(g_scene.enemy_has_lock == 0);
  ReceivePeerPacket(0x86, 0x3fed, 0, 0);
  CHECK(peer->pos.y.i == -20);
  CHECK(g_flight_exit_event == 0);

  // The opponent died and had two lives: one is left on the panel, the match
  // goes on, and the reply repeats the command back, less 9 (cd81..cdb5,
  // ceb5..ced5).
  ResetSerialLink();
  g_head_to_head.peer_hit = 1;
  ReceivePeerPacket(0x86, 0x3ffc, 0, 0);
  CHECK(PanelMessagePool[kPeerLivesDigitChar] == '1');
  CHECK(g_flight_exit_event == 0);
  CHECK(g_head_to_head.peer_hit == 0);
  CHECK(peer->pos.y.i == -20);
  CHECK(g_serial_link.tx_limit == 12);
  CHECK(g_serial_link.tx_ring[0] == 0x86);
  CHECK(g_serial_link.tx_ring[3] == 0xf3);

  // The opponent died with no life left: we won (0xff). If the opponent landed
  // after the last target instead, we lost (0xfe) (cd8f).
  ResetSerialLink();
  ReceivePeerPacket(0x86, 0x3ffe, 0, 0);
  CHECK(g_flight_exit_event == 0xff);
  g_flight_exit_event = 0;
  ReceivePeerPacket(0x86, 0x3fff, 0, 0);
  CHECK(g_flight_exit_event == 0xfe);

  // Our own death is reported until the opponent repeats it back. The answer
  // must name the lives we have now: an old answer, for three lives, does not
  // count (cdba..cdc4).
  ResetSerialLink();
  PanelMessagePool[kLivesDigitChar] = '2';
  g_flight_exit_event = 0x01;
  ReceivePeerPacket(0x86, 0x3ff2, 0, 0);
  CHECK(g_flight_exit_event == 0x01);
  ReceivePeerPacket(0x86, 0x3ff3, 0, 0);
  CHECK(g_flight_exit_event == 0x81);

  // One command fits in a packet. Our death goes before a flare, the flare goes
  // in the next packet and only once, and after that the altitude goes out
  // again (ceb5..ced5).
  ResetSerialLink();
  g_head_to_head.pending_decoy_command = 1;
  player->pos.y.i = -300;
  g_head_to_head.packet_send_deadline = g_game_tick;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.tx_ring[0] == 0x87);
  CHECK(g_serial_link.tx_ring[3] == 0xfc);
  CHECK(g_head_to_head.pending_decoy_command == 1);
  CHECK(player->pos.y.i == -300);
  g_flight_exit_event = 0;
  g_head_to_head.packet_send_deadline = g_game_tick;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.tx_ring[15] == 0xf8);
  CHECK(g_head_to_head.pending_decoy_command == 0);
  g_head_to_head.packet_send_deadline = g_game_tick;
  TickHeadToHeadPackets();
  // The top two bits are flags (cf64..cf69).
  CHECK((LoadLe16(g_serial_link.tx_ring + 27) & 0x3fff) ==
        ((uint16_t)-300 & 0x3fff));
  PanelMessagePool[kLivesDigitChar] = '4';

  // Stealth is sent by flipping the top bit of the pitch, which otherwise
  // always equals the bit below it. The receiver sees the two differ, puts the
  // pitch right and knows. The packet also says that we have the opponent
  // locked, which lights the lock lamp there (cef0..cef7, cedc..cee8,
  // cd3a..cd57).
  ResetSerialLink();
  player->pitch_idx = 0x0100;
  g_flight.panel_lamp_flags = kPanelLampStealth;
  g_combat.active_target = peer;
  g_head_to_head.packet_send_deadline = g_game_tick;
  TickHeadToHeadPackets();
  CHECK(g_serial_link.tx_ring[7] == 0xa0);
  CHECK((g_serial_link.tx_ring[4] & 0x40) != 0);
  memcpy(g_serial_link.rx_ring, g_serial_link.tx_ring, 12);
  g_serial_link.rx_write = 12;
  TickHeadToHeadPackets();
  CHECK(g_head_to_head.peer_stealth_state == 0xff);
  CHECK(peer->pitch_idx == 0x0100);
  CHECK(g_scene.enemy_has_lock == 1);
  // A dive without stealth: the two bits agree and the pitch stands (cd47).
  ResetSerialLink();
  g_flight.panel_lamp_flags = 0;
  g_combat.active_target = 0;
  ReceivePeerPacket(0x86, 0x3fec, 0xe0, 0);
  CHECK(g_head_to_head.peer_stealth_state == 6);
  CHECK(peer->pitch_idx == 0x0700);
  CHECK(g_scene.enemy_has_lock == 0);

  // A stray byte in front of a packet looks like the start of one. The checksum
  // fails, the search goes on one byte later, and the real packet is found in
  // the same call (cce4..cd03).
  ResetSerialLink();
  peer->pos.x.i = 0;
  g_serial_link.rx_ring[0] = 0x86;
  g_serial_link.rx_write = 1;
  QueuePeerPacket(0x86, 0x3fec, 0, 0);
  TickHeadToHeadPackets();
  CHECK(g_serial_link.rx_read == 13);
  CHECK(peer->pos.x.i == 0x0100);

  // Hits that we report are kept until the opponent answers. An answer frees
  // those already sent and no others, and a packet that is not an answer frees
  // none. What is left is sent again with every packet (cd09..cd2a,
  // cf23..cf37).
  ResetSerialLink();
  first = g_scene.player_missile_pool.free_list;
  second = first->next;
  g_scene.player_missile_pool.free_list = second->next;
  first->next = second;
  second->next = 0;
  first->obj_class = kEntityClassAiaam;
  second->obj_class = kEntityClassAmraam;
  ((EntityBytePtr)first)[0x0c] = 0x80;
  ((EntityBytePtr)second)[0x0c] = 0;
  g_scene.hit_report_list = first;
  ReceivePeerPacket(0x86, 0x3fec, 0, 0);
  CHECK(g_scene.hit_report_list == second);
  CHECK(g_scene.player_missile_pool.free_list == first);
  CHECK(g_serial_link.tx_ring[0] == 0x8e);
  CHECK(g_serial_link.tx_ring[18] == 0x81);
  CHECK(((EntityBytePtr)second)[0x0c] == 0x81);
  ReceivePeerPacket(0x87, 0x3fec, 0, 0);
  CHECK(g_scene.hit_report_list == second);
  ReceivePeerPacket(0x86, 0x3fec, 0, 0);
  CHECK(g_scene.hit_report_list == 0);
  CHECK(g_scene.player_missile_pool.free_list == second);

  // A hit on us counts only if its bit 0x20 matches our own critical damage.
  // The first one sets that damage, so when it arrives again it no longer
  // matches and changes nothing, not even the random numbers. A later hit has
  // the bit set and counts, and so would a copy of it (cdf4..ce14).
  ResetSerialLink();
  ReceivePeerPacket(0x8f, 0x3fec, 0, hit);
  CHECK((g_flight.damaged_systems_flags & 0x20) != 0);
  seed = g_last_random;
  ReceivePeerPacket(0x8f, 0x3fec, 0, hit);
  CHECK(g_last_random == seed);
  hit[6] = 0x20;
  ReceivePeerPacket(0x8f, 0x3fec, 0, hit);
  CHECK(g_last_random != seed);
  seed = g_last_random;
  ReceivePeerPacket(0x8f, 0x3fec, 0, hit);
  CHECK(g_last_random != seed);
}

// Two fighters hit the ground in the same frame while a third is still coming
// down. Both must be taken out of the group and counted, and the third must
// still get its step.
//
// Conformance: 359e, 36bb..36d6, 3612 and collision.inc 98f2..9922. The second
// one keeps its old place in the search tree, which the original does not
// clear.
static void CheckFighterCrashWalk(void) {
  EntityPtr first;
  EntityPtr second;
  EntityPtr survivor;
  SceneSpatialGroup *group;

  BuildScene();
  memset(&g_combat, 0, sizeof(g_combat));
  first = AddTarget(0x11, 0, 0, 0);
  second = AddTarget(0x11, 0, 0, 0);
  survivor = AddTarget(0x11, 0, 0, 0);
  first->next = second;
  second->next = survivor;
  survivor->next = 0;
  first->pos.x.i = 30;
  second->pos.x.i = 20;
  survivor->pos.x.i = 10;
  survivor->pos.z.i = 1;
  survivor->pos.y.i = -100;
  first->update_fn = second->update_fn = kAiFighterFalling;
  survivor->update_fn = kAiFighterShotDown;
  first->tree_low = second;
  second->tree_high = survivor;
  group = &g_scene.groups[kSceneGroupAiFighter];
  group->entity_list = group->spatial_root = first;
  SceneRecordForEntity(first)->group = kSceneGroupAiFighter;
  SceneRecordForEntity(second)->group = kSceneGroupAiFighter;
  SceneRecordForEntity(survivor)->group = kSceneGroupAiFighter;
  g_scene.entity_class_destroyed[0x11] = 0xff;
  g_scene.entity_class_alive[0x11] = 1;
  g_frame_delta = g_game_tick_periods_elapsed = 0;
  g_last_random = 0x1234;
  SceneUpdateAiFighters(0);
  CHECK(group->entity_list == survivor && survivor->next == 0);
  CHECK(group->spatial_root == survivor);
  CHECK(survivor->tree_low == 0 && survivor->tree_high == 0);
  CHECK(survivor->update_fn == kAiFighterFalling);
  CHECK(g_scene.destroyed_list == second && second->next == first);
  CHECK(first->next == 0);
  CHECK(second->tree_low == 0 && second->tree_high == survivor);
  CHECK(SceneRecordForEntity(first)->group == kSceneNoGroup);
  CHECK(SceneRecordForEntity(second)->group == kSceneNoGroup);
  CHECK(g_scene.entity_class_destroyed[0x11] == 1);
  CHECK(g_scene.entity_class_alive[0x11] == 0xff);
  CHECK(g_combat.mission_kills == 2 && g_combat.explosion_write_cursor == 2);
  CHECK(g_combat.explosions[0].position.x.i == 30);
  CHECK(g_combat.explosions[1].position.x.i == 20);
  CHECK(g_last_random == 0x1234);
}

int main(void) {
  if (!SceneFixtureAllocate(&fixture)) {
    puts("retal-c combat tests: allocation failure");
    return 1;
  }
  CheckDirectSelection();
  CheckPoolsAndCounts();
  CheckWeaponTablesAndLaunch();
  CheckTargetLockAndGuidance();
  CheckAiMissilesAndPlayerDamage();
  CheckRankEcmDecoyAndScanOrder();
  CheckPlayerCollisionBlock();
  CheckMissilePoolTreeOrder();
  CheckSteeringDrawParity();
  CheckFighterCrashWalk();
  CheckSamLaunch();
  CheckDamageStageCarry();
  CheckAnimWaitDwell();
  CheckAnimRotateMask();
  CheckAnimResetPosShortCircuit();
  CheckAnimResetPosSpent();
  CheckAnimMoveRelPose();
  CheckAnimUnderFireAttrition();
  CheckScriptedPlayerExplosionFlags();
  CheckImpactByClassAndAreaDamage();
  CheckAreaDamageRingFull();
  CheckHeadToHeadTargetsAndPackets();
  CheckHeadToHeadLinkReliability();
  SceneFixtureRelease(&fixture);
  if (failures != 0) {
    printf("retal-c combat tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c combat tests passed");
  return 0;
}
