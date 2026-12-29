# Head to head

In a head-to-head game two machines, joined by a cable or by modems, exchange packets over a serial
line. Each one computes its own flight and sends the position of its aircraft, its launches and its
hits to the other. Each side has five aircraft (the lives shown, 4 at first, are those left after
the present one), and five ground targets to destroy.

The original is one module, `comms.inc` (`c3d6..d209`). The opening comment of `src/s_link.c`
describes the packets.

## Constraints

- **The packets are a protocol between two programs.** The other machine may run the original or a
  port, so every byte of a packet, and when one is sent, must stay as it is.
- **Both machines must have the same world.** A hit on the ground is sent as the address of the
  Entity that was hit. That works because both load the same scene in the same order into the same
  memory.
- **The interrupt writes the flags.** It clears bit 0 of `Smc_HeadToHeadFlags` at any moment, so the
  rest of the program changes a flag in one instruction only.
- **The protocol has defects of its own, and they are kept.** See "Protocol behaviour" before
  changing any of them.

## Lives

`HandleHeadToHeadExit` (`fly.inc` `f2a6..f33e`) runs when a flight ends. It sends this machine's
death report until the opponent echoes it, takes a life, and decides whether another flight follows.
The next life starts at `@@Restart` (`ee47`), which keeps the scene, the missiles and the match.
When the match is over control returns to the page, which reloads the pilot and waits for the line
to go quiet (`@@Cleanup`).

## Protocol behaviour

Each point was read from the assembly. None was observed on two linked machines.

- One reply per packet applied, and an unprompted send (type bit 0) only 64h ticks after this
  machine's last send. If both machines hit the deadline together, two packets circulate until one
  is lost.
- A prompted packet frees only the leading run of sent hit records (`cd09..cd2a`): it walks from the
  head while bit 7 of the record's event code is set and stops at the first unsent one. New hits go
  on the head unsent, so a hit made since the last send holds back every sent record behind it until
  the exchange after. That is proof of delivery only while one packet circulates: with two, a record
  can be freed on the reply to an older packet.
- The hit latch (`cdf4..cdff`) filters resent copies of the first hit on an aircraft only; bit 20h
  stays set, so copies of later hits apply again. It also drops a genuine first hit when 20h is
  already set by something else: collision damage to an undamaged aircraft (`f0e7..f0f2` keeps 20h)
  or the critical timeout (`4267` sets the byte to FFh). The flag is cleared at each restart
  (`eed0`), so the latch works per life. A resent ground hit repeats its damage but not its score,
  which travels as an absolute tally.
- The winner echoes the loser's final death report once and leaves the flight at the end of that
  frame; if the echo is lost, the loser waits out the 5.4 s retry loop (`f2da..f32c`) without a
  result.
- A lost link is noticed only in that retry loop. In flight a silent peer stops moving, and carrier
  loss is never seen (the modem-status interrupt stays off).

## In this port

The port does all of the above in the same way, so that a match against the original is the same
(D003). It has three files, divided by responsibility. The page is `src/f_comms.c`, the packets are
in `src/s_link.c`, and the serial port in `src/i_serial.c`.

Change `Smc_HeadToHeadFlags` only through `SerialLinkSetFlags` and `SerialLinkClearFlags`, which do
it in one instruction. The next life starts through `InitializePlayerFlight(1)`.

### Source files

| File | What it has | From the original |
|---|---|---|
| `src/i_serial.c` | the serial port: its interrupt, the two buffers, opening and closing | `CommsUartIsr`, `@@QueueSerialTxByte`, `SendSerialBuffer`, `ReadSerialRxByte`, `CloseCommsPort`, part of `OpenCommsPort`; from `io_drivers.inc` `ProbeAndConfigureUart`, `ShutDownUart`, `UnmaskMasterIrq`, `SwapInterruptVector` |
| `src/s_link.c` | the packets in flight, the targets, the score | `TickHeadToHeadPackets`, `ShowNextHeadToHeadTarget`, `ReportMissileHitToPeer`, `AnnounceScoreChange`, `UpdateHeadToHeadScoreDigits` and their tables |
| `src/f_comms.c` | the page: choosing the port, dialling, answering, chatting, starting | `RunHeadToHeadMenu`, `EnterComPortMenu`, `EditCommsStringSlot`, `PlayHeadToHead`, `AnswerHeadToHeadCall`, `DrawHeadToHeadScreen`, `ProcessSerialRxByte`, `SendModemString`, `WaitSerialIdle`, the rest of `OpenCommsPort` |

`CalculateCRC16` is in `src/m_math.c`, because the pilot log uses it as well. Three dependencies are
exceptions to the module boundaries of `src/README.md`: `s_link.c` reads the receive buffer where it
is, and the page reads the score of `s_link.c` and evaluates the match's objective.

The page's text is the original's scripts ([`text-vm.md`](text-vm.md)). Its status line and the
opponent's message are the two phrases `7dh` and `7eh`, which `TextVmBindLiveChunks` points at the
page's own buffers.

### State

| Original | Port |
|---|---|
| `Smc_HeadToHeadFlags` (c45d), the rings and their indexes, `Smc_SerialPortBase`, `Smc_CommsIrqBit`, the saved vector | `g_serial_link`, `i_serial.c`: the ISR writes the flags |
| target set and index, both tallies, `Smc_PeerHit`, `Smc_PendingDecoyCommand`, `Smc_RxEventOpcode`, `Smc_PacketSendDeadline`, `PeerStealthState` | `g_head_to_head`, `s_link.c` |
| the target, score and lives messages (`TargetMessageGridRef`, `ScoreMessageDigits_You`/`_Him`, `LivesDigitChar`, `PeerLivesDigitChar`) | patched in place in `PanelMessagePool`, `s_panelmsg.c`, as the original patches `cockpit.inc`'s pool |
| `HeadToHeadTargetClass` (objective script 99's operand) | `s_mission.c` |
| `peer_missile_free_list`, `peer_missile_spatial_root`, `hit_report_list` | `SceneRuntime`, `s_objects.h` |
| `Smc_HitClassScores` | `CombatState` |
| the page's SMC slots, `PilotInputScratch`, `CommsStatusLine`, `HeadToHeadChatBuffer` | `f_comms.c`; the menu cursor (`CommsMenuCursorRow`/`Col`) is the two patched bytes of `CommsMainMenuText` |
| `CommsStringSlots`, `CommsPortState` | the pilot-log image (bytes 8Bh.., C5h, C6h) |

Every Entity field the packets borrow is read through `HeadToHeadWireView`, the structs.inc overlay,
in `s_link.c`. The peer's aircraft is the one Entity of `ai_fighter_group`
(`SceneAllocatePeerAircraft` in `src/s_objects.c`; `fly.inc` `edfb..ee2c`).

### Tests

- `CheckHeadToHeadTargetsAndPackets` in `tests/combat_test.c` checks the targets against the grid
  references that the assembly's comments give, the digits of the score against `d1db..d1f8`, and
  the type, length and time of an unprompted packet against `ce9f..cea9`. It also sends a packet
  back to itself. That part only shows that the port agrees with itself.
- `CheckHeadToHeadLinkReliability` feeds in packets made by hand, with the results worked out from
  the assembly: the command limit `FFECh`; a report of a death, its echo and a late echo; both codes
  that end a match; which command goes first; the stealth and lock signals; the restart one byte on
  after a bad check sum; the release of sent hits; and the filter for the first hit.
- The page has no test, since it needs a second machine. The menu's test uses `tests/comms_stub.c`
  in its place.
