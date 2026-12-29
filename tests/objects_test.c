// objects_test.c: The scene (s_objects.c): loading a mission's objects, the
// enemy fighters it creates and how they attack and fall, the search tree, and
// the check of a mission's objective.
//
// Expected values come from the original's instructions and tables, cited above
// each test.

#include "s_objects.h"

#include <stdio.h>
#include <string.h>

#include "a_catalogue.h"
#include "m_math.h"
#include "m_segments.h"
#include "m_value.h"
#include "r_render3d.h"
#include "scene_fixture.h"
#include "s_combat.h"
#include "s_entity.h"
#include "s_mission.h"
#include "s_player.h"
#include "s_local.h"
#include "s_sortie.h"

static uint16_t GroupLength(uint8_t group) {
  EntityPtr node = g_scene.groups[group].entity_list;
  uint16_t length = 0;

  while (node != 0) {
    ++length;
    node = node->next;
  }
  return length;
}

static unsigned failures;
// The combat code looks for targets in the lists made for drawing, so the
// fixture provides them. Nothing is drawn here.
static SceneFixture fixture;
static uint8_t empty_container[2];

#define CHECK(condition)                                               \
  do {                                                                 \
    if (!(condition)) {                                                \
      printf("objects test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                      \
    }                                                                  \
  } while (0)

// Appends to a container a model of which only the object class and the
// strength matter.
static uint16_t AddBlob(uint8_t *container, uint16_t cursor,
                        uint16_t object_class, int16_t strength) {
  uint8_t *blob;

  StoreLe16(container + cursor, kModelDescriptorSize);
  blob = container + cursor + 2;
  memset(blob, 0, kModelDescriptorSize);
  StoreLe16(blob + 0x1c, object_class);
  StoreLe16(blob + 0x20, (uint16_t)strength);
  return (uint16_t)(cursor + 2 + kModelDescriptorSize);
}

static void EndContainer(uint8_t *container, uint16_t cursor) {
  StoreLe16(container + cursor, 0);
}

static void ConfigureResources(uint8_t *base, uint16_t base_length,
                               uint8_t *ground, uint16_t ground_length,
                               uint8_t *variant, uint16_t variant_length,
                               uint8_t *wreck, uint16_t wreck_length) {
  GeometryView views[4];

  views[0].bytes = base;
  views[0].length = base_length;
  views[1].bytes = ground;
  views[1].length = ground_length;
  views[2].bytes = variant != 0 ? variant : empty_container;
  views[2].length = variant != 0 ? variant_length : 2;
  views[3].bytes = wreck != 0 ? wreck : empty_container;
  views[3].length = wreck != 0 ? wreck_length : 2;
  SceneFixtureConfigure(&fixture, &views[0], &views[1], &views[2], &views[3]);
}

// Appends an object to a mission's data: its type and position, X and Z with
// the sign bit inverted as mission data have it.
static uint16_t AddGroundRecord(uint8_t *stream, uint16_t cursor, uint8_t type,
                                int16_t x, int16_t y, int16_t z) {
  stream[cursor++] = type;
  StoreLe16(stream + cursor, (uint16_t)x ^ 0x8000);
  StoreLe16(stream + cursor + 2, (uint16_t)y);
  StoreLe16(stream + cursor + 4, (uint16_t)z ^ 0x8000);
  return (uint16_t)(cursor + 6);
}

// A mission's data become entities of the right kind, in the right place and
// list. Then one is destroyed and becomes a wreck.
//
// Behavior coverage: scene.inc 431a..4602, and the original's tables
// (4603..46a3 and 4dec..4e81). It covers the order of the records, coordinates
// with and without the inverted sign bit, the sizes allocated, and that a new
// entity goes to the head of its list.
static void CheckSceneLoad(void) {
  uint8_t base[192];
  uint8_t ground[96];
  uint8_t variant[48];
  uint8_t wreck[48];
  uint8_t mission[64];
  SceneLoadInputs inputs = {0};
  EntityPtr entity;
  uint16_t cursor;
  uint8_t index;

  memset(base, 0, sizeof(base));
  cursor = 0;
  for (index = 0; index < 5; ++index) {
    cursor =
        AddBlob(base, cursor, index == kSceneCloudBlobIndex ? 0x0050 : index,
                (int16_t)(100 + index));
  }
  EndContainer(base, cursor);

  memset(ground, 0, sizeof(ground));
  cursor = AddBlob(ground, 0, 0x0011, 20);
  cursor = AddBlob(ground, cursor, 0x0052, 30);
  EndContainer(ground, cursor);
  StoreLe16(ground + 2 + 0x1e, 7);
  StoreLe16(ground + 2 + 0x22, (uint16_t)~18u);

  memset(variant, 0, sizeof(variant));
  cursor = AddBlob(variant, 0, 0x0011, 40);
  EndContainer(variant, cursor);

  memset(wreck, 0, sizeof(wreck));
  cursor = AddBlob(wreck, 0, (uint16_t)~18u, -1);
  StoreLe16(wreck + 2 + 0x18, 3);
  EndContainer(wreck, cursor);

  cursor = 0;
  cursor = AddGroundRecord(mission, cursor, 0, 10, -5, -20);
  cursor = AddGroundRecord(mission, cursor, 1, -30, 7, 40);
  mission[cursor++] = 0xff;
  mission[cursor++] = 1;
  StoreLe16(mission + cursor, 100);
  StoreLe16(mission + cursor + 2, (uint16_t)-50);
  StoreLe16(mission + cursor + 4, 200);
  cursor = (uint16_t)(cursor + 6);
  mission[cursor++] = 0xff;
  cursor = AddGroundRecord(mission, cursor, 0, 50, -9, 60);
  mission[cursor++] = 0xff;

  ConfigureResources(base, sizeof(base), ground, sizeof(ground), variant,
                     sizeof(variant), wreck, sizeof(wreck));
  inputs.dispatch = &kMissionObjectDispatch;
  inputs.mission_id = 2;
  inputs.include_variant = 1;
  inputs.variant_section = 1;
  SceneFixtureInitialize(&fixture);
  SceneFixtureStoreMission(&fixture, mission, cursor);
  SceneLoad(&inputs);
  CHECK(g_scene.entity_count == 4);
  // The four entities, and what the one fighter brings along at rank 0: one
  // missile of 0x5c bytes and four decoys of 0x35. Its patrol route lies in the
  // first decoy and takes no space of its own (objects.inc 351b, 3573).
  CHECK(g_scene.arena_used == 0x1100 + 0x5c + 4 * 0x35);
  CHECK(GroupLength(kSceneGroupClouds) == 1);
  CHECK(GroupLength(kSceneGroupStatic) == 2);
  CHECK(GroupLength(kSceneGroupAiFighter) == 1);
  CHECK(g_scene.entity_class_alive[0x0050] == 1);
  CHECK(g_scene.entity_class_alive[0x0011] == 2);
  CHECK(g_scene.entity_class_alive[0x0052] == 1);
  CHECK(g_scene.groups[kSceneGroupClouds].entity_list ==
        g_scene.entities[0].entity);
  CHECK(g_scene.groups[kSceneGroupStatic].entity_list ==
        g_scene.entities[3].entity);
  CHECK(g_scene.entities[3].entity->next == g_scene.entities[1].entity);
  CHECK(g_scene.entities[2].entity->draw_fn == SceneDrawOriented);

  entity = SceneGetEntity(0);
  CHECK(entity->pos.x.i == 100);
  CHECK(entity->pos.y.i == -50);
  CHECK(entity->pos.z.i == 200);
  CHECK(entity->obj_class == 0x0050);
  entity = SceneGetEntity(1);
  CHECK(entity->pos.x.i == 10);
  CHECK(entity->pos.y.i == -5);
  CHECK(entity->pos.z.i == -20);
  entity = SceneGetEntity(2);
  CHECK(entity->pos.x.i == -30);
  CHECK(entity->pos.z.i == 40);
  CHECK(entity->obj_class == 0x0052);
  // Destroying a ground object scores, counts it, puts the wreck's model in its
  // place and gives up the target.
  {
    g_combat.score_delta = 0;
    g_combat.active_target = g_scene.entities[1].entity;
    SceneApplyDamage(g_scene.entities[1].entity,
                     &g_scene.groups[kSceneGroupStatic], 25);
    CHECK(g_combat.active_target == 0);
    CHECK(g_scene.entities[1].group == kSceneGroupWreck);
    CHECK(GroupLength(kSceneGroupWreck) == 1);
    CHECK(GroupLength(kSceneGroupStatic) == 1);
    CHECK(g_scene.groups[kSceneGroupWreck].entity_list ==
          g_scene.entities[1].entity);
    CHECK(SceneGetEntity(1)->hit_points == -1);
    CHECK(SceneGetEntity(1)->pos.y.i == -3);
    CHECK(g_combat.score_delta == 7);
    CHECK(g_scene.entity_class_destroyed[0x0011] == 1);
    CHECK(g_scene.entity_class_alive[0x0011] == 1);
  }

  // Objects of types 3 and 4 belong to the battle and are placed relative to
  // its site. A fighter next to them is not (SpawnOnRandomBattleRoute,
  // 4dd2..4ddc).
  StoreLe16(ground + 2 + 0x1c, 0x0054);
  inputs.dispatch = &kMissionObjectDispatch;
  inputs.mission_id = 4;
  inputs.battle_site_offset_x = 0x0123;
  inputs.battle_site_offset_z = -0x0234;
  SceneLoad(&inputs);
  CHECK(SceneGetEntity(1)->pos.x.i == 10 + 0x0123);
  CHECK(SceneGetEntity(1)->pos.z.i == -20 - 0x0234);
  CHECK(SceneGetEntity(2)->pos.x.i == -30);
  CHECK(SceneGetEntity(2)->pos.z.i == 40);

  // Head to head has no fighters of its own in the mission's data.
  inputs.dispatch = &kMissionObjectDispatch;

  inputs.mission_id = kMissionHeadToHead;
  SceneLoad(&inputs);
  CHECK(GroupLength(kSceneGroupAiFighter) == 1);
}

// A mission's objective: not met, then met, for the kinds of condition that the
// missions use. The score is returned when it is met. What is left in AL is
// checked too, because the debrief reads it.
//
// Conformance: CheckMissionObjectives (objectives.inc 993e..99a1) and the
// scripts at 99a2, 99ac and 99de.
static void CheckMissionObjectiveEvaluator(void) {
  EntityPtr entity;
  uint8_t code = 0;
  uint8_t trailing = 0xff;

  SceneFixtureInitialize(&fixture);
  g_current_mission_id = 1;
  CHECK(!MissionObjectiveEvaluate(&trailing));
  // Not enough destroyed: AL is the number wanted, 2 in ObjectiveScript01
  // (9957..995d).
  CHECK(trailing == 2);
  g_scene.entity_class_destroyed[0x0052] = 2;
  g_current_mission_id = 1;
  code = MissionObjectiveEvaluate(&trailing);
  CHECK(code == 6);
  // Met: AL is the score itself (996a).
  CHECK(trailing == 6);

  g_current_mission_id = 3;

  code = MissionObjectiveEvaluate(0);
  CHECK(code == 7);
  g_scene.entity_class_alive[0x0053] = 1;
  g_current_mission_id = 3;
  CHECK(!MissionObjectiveEvaluate(&trailing));
  // Something is still alive: AL is the low byte of its class (995e..9968).
  CHECK(trailing == 0x53);

  // Mission 8 wants an object destroyed at one particular place.
  entity = (EntityPtr)kSceneEntityPoolStart;
  entity->next = 0;
  entity->obj_class = 0x0008;
  entity->pos.x.i = (int16_t)0xf86c;
  entity->pos.z.i = (int16_t)0xfe68;
  g_scene.destroyed_list = entity;
  g_current_mission_id = 8;
  code = MissionObjectiveEvaluate(0);
  CHECK(code == 14);
  entity->pos.z.i = 0;
  g_current_mission_id = 8;
  CHECK(!MissionObjectiveEvaluate(&trailing));
  // Not that place: AL is the low byte of the Z wanted, 0xfe68 (9972..99a0).
  CHECK(trailing == 0x68);

  // Zulu Alert is met when no fighter of class 0x52 is left (ObjectiveScript98,
  // 9c78; fly.inc f120).
  g_scene.entity_class_alive[0x0052] = 1;
  g_current_mission_id = kMissionZuluAlert;
  CHECK(!MissionObjectiveEvaluate(0));
  g_scene.entity_class_alive[0x0052] = 0;
  g_current_mission_id = kMissionZuluAlert;
  CHECK(MissionObjectiveEvaluate(0) == 20);

  g_current_mission_id = 0;

  // Entry 0 of the table of scripts ends at once, with a score of 0 (9c84).
  CHECK(MissionObjectiveEvaluate(0) == 0);

  // Head to head has the script 99, whose object and place are zero until
  // ShowNextHeadToHeadTarget writes them. Its score is 0 too, so this result is
  // the same met or not. MissionObjectiveMet can tell.
  entity->obj_class = 0x0000;
  entity->pos.x.i = 0;
  entity->pos.z.i = 0;
  g_current_mission_id = 99;
  CHECK(MissionObjectiveEvaluate(0) == 0);
  entity->obj_class = 0x0008;
  g_current_mission_id = 99;
  CHECK(MissionObjectiveEvaluate(0) == 0);
}

// Zulu Alert's scene comes from a table and not from a file: 23 fighters. Each
// gets its missiles, its decoys and four points to patrol. Then the first
// fighter attacks, is shot down and hits the ground.
//
// Behavior coverage: scene.inc 43c7..4469, and InitAiFighterSpawn (objects.inc
// 34f4..3578).
static void CheckZuluAlertTemplate(void) {
  uint8_t base[18 * (kModelDescriptorSize + 2) + 2];
  uint8_t ground[2];
  uint8_t variant[48];
  uint8_t wreck[2];
  uint8_t mission[2] = {0xff, 0};
  SceneLoadInputs inputs = {0};
  EntityPtr entity;
  Vec3 __based(RETAL_SEG3_SEGMENT) * waypoints;
  uint16_t cursor = 0;
  uint8_t index;

  memset(base, 0, sizeof(base));
  // The fighters' missiles take their models from numbers 9 and 11 (combat.inc
  // 37c8, 37d0).
  for (index = 0; index < 18; ++index) {
    cursor = AddBlob(base, cursor, index, 1);
  }
  EndContainer(base, cursor);
  StoreLe16(ground, 0);
  memset(variant, 0, sizeof(variant));
  cursor = AddBlob(variant, 0, 0x0052, 30);
  EndContainer(variant, cursor);
  StoreLe16(wreck, 0);

  ConfigureResources(base, sizeof(base), ground, sizeof(ground), variant,
                     sizeof(variant), wreck, sizeof(wreck));
  inputs.dispatch = &kMissionObjectDispatch;
  inputs.mission_id = kMissionZuluAlert;
  inputs.include_variant = 1;
  inputs.game_tick = 17;
  inputs.pilot_rank = 1;
  SceneFixtureInitialize(&fixture);
  SceneFixtureStoreMission(&fixture, mission, sizeof(mission));
  SceneLoad(&inputs);
  CHECK(g_scene.entity_count == 23);
  CHECK(GroupLength(kSceneGroupAiFighter) == 23);
  CHECK(g_scene.groups[kSceneGroupAiFighter].entity_list ==
        g_scene.entities[22].entity);
  // At rank 1 each fighter brings two missiles, into one pool for all of them
  // (AiMissilesByPlayerRank, objects.inc 351b).
  {
    EntityPtr node = g_scene.ai_missile_pool.free_list;
    uint16_t nodes = 0;

    while (node != 0) {
      ++nodes;
      node = node->next;
    }
    CHECK(nodes == 46);
  }
  // And four decoys, the first of which holds its patrol route (3521..3578).
  CHECK(g_scene.arena_used ==
        (uint16_t)(0x1ae5 - 23 * 0x18 + 46 * 0x5c + 23 * 4 * 0x35));

  entity = SceneGetEntity(0);
  CHECK(entity->pos.x.i == 15616);
  CHECK(entity->pos.y.i == -519);
  CHECK(entity->pos.z.i == -23296);
  CHECK(entity->obj_class == 0x0052);
  CHECK(entity->speed == 0x0fa0);
  CHECK(entity->expiry_tick == 217);
  CHECK(entity->update_fn == kAiFighterPatrol);
  CHECK(FighterView(entity)->decoys_left == 10);
  CHECK(FighterView(entity)->ammo == 2);
  waypoints = (Vec3 __based(RETAL_SEG3_SEGMENT) *)PatrolNav(entity)->wp_base;
  // The patrol goes round four points, 1024 units to the west, north, east and
  // south. The original spoils the first one: its X is overwritten by the link
  // of the decoy in which it lies, here with 0 (3573).
  CHECK(waypoints[0].x == 0);
  CHECK(waypoints[0].y == -1031);
  CHECK(waypoints[0].z == -23296);
  CHECK(waypoints[1].x == 15616);
  CHECK(waypoints[1].y == -519);
  CHECK(waypoints[1].z == -22272);
  CHECK(waypoints[2].x == 16640);
  CHECK(waypoints[2].y == -1031);
  CHECK(waypoints[2].z == -23296);
  CHECK(waypoints[3].x == 15616);
  CHECK(waypoints[3].y == -519);
  CHECK(waypoints[3].z == -24320);
  // In the next fighter's route the link is not 0. It points to the last decoy
  // of the first fighter.
  {
    uint16_t first_ring = PatrolNav(entity)->wp_base;

    // A fighter, its two missiles, its four decoys, and then the next fighter
    // (351b..3578).
    CHECK(first_ring == (uint16_t)((uint16_t)entity + 0x61 + 2 * 0x5c));
    CHECK((uint16_t)SceneGetEntity(1) == (uint16_t)(first_ring + 4 * 0x35));

    waypoints = (Vec3 __based(RETAL_SEG3_SEGMENT) *)PatrolNav(SceneGetEntity(1))
                    ->wp_base;
    CHECK((uint16_t)waypoints[0].x == (uint16_t)(first_ring + 3 * 0x35));
  }

  entity = SceneGetEntity(22);
  CHECK(entity->pos.x.i == 400);
  CHECK(entity->pos.y.i == -819);
  CHECK(entity->pos.z.i == 32670);

  // A fighter does not attack in the first 20 seconds, 2000 ticks, and then
  // decides only when a period of 64 ticks begins. With its aim ready it fires
  // in the next update, and goes back to its patrol. Behavior coverage: fly.inc
  // ed26 and combat.inc 375a..37e2.
  {
    FpVec3 player_position = SceneGetEntity(0)->pos;

    player_position.z.i = (int16_t)((uint16_t)player_position.z.i + 0x0400);
    g_game_tick = 1999;
    g_frame_delta = 0x0100;
    g_current_pilot_rank = 1;
    g_current_theatre = 0;
    g_player_alive_flag = 1;
    g_flight.airspeed = 3200;
    g_flight.player_state_flags = 0;
    g_flight.panel_lamp_flags = 0;
    g_player.position = player_position;
    g_game_tick_periods_elapsed = 0x0040;
    SceneUpdateAiFighters(0);
    CHECK(SceneGetEntity(0)->update_fn == kAiFighterPatrol);
    g_game_tick = 2000;
    g_current_pilot_rank = 1;
    g_current_theatre = 0;
    g_player_alive_flag = 1;
    g_flight.airspeed = 3200;
    g_flight.player_state_flags = 0;
    g_flight.panel_lamp_flags = 0;
    g_player.position = player_position;
    g_game_tick_periods_elapsed = 0x0040;
    SceneUpdateAiFighters(0);
    CHECK(SceneGetEntity(0)->update_fn == kAiFighterAttackRun);
    FighterView(SceneGetEntity(0))->ai_flags |= kAiFlagAimReady;
    g_game_tick = 2001;
    g_current_pilot_rank = 1;
    g_current_theatre = 0;
    g_player_alive_flag = 1;
    g_flight.airspeed = 3200;
    g_flight.player_state_flags = 0;
    g_flight.panel_lamp_flags = 0;
    g_player.position = player_position;
    g_game_tick_periods_elapsed = 0;
    SceneUpdateAiFighters(0);
    CHECK(SceneGetEntity(0)->update_fn == kAiFighterPatrol);
    CHECK(FighterView(SceneGetEntity(0))->ammo == 1);
    CHECK(g_combat.incoming_missile_message != 0);
  }

  // The same, but here the fighter has to take aim itself. It keeps its aim
  // after firing. Only turning more than 90 degrees away or a new attack clears
  // it (38a5, 376e).
  //
  // Conformance: combat.inc 376e..377f, 3814..3846 and 3786..37dd.
  {
    EntityPtr fighter = SceneGetEntity(0);
    EntityVec3Ptr ring = (EntityVec3Ptr)PatrolNav(fighter)->wp_base;
    uint8_t ammo = FighterView(fighter)->ammo;

    _fmemset(&fighter->pos, 0, sizeof(fighter->pos));
    fighter->pos.y.i = -300;
    fighter->pitch_idx = 0;
    fighter->heading_idx = 0;
    fighter->roll_idx = 0;
    SteerView(fighter)->pitch_idx_frac = 0;
    SteerView(fighter)->heading_idx_x32 = 0;
    SteerView(fighter)->roll_idx_frac = 0;
    FighterView(fighter)->ai_flags = 0;
    fighter->update_fn = kAiFighterPatrol;
    for (index = 0; index < 4; ++index) {
      ring[index].x = 0;
      ring[index].y = -301;
      ring[index].z = 8000;
    }
    PatrolNav(fighter)->wp_cur = PatrolNav(fighter)->wp_base;
    memset(&g_player.position, 0, sizeof(g_player.position));
    g_player.position.y.i = -300;
    g_player.position.z.i = 2000;
    g_game_tick = 2048;
    g_frame_delta = 0x0100;
    g_game_tick_periods_elapsed = 0x0040;
    SceneUpdateAiFighters(0);
    CHECK(fighter->update_fn == kAiFighterAttackRun);
    CHECK((FighterView(fighter)->ai_flags & kAiFlagAimReady) != 0);
    CHECK(FighterView(fighter)->ammo == ammo);
    g_game_tick = 2049;
    g_game_tick_periods_elapsed = 0;
    SceneUpdateAiFighters(0);
    CHECK(fighter->update_fn == kAiFighterPatrol);
    CHECK(FighterView(fighter)->ammo == (uint8_t)(ammo - 1));
    CHECK((FighterView(fighter)->ai_flags & kAiFlagAimReady) != 0);
    CHECK(g_scene.ai_missile_pool.active.entity_list != 0);
  }

  // Outside the war zone an attacking fighter goes as fast as it can: 0x1500,
  // less half a mph for each tick of the frame. Behavior coverage:
  // ApplySpeedEnvelope (combat.inc 384a..387f), with the byte of the program
  // that the original reads by mistake taken as 0.
  {
    FpVec3 player_position;
    EntityPtr fighter = SceneGetEntity(0);

    memset(&player_position, 0, sizeof(player_position));
    fighter->pos.y.i = -300;
    fighter->pos.z.i = 1024;
    fighter->speed = 0x0fa0;
    fighter->update_fn = kAiFighterAttackRun;
    FighterView(fighter)->ai_flags &= (uint8_t)~kAiFlagAimReady;
    g_game_tick = 10;
    g_current_pilot_rank = 1;
    g_current_theatre = 0;
    g_player_alive_flag = 1;
    g_flight.airspeed = 3200;
    g_flight.player_state_flags = 0x01;
    g_flight.panel_lamp_flags = 0;
    g_player.position = player_position;
    g_game_tick_periods_elapsed = 0;
    SceneUpdateAiFighters(0);
    CHECK(fighter->speed == 0x14fc);
    CHECK(fighter->update_fn == kAiFighterAttackRun);
  }

  // A fighter that is shot down falls, and is counted as a kill only when it
  // hits the ground. Behavior coverage: ApplyDamageStageCore (collision.inc
  // 98d3..98e4) and combat.inc 3664..36d6.
  {
    FpVec3 player_position;

    memset(&player_position, 0, sizeof(player_position));
    SceneApplyDamage(g_scene.entities[0].entity,
                     &g_scene.groups[kSceneGroupAiFighter], 30);
    CHECK(g_scene.entities[0].crashing == 1);
    CHECK(g_scene.entities[0].group == kSceneGroupAiFighter);
    CHECK(SceneGetEntity(0)->update_fn == kAiFighterShotDown);
    g_game_tick = 18;
    g_frame_delta = 0x0500;
    g_current_pilot_rank = 1;
    g_current_theatre = 0;
    g_player_alive_flag = 1;
    g_flight.airspeed = 3200;
    g_flight.player_state_flags = 0;
    g_flight.panel_lamp_flags = 0;
    g_player.position = player_position;
    g_game_tick_periods_elapsed = 0;
    SceneUpdateAiFighters(0);
    CHECK(g_scene.entities[0].group == kSceneGroupAiFighter);
    CHECK(SceneGetEntity(0)->update_fn == kAiFighterFalling);
    SceneGetEntity(0)->pos.y.i = 0;
    g_combat.mission_kills = 0;
    g_game_tick = 19;
    g_frame_delta = 0;
    g_current_pilot_rank = 1;
    g_current_theatre = 0;
    g_player_alive_flag = 1;
    g_flight.airspeed = 3200;
    g_flight.player_state_flags = 0;
    g_flight.panel_lamp_flags = 0;
    g_player.position = player_position;
    g_game_tick_periods_elapsed = 0;
    SceneUpdateAiFighters(0);
    CHECK(g_scene.entities[0].group == kSceneNoGroup);
    CHECK(g_scene.destroyed_list == g_scene.entities[0].entity);
    CHECK(g_combat.mission_kills == 1);
  }
}

// The shape of the search tree: X decides at the first level, Z at the second
// and so on, on both sides, and equal goes to the low side. This catches a side
// that forgets to change the axis, the two sides swapped, and a tie sent the
// wrong way.
//
// Conformance oracle: InsertEntityIntoSpatialTree (objects.inc 3160..31aa).
static void CheckSpatialTreeShape(void) {
  static const int16_t kX[5] = {0, -10, 10, -10, 0};
  static const int16_t kZ[5] = {0, 20, -20, -20, 0};
  SceneEntityPool pool;
  EntityPtr node[5];
  EntityPtr root = 0;
  EntityPtr carved;
  uint8_t index;

  SceneFixtureInitialize(&fixture);
  memset(&pool, 0, sizeof(pool));
  SceneAllocatePoolNodes(&pool, 5, kSceneOrientedEntitySize);
  // Each new entity goes to the head of the free list, so the list runs from
  // the last one back to the first.
  carved = pool.free_list;
  for (index = 5; index-- != 0;) {
    node[index] = carved;
    carved = carved->next;
  }
  for (index = 0; index < 5; ++index) {
    node[index]->pos.x.i = kX[index];
    node[index]->pos.z.i = kZ[index];
    InsertEntityIntoSpatialTree(&root, node[index]);
  }
  CHECK(root == node[0]);
  // Entity 1 is west of entity 0 and goes low, entity 2 is east and goes high.
  CHECK(node[0]->tree_low == node[1]);
  CHECK(node[0]->tree_high == node[2]);
  // Entity 3 is west too, so it goes under entity 1, where Z decides: low.
  CHECK(node[1]->tree_low == node[3]);
  CHECK(node[1]->tree_high == 0);
  // Entity 4 is where entity 0 is, and a tie goes low. Under entity 1 its Z is
  // lower, and under entity 3 its X is higher.
  CHECK(node[3]->tree_high == node[4]);
  CHECK(node[3]->tree_low == 0);
  CHECK(node[2]->tree_low == 0);
  CHECK(node[2]->tree_high == 0);
}

int main(void) {
  if (!SceneFixtureAllocate(&fixture)) {
    puts("retal-c objects tests: allocation failed");
    return 1;
  }
  CheckSpatialTreeShape();
  CheckSceneLoad();
  CheckZuluAlertTemplate();
  CheckMissionObjectiveEvaluator();
  if (failures != 0) {
    SceneFixtureRelease(&fixture);
    printf("retal-c objects tests: %u failure(s)\n", failures);
    return 1;
  }
  SceneFixtureRelease(&fixture);
  puts("retal-c objects tests passed");
  return 0;
}
