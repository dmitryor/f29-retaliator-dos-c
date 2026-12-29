# Debriefing

This document describes the debriefing after a flight: the selection of the ending, the score, the
kills, the changes to the pilot's record (promotion, decoration, dismissal or death), and the saving
of the log. The original is `debrief.inc` (`f34a..f80e`).

## Constraints

- **The debriefing reads the flight's state where it stands,** after the flight is over.
- **A register value is carried from one step to the next.** A number is left in `CH`, which the
  ending "10" adds to a random byte (`f404`). Every path sets it.
- **The same ending can print two texts,** because one step is taken only when the mission was
  completed (below).

## Debriefing selection

`fly.inc` `f297..f2a3` tests the mission id:

| Mission | What runs |
|---|---|
| below `62h` | `DebriefCampaignMission` |
| `62h`, Zulu Alert | `DebriefZuluAlert` |
| `63h`, head to head | none; the flight handles its lives and returns to its own page ([`head-to-head.md`](head-to-head.md)) |

An ending from 5 to `0ah` after ejecting is not the end: the aircraft is lost and the flight goes on
under the parachute (`f276..f28e`, `RunInteractiveFrames`).

The debriefing runs once the menu's art is loaded again; the page needs it, for the flag at half
mast. It clears the mission, marks it completed (`f3a4`, `f598`), enters the Top Guns and saves the
log (`f55d..f560`). An active pilot goes on to Mission Control, any other to choosing a pilot
(`f56a..f585`).

## Input values

- **The score.** The flight starts it at 0 (`eef1..eef4`), and each destroyed object adds its own,
  which can be negative (`collision.inc` `9930..993d`). It has 24 bits and wraps.
- **The kills.** They are counted in the pilot's record during the flight (`combat.inc` `36d1`).
- **The objective.** The debriefing evaluates the mission's objective once more (`f58d`) and uses a
  byte that this leaves in `AL`: from the test that decided, its code, its limit, or the low byte of
  a class or a position (`996a`, `9957`, `995e`, `9972`).

## Assembly details prone to misreading

Four places in the assembly are easily misread:

- **`f5b4`, `jne @@SatHi`,** reads the flags of `or bl, bl` at `f5ad`, not of the `mov ax` between
  them. `BL` is the score's high byte. So the limit of 50000 applies whenever that byte is not zero,
  which is when the low word alone would show too little.
- **`f5ec`, `cmp cl, 0`,** compares with the damage at the ejection, which was patched into the
  instruction. `CL` is 1. Ejecting from an undamaged aircraft keeps 1, from a damaged one gives 3.
- **`f647..f648`, `or al, bl`.** `BL` is not the caller's rank. `IsBaseUnselectableAtIndex` loaded
  `BX` with the theatre (`campaign.inc` `711b`) and changed only `BH`. The test asks whether the
  landing base and the theatre are both 0.
- **`f5fa..f611`, the test for enemy ground.** `not ax` leaves the flags alone, so the `jne` at
  `f608` still tests the theatre. Theatres 0 and 1 skip the question, Europe goes by the camera's X,
  and the Middle East (theatre 2) by its Z.

Four other properties are easily overlooked:

- Service and survival stop one below their round limits, at `0fh` and `15h` (`f3b4`, `f3bf`),
  because the test comes after the addition and skips the store.
- The ending's code is lowered by one only when the mission was completed (`f650..f657`).
- Zulu Alert's debriefing changes the pilot's rank, score and kills only to show them. It then reads
  the record back from the log (`f38d`). Its score uses rank 1, whatever the pilot's rank (`f356`).
- Adding the score takes one byte of the product's high word (`f37b`), as a pilot's score has three
  bytes. With 16 bits of kills no more can come.

## Texts

Many of the texts end with the byte `15h`, which only moves the pen eight pixels. It has an effect
only where digits follow (`DrawScoreLine`, `f7a3`).

## In this port

The port splits the debriefing. `src/c_campaign.c` decides: the ending (`DebriefMapOutcome`), the
score (`DebriefAddKillScore`), and what changes in the pilot's record
(`DebriefApplyMissionCompleteCounters`). It draws nothing. `src/f_debrief.c` is the page, with its
texts and music, and shares the page frame and the waits of the menus through `src/f_local.h`.
`ShowBaseAndStartMission` in `src/f_menu.c` runs it, and its result, `enum DebriefNext`, says where
to go.

- **The flight hands over a record.** `CaptureDebriefInputs` in `src/a_fly.c` fills a
  `DebriefInputs` in `MissionFlightResult` as the last frame ends, and the page adds the mission,
  the theatre and the rank. Only how the flight ended, `g_flight_exit_event` with the three values
  taken at an ejection or a landing, is still read in `src/s_sortie.c`.
- **The register value** for the ending "10" reaches the page as `out_lucky_odds`.
- **The score.** `CombatState.score_delta` is wider than the original's 24 bits and is cut to them
  at the end. Both wrap, so the result is the same.
- **The kills.** The flight hands over `mission_kills`, and `LoadMissionAndFly` in `src/f_menu.c`
  adds them before the debriefing reads the record.
- **The objective.** `MissionObjectiveEvaluate` returns the byte from `AL` as `trailing_byte`.
- **The texts** keep the byte `15h` where digits follow and leave it out elsewhere.
