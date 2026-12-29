// campaign_test.c: The campaign (c_campaign.c): which missions and bases a
// pilot can choose, how the war moves on, when it ends, and what the debrief
// makes of a flight.
//
// Expected values come from the original's instructions and tables, in
// campaign.inc unless said otherwise.

#include "c_campaign.h"

#include <stdio.h>
#include <string.h>

#include "c_pilot.h"
#include "m_math.h"
#include "s_condition.h"
#include "s_objects.h"
#include "s_sortie.h"

static unsigned failures;
// MissionObjectiveEvaluate reads the scene; this image never loads one.
SceneRuntime g_scene;

#define CHECK(condition)                                                \
  do {                                                                  \
    if (!(condition)) {                                                 \
      printf("campaign test failure at line %u\n", (unsigned)__LINE__); \
      ++failures;                                                       \
    }                                                                   \
  } while (0)

// A pilot is offered the missions of the phase that his rank allows, and also
// those he has already completed. Here mission 9 is completed although it needs
// a higher rank. Conformance oracle: MissionRangesByTheatre (9433..9460) and
// 93f0..9415.
static void CheckMissionFiltering(void) {
  PilotRecord pilot;
  SelectableMissionList missions;
  uint8_t state[kCampaignMissionCount];

  memset(&pilot, 0, sizeof(pilot));
  memset(state, 0, sizeof(state));
  pilot.selected_theatre = 3;
  pilot.rank = 0;
  state[8] = 0x80;
  BuildSelectableMissionList(&pilot, state, &missions);
  CHECK(missions.phase_mission_count == 10);
  CHECK(missions.flown_count == 1);
  CHECK(missions.count == 7);
  CHECK(missions.mission_ids[6] == 9);
}

// Some bases cannot be flown from: they are closed, or belong to the enemy.
// Assembly reference: 711b..7128 and 713b..747a.
static void CheckBaseSelectionMasks(void) {
  CHECK(CampaignBaseCount(0) == 3);
  CHECK(IsBaseUnselectableAtIndex(0, 0));
  CHECK(!IsBaseUnselectableAtIndex(0, 1));
  CHECK(!IsBaseUnselectableAtIndex(0, 2));
  CHECK(!IsBaseUnselectableAtIndex(1, 0));
  CHECK(IsBaseUnselectableAtIndex(1, 1));
  CHECK(!IsBaseUnselectableAtIndex(2, 0));
  CHECK(IsBaseUnselectableAtIndex(2, 1));
  CHECK(!IsBaseUnselectableAtIndex(2, 2));
  CHECK(IsBaseUnselectableAtIndex(2, 3));
  CHECK(!IsBaseUnselectableAtIndex(3, 0));
  CHECK(!IsBaseUnselectableAtIndex(3, 1));
  CHECK(IsBaseUnselectableAtIndex(3, 2));
  CHECK(IsBaseUnselectableAtIndex(3, 3));
  CHECK(IsBaseUnselectableAtIndex(3, 4));
  CHECK(CampaignBaseCount(3) == 5);
  // Conformance: the debrief asks about the base the pilot landed at, as 5 less
  // a count. With a count of 0 it asks about base 5, which no theatre has. The
  // answer must be that it is not closed, so the flight counts as landed
  // (debrief.inc f641..f648).
  CHECK(!IsBaseUnselectableAtIndex(0, 5));
  CHECK(!IsBaseUnselectableAtIndex(3, 5));
  // In theatre 1 a count of 4 means base 1, which is the enemy's: the pilot has
  // defected (f64a).
  CHECK(IsBaseUnselectableAtIndex(1, (uint8_t)(5 - 4)));
}

// The top secret mission and its briefing depend on how the war goes, in three
// steps of five outcomes each. Conformance oracle: 8760..8770 and 888c..88b7.
static void CheckTopSecretMissionSelection(void) {
  CHECK(TopSecretMissionId(2, 0) == 97);
  CHECK(TopSecretMissionId(2, 4) == 97);
  CHECK(TopSecretMissionId(2, 5) == 96);
  CHECK(TopSecretMissionId(2, 9) == 96);
  CHECK(TopSecretMissionId(2, 10) == 95);
  CHECK(TopSecretMissionId(3, 0) == 43);
  CHECK(TopSecretMissionId(3, 5) == 42);
  CHECK(TopSecretMissionId(3, 10) == 41);
  CHECK(TopSecretBriefingForWarOutcome(0) == kTopSecretPreEmptiveStrike);
  CHECK(TopSecretBriefingForWarOutcome(5) == kTopSecretAttrition);
  CHECK(TopSecretBriefingForWarOutcome(10) == kTopSecretCruiseMissile);
}

// When a theatre's campaign is over. The original counts the completed missions
// down from the number needed, and only the last step of the count decides. So
// completing more missions than needed can hide the page, which a plain count
// would show. Conformance oracle: TryShowTheatreMilestonePage (8ec8..8f2b).
static void CheckMilestoneGate(void) {
  PilotRecord pilot;
  uint8_t state[kCampaignMissionCount];

  memset(&pilot, 0, sizeof(pilot));
  memset(state, 0, sizeof(state));
  pilot.selected_theatre = 0;
  CHECK(CampaignMilestoneFor(&pilot, state) == kCampaignMilestoneNone);
  memset(state + 43, 0x80, 10);
  CHECK(CampaignMilestoneFor(&pilot, state) ==
        kCampaignMilestoneArizonaComplete);

  memset(&pilot, 0, sizeof(pilot));
  memset(state, 0, sizeof(state));
  pilot.selected_theatre = 1;
  pilot.campaign_phase[1] = 4;
  state[67] = 0x80;
  CHECK(CampaignMilestoneFor(&pilot, state) ==
        kCampaignMilestonePacificWarOver);

  memset(&pilot, 0, sizeof(pilot));
  memset(state, 0, sizeof(state));
  pilot.selected_theatre = 2;
  pilot.campaign_phase[2] = 6;
  state[94] = 0x80;
  CHECK(CampaignMilestoneFor(&pilot, state) ==
        kCampaignMilestoneMiddleEastWarOver);
  state[95] = 0x80;
  CHECK(CampaignMilestoneFor(&pilot, state) == kCampaignMilestoneNone);
  state[96] = 0x80;
  CHECK(CampaignMilestoneFor(&pilot, state) == kCampaignMilestoneNone);
  memset(state, 0, sizeof(state));
  state[95] = 0x80;
  state[96] = 0x80;
  CHECK(CampaignMilestoneFor(&pilot, state) ==
        kCampaignMilestoneMiddleEastWarOver);

  memset(&pilot, 0, sizeof(pilot));
  memset(state, 0, sizeof(state));
  pilot.selected_theatre = 3;
  pilot.campaign_phase[3] = 6;
  state[40] = 0x80;
  CHECK(CampaignMilestoneFor(&pilot, state) ==
        kCampaignMilestoneEuropeWarEnding);
}

// What the war update page shows: where the tank battle is, the picture of the
// front line, and which of several texts comes next. Conformance oracle:
// 74e0..75f3 and 7627..83d4, copied from the original's data and not from what
// the port draws.
static void CheckWarUpdateTables(void) {
  CampaignWarUpdateMapLayer layer;
  PilotRecord pilot = {0};

  CHECK(LookupTankBattleSite(2, 1, 0)->sector[0] == '8' &&
        LookupTankBattleSite(2, 1, 0)->sector[1] == ('E' | 0x80));
  CHECK(LookupTankBattleSite(3, 6, 14)->sector[0] == '6' &&
        LookupTankBattleSite(3, 6, 14)->sector[1] == ('G' | 0x80));
  CHECK(LookupTankBattleSite(1, 4, 0) == 0);
  CHECK(LookupTankBattleSite(3, 0, 0) == 0);
  CampaignWarUpdateMapLayerFor(1, 0, &layer);
  CHECK(layer.source_offset == 0x4c80 && layer.color0 == 0 &&
        layer.color1 == 0x01 && layer.color2 == 0x0d);
  CampaignWarUpdateMapLayerFor(1, 7, &layer);
  CHECK(layer.source_offset == 0x5880);
  CampaignWarUpdateMapLayerFor(3, 14, &layer);
  CHECK(layer.source_offset == 0x8880 && layer.color0 == 0 &&
        layer.color1 == 0x0d && layer.color2 == 0x0f);
  pilot.campaign_phase[2] = 1;
  pilot.war_outcome[2] = 7;
  pilot.war_outcome_seen[2] = 7;
  g_last_random = 0;
  CampaignUpdateWarUpdateVariant(&pilot, 2);
  CHECK(pilot.war_update_variant[2] == 12 && g_last_random == 75);
  CampaignUpdateWarUpdateVariant(&pilot, 2);
  CHECK(pilot.war_update_variant[2] == 12 && g_last_random == 75);
  pilot.campaign_phase[2] = 2;
  pilot.war_outcome[2] = 8;
  CampaignUpdateWarUpdateVariant(&pilot, 2);
  CHECK(pilot.war_update_variant[2] == 21 && g_last_random == 5700);
  pilot.campaign_phase[2] = 3;
  pilot.war_outcome[2] = 7;
  CampaignUpdateWarUpdateVariant(&pilot, 2);
  CHECK(pilot.war_update_variant[2] == 2 && g_last_random == 34353);
  pilot.campaign_phase[1] = 4;
  CampaignUpdateWarUpdateVariant(&pilot, 1);
  CHECK(pilot.war_update_variant[1] == 4);
}

// At the end of a phase the war gets better, worse or stays as it is. That
// depends on how much of the phase was completed, plus a random number from -32
// to 31. Conformance oracle: 8782..87aa and 747b..74c8.
static void CheckPhaseAdvance(void) {
  SelectableMissionList missions;
  PilotRecord pilot;

  memset(&missions, 0, sizeof(missions));
  missions.count = 4;
  missions.flown_count = 1;
  CHECK(CampaignPhaseCompletionFraction(&missions) == 0x40);
  missions.flown_count = 4;
  CHECK(CampaignPhaseCompletionFraction(&missions) == 0xf0);

  memset(&pilot, 0, sizeof(pilot));
  pilot.war_outcome[2] = 7;
  g_last_random = 0;
  CampaignAdvanceTheatrePhase(&pilot, 2, 0xf0);
  CHECK(pilot.campaign_phase[2] == 1 && pilot.campaign_phase_seen[2] == 0);
  CHECK(pilot.awards == 0x02 && pilot.war_outcome_seen[2] == 7);
  CHECK(pilot.war_outcome[2] == 8 && g_last_random == 75);

  memset(&pilot, 0, sizeof(pilot));
  pilot.campaign_phase[1] = 2;
  pilot.war_outcome[1] = 7;
  g_last_random = 0;
  CampaignAdvanceTheatrePhase(&pilot, 1, 0x90);
  CHECK(pilot.campaign_phase[1] == 3 && pilot.campaign_phase_seen[1] == 2);
  CHECK(pilot.awards == 0x08 && pilot.war_outcome_seen[1] == 7);
  CHECK(pilot.war_outcome[1] == 7 && g_last_random == 75);

  memset(&pilot, 0, sizeof(pilot));
  pilot.war_outcome[3] = 7;
  g_last_random = 1;
  CampaignAdvanceTheatrePhase(&pilot, 3, 0);
  CHECK(pilot.war_outcome[3] == 6 && g_last_random == 150);

  memset(&pilot, 0, sizeof(pilot));
  pilot.war_outcome[2] = 7;
  g_last_random = 156;
  CampaignAdvanceTheatrePhase(&pilot, 2, 0xbf);
  CHECK(pilot.war_outcome[2] == 7 && g_last_random == 11775);
}

// The numbers from which a flight starts: the part of the scene that belongs to
// a mission, the places of the bases, and the site of the tank battle.
// Conformance: scene.inc 4390..43a3 and 43c3..43c6, campaign.inc 75fc..76da,
// and data_cseg.inc ff2c..ff7b.
static void CheckFlightSetupTables(void) {
  AirbasePosition position;
  const TankBattleSite *row;

  CHECK(CampaignMissionVariantSection(3, 1) == 0);
  CHECK(CampaignMissionVariantSection(0, 44) == 0);
  CHECK(CampaignMissionVariantSection(2, 97) == 28);
  // Every number above 0x62 is taken as 0x36, so all head-to-head flights of a
  // theatre have the same part (scene.inc 4399..439b).
  CHECK(CampaignMissionVariantSection(0, kMissionHeadToHead) ==
        CampaignMissionVariantSection(0, 0x36));
  CHECK(CampaignMissionVariantSection(1, 0xff) == 0);
  position = SortieAirbasePosition(0, 0);
  CHECK(position.x == -14254 && position.z == -4102);
  position = SortieAirbasePosition(2, 3);
  CHECK(position.x == 29790 && position.z == -21950);
  position = SortieAirbasePosition(3, 4);
  CHECK(position.x == 30206 && position.z == 12154);
  CHECK(LookupTankBattleSite(2, 0, 4) == 0);
  CHECK(LookupTankBattleSite(1, 3, 4) == 0);
  row = LookupTankBattleSite(2, 1, 0);
  CHECK((uint16_t)row->site_x == 0x9858 && (uint16_t)row->site_z == 0xe75e);
  row = LookupTankBattleSite(3, 6, 14);
  CHECK((uint16_t)row->site_x == 0xd2f0 && (uint16_t)row->site_z == 0xa419);
}

// The debrief of one flight, with the numbers that are the same for all of
// them. The current mission is passed as a copy, because the score step clears
// it when the mission was completed.
static uint8_t MapOutcome(PilotRecord *record, const DebriefInputs *inputs,
                          uint16_t run_score_step, uint16_t rank_index) {
  uint8_t current_mission_id = inputs->mission_id;
  uint8_t lucky_odds;

  return DebriefMapOutcome(record, inputs, run_score_step, rank_index,
                           &current_mission_id, &lucky_odds);
}

// What the debrief makes of a flight: the outcome it reports, the points, and
// the pilot's two counters. These are conformance cases. Every expected value
// is read off the instruction cited, never off this port's output:
// ScoreAndShowMissionOutcome (debrief.inc f588..f690) and f3b0..f3c5.
static void CheckDebriefMapping(void) {
  DebriefInputs inputs;
  PilotRecord record;
  uint8_t saved_exit_event = g_flight_exit_event;
  uint8_t saved_loop_count = g_landing_airbase_loop_count;
  uint8_t saved_damage_flags = g_debrief_eject_damage_flags;
  uint8_t outcome;

  memset(&inputs, 0, sizeof(inputs));
  memset(&record, 0, sizeof(record));
  inputs.mission_id = 5;
  inputs.theatre = 0;
  g_landing_airbase_loop_count = 0;
  g_debrief_eject_damage_flags = 0;

  // Hit the ground without completing the mission: outcome 6 (f650..f657).
  g_flight_exit_event = kFlightExitGroundCrash;
  inputs.player_state_flags = 0;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 6);

  // The same with the mission completed: outcome 7 (f655).
  inputs.player_state_flags = kPlayerStateMissionComplete;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 7);

  // On a runway outcome 6 becomes 0x0f, a failed take-off (f658..f663).
  inputs.player_state_flags = kPlayerStateOnRunway;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 0x0f);

  // Landed at a base that is not closed: outcome 5 (f63d..f64e).
  g_flight_exit_event = kFlightExitEndedOnGround;
  inputs.player_state_flags = kPlayerStateMissionComplete;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 5);

  // Landed at the enemy's base 1 in theatre 1: outcome 0x0d, defected
  // (f648..f64a).
  inputs.theatre = 1;
  g_landing_airbase_loop_count = 4;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 0x0d);
  inputs.theatre = 0;
  g_landing_airbase_loop_count = 0;

  // Ejected: outcome 1 from an aircraft without damage, 3 from a damaged one
  // (f5ec..f5f1).
  g_flight_exit_event = kFlightExitEjected;
  g_debrief_eject_damage_flags = 0;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 1);
  g_debrief_eject_damage_flags = 0x20;
  outcome = MapOutcome(&record, &inputs, 0, 0);
  CHECK(outcome == 3);
  g_debrief_eject_damage_flags = 0;

  // 100 points at rank 4 count 175 times, and twice: 35000. The total stops at
  // 999999 (f5a0..f5da).
  g_flight_exit_event = kFlightExitEndedOnGround;
  record.score_lo = 0;
  record.score_hi = 0x0f;
  inputs.objective_score = 100;
  inputs.mission_score_delta = 0;
  (void)MapOutcome(&record, &inputs, 1, 4);
  CHECK(record.score_lo == 0x423f);
  CHECK(record.score_hi == 0x0f);
  CHECK(PilotRecordScore(&record) == 999999UL);

  // A flight whose score for damage is negative loses nothing by it
  // (f5ab..f5af).
  record.score_lo = 0;
  record.score_hi = 0;
  inputs.mission_score_delta = -1000L;
  (void)MapOutcome(&record, &inputs, 1, 4);
  CHECK(PilotRecordScore(&record) == 35000UL);

  // A twentieth of the score for damage is added, but no more than 2500
  // (f5b1..f5c0).
  record.score_lo = 0;
  record.score_hi = 0;
  inputs.objective_score = 0;
  inputs.mission_score_delta = 60000L;
  (void)MapOutcome(&record, &inputs, 1, 4);
  CHECK(PilotRecordScore(&record) == 2500UL);

  // A kill gives 85 points (f36e..f37d).
  record.score_lo = 0;
  record.score_hi = 0;
  DebriefAddKillScore(&record, 10);
  CHECK(PilotRecordScore(&record) == 850UL);
  // 772 kills are the fewest whose points do not fit in 16 bits.
  record.score_lo = 0;
  record.score_hi = 0;
  DebriefAddKillScore(&record, 772);
  CHECK(record.score_lo == 0x0054);
  CHECK(record.score_hi == 1);

  // The two counters stop at 15 and 21 (f3b0..f3c5).
  record.service_points = 14;
  record.survival_points = 20;
  DebriefApplyMissionCompleteCounters(&record);
  CHECK(record.service_points == 15);
  CHECK(record.survival_points == 21);
  DebriefApplyMissionCompleteCounters(&record);
  CHECK(record.service_points == 15);
  CHECK(record.survival_points == 21);

  g_flight_exit_event = saved_exit_event;
  g_landing_airbase_loop_count = saved_loop_count;
  g_debrief_eject_damage_flags = saved_damage_flags;
}

int main(void) {
  CheckMissionFiltering();
  CheckBaseSelectionMasks();
  CheckDebriefMapping();
  CheckTopSecretMissionSelection();
  CheckMilestoneGate();
  CheckWarUpdateTables();
  CheckPhaseAdvance();
  CheckFlightSetupTables();
  if (failures != 0) {
    printf("retal-c campaign tests: %u failure(s)\n", failures);
    return 1;
  }
  puts("retal-c campaign tests passed");
  return 0;
}
