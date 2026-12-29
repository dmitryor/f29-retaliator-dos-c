// m_sfx.c: The pointer to the sound driver, and what stands in for the
// driver until it is loaded (m_sfx.h).

#include "m_sfx.h"

static SfxDriverEntry SfxDriverRetfGuard;

SfxDriverEntry *g_sfx_driver_far_ptr = SfxDriverRetfGuard;

uint32_t Sfx(uint16_t command) {
  return g_sfx_driver_far_ptr(command, 0);
}

// Does nothing and leaves AX and DX as they are. (SfxDriverRetfGuard, fc28.)
static uint32_t __far SfxDriverRetfGuard(uint16_t ax, uint16_t dx) {
  return ((uint32_t)dx << 16) | ax;
}
