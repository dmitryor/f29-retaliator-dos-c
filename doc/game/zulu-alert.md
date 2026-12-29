# Zulu Alert

Zulu Alert is the main menu's sixth item: a flight that starts in the air, against 23 MiG-29s, and
has no effect on the pilot's record.

## Differences from a campaign mission

The mission id is `62h`, one above the last campaign mission and below head to head's. The code
tests for it, or for "below it" and "above it", in several places:

| What | Here |
|---|---|
| objects | the theatre's own, and 23 fighters from a table in place of a mission's ([`static-scene.md`](static-scene.md)) |
| start | in the air over the middle of the map, 3000 units up ([`flight-model.md`](flight-model.md)) |
| weapons | 99 of each missile, which do not run out, and a full cannon |
| objective | all MiGs shot down; nothing is recorded |

From the menu, `ShowZuluAlertAndStartMission` (`frontend.inc` `e6f3..e81d`) shows a briefing first,
on which Esc goes back. The flight is in the pilot's theatre and plane, at rank 1, with score and
kills at 0. `DebriefZuluAlert` then shows the kills and takes the pilot's record back from the log
([`debrief.md`](debrief.md)).

## In this port

The command line can start the flight without the title and the menu, so it is used for manual
tests, for the smoke test and for profiles ([`command-line.md`](../port/command-line.md)). The keys
are those of every flight, from `KeyActionTable` in `src/a_fly.c`.
