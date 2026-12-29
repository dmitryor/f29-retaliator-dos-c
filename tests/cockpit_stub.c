// cockpit_stub.c: Stands in for cockpit.c in tests that fight but show no
// instruments. It counts how often the weapons display would be redrawn
// (RepaintLoadoutMfd, cockpit.inc b4b4), and posts messages without showing
// them.
#include "cockpit_stub.h"

#include "cockpit.h"
#include "s_panelmsg.h"

unsigned g_repaint_loadout_calls;
MfdPanel g_mfd_panels[kMfdCount];
CockpitInputs g_cockpit;

void RepaintLoadoutMfd(void) {
  ++g_repaint_loadout_calls;
}

// Posts a message as the original does, but does not ask for a redraw
// (cockpit.inc b1b8).
void PostPanelMessageAndForceRepaint(uint8_t slot, uint16_t lifetime) {
  PostPanelMessage(slot, lifetime);
}
