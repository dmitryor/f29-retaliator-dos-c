// game_tick_stub.c: A game clock that stands still, for tests that show pages
// without the interrupts (i_irq.c). Every frame then looks short, so each page
// flip waits for the retrace.

#include "i_irq.h"

uint16_t IrqServicesGameTickLow(void) {
  return 0;
}
