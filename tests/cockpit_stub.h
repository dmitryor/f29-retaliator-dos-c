// cockpit_stub.h: What cockpit_stub.c counts.

#ifndef RETAL_COCKPIT_STUB_H
#define RETAL_COCKPIT_STUB_H

// How often the weapons display would have been redrawn since the last reset:
// when ammunition is spent and when a weapon is selected (combat.inc 396f,
// 3a60, 3e5b, commands.inc 9eb5).
extern unsigned g_repaint_loadout_calls;

#endif  // RETAL_COCKPIT_STUB_H
