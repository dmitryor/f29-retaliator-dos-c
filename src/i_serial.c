// i_serial.c: The serial port of the head-to-head game (i_serial.h). The
// port is an 8250 chip (a UART) or a later one of its family.
//
// Its registers, counted from the port's address:
//   +0  the byte to send or the byte that came in
//   +1  what the port interrupts for
//   +2  why it interrupted
//   +3  the form of a byte; with bit 7 set, +0 and +1 are the low and the
//       high byte of the speed
//   +4  the lines to the other end
//   +5  the state of the line

#include "i_serial.h"

#include <conio.h>
#include <i86.h>

#include "m_math.h"
#include "i_local.h"

SerialLinkState g_serial_link = {kSerialNoPort};

// The interrupt handler that was there before ours: segment in the high word,
// offset in the low one. (Smc_CommsOldIsrOff c678, Smc_CommsOldIsrSeg c67c.)
static uint32_t g_old_link_isr;

static void __interrupt __far CommsUartIsr(void);

// asm: SwapInterruptVector 2b4a..2b58
// Puts `handler` in for interrupt `vector` and returns the one that was
// there. Call it with interrupts off.
static __inline uint32_t SwapInterruptVector(uint8_t vector, uint32_t handler) {
  uint16_t __far *slot = (uint16_t __far *)MK_FP(0, (uint16_t)vector << 2);
  uint32_t previous = ((uint32_t)slot[1] << 16) | slot[0];

  slot[0] = handler;
  slot[1] = handler >> 16;
  return previous;
}

// asm: UnmaskMasterIrq 2b2a..2b4a
// Lets an interrupt line through: the lowest one set in `lines`. Returns its
// bit and stores the number of its interrupt, which is 8 more than the line.
// With no bit set it does nothing, returns 0 and stores 7.
static uint8_t UnmaskMasterIrq(uint8_t lines, uint8_t *vector) {
  uint8_t bit = 0x80;
  uint16_t mask;

  *vector = 7;
  if (lines == 0) {
    return 0;
  }
  for (;;) {
    ++*vector;
    bit = (bit << 1) | (bit >> 7);
    if ((lines & 1) != 0) {
      break;
    }
    lines >>= 1;
  }
  mask = (uint8_t)inp(MASTER_PIC_MASK_PORT);
  outp(MASTER_PIC_MASK_PORT, (uint8_t)((mask | bit) ^ bit));
  return bit;
}

// asm: PlayHeadToHead c6c5..cc8c
// The interrupt of the serial port: a byte has come in, or the port is ready
// for the next one to send. There may be several reasons at once, so it goes
// on until the port has none left. (CommsUartIsr, cb73.)
static void __interrupt __far CommsUartIsr(void) {
  uint16_t base = g_serial_link.port_base;

  for (;;) {
    // Bit 0 set: no reason left. Bits 1 and 2 are the reason.
    uint8_t status = inp(base + 2);

    if ((status & 1) != 0) {
      break;
    }
    status &= 6;
    if (status == 2) {
      // Ready to send.
      if (g_serial_link.tx_index != g_serial_link.tx_limit) {
        outp(base, g_serial_link.tx_ring[g_serial_link.tx_index]);
        ++g_serial_link.tx_index;
      } else {
        g_serial_link.flags &= (uint8_t)~kLinkFlagTxBusy;
      }
    } else if (status == 4) {
      // A byte has come in. Nothing checks for a full queue. If 256 bytes
      // wait, the indices are equal again and all of them are lost.
      g_serial_link.rx_ring[g_serial_link.rx_write] = inp(base);
      ++g_serial_link.rx_write;
    } else if (status == 6) {
      // A bad byte. Reading the state of the line settles it.
      (void)inp(base + 5);
    } else {
      // A change on the lines, which the port is never told to report.
      // Nothing here would settle it, so going on would never end.
      break;
    }
  }
  outp(MASTER_PIC_COMMAND_PORT, PIC_END_OF_INTERRUPT);
}

// asm: ProbeAndConfigureUart 2545..2591
// asm: PrimeOutDxAl 25a4..25aa
uint16_t ProbeAndConfigureUart(uint16_t port, uint8_t baud_hundreds,
                               uint8_t line_control, uint8_t interrupt_enable) {
  uint16_t divisor;

  // Refuse an address that no port can have, such as kSerialNoPort.
  if ((uint8_t)port > 0xfc) {
    return kSerialNoPort;
  }
  // The original leaves the interrupts as it found them. All callers here
  // have them on.
  _disable();
  // Test for a port: the register of the speed gives back what was written.
  outp(port + 3, 0x80);
  outp(port, 0xaa);
  if ((uint8_t)inp(port) != 0xaa) {
    _enable();
    return kSerialNoPort;
  }
  // The speed is set as 115200 / baud.
  divisor = 1152u / baud_hundreds;
  outp(port + 1, HiU8(divisor));
  outp(port, (uint8_t)divisor);
  // 0x0b turns on the lines DTR and RTS, and OUT2, without which the port's
  // interrupt does not reach the processor. The read at the end throws away
  // a byte that may have come in already.
  outp(port + 3, line_control);
  outp(port + 4, 0x0b);
  outp(port + 1, interrupt_enable);
  (void)inp(port);
  _enable();
  return port;
}

// asm: ShutDownUart 2591..25a4
// asm: PrimeOutDxAl 25a4..25aa
// Turns off the port's lines and its interrupt. Ignores an address that no
// port can have.
static __inline void ShutDownUart(uint16_t port) {
  if ((uint8_t)port > 0xfb) {
    return;
  }
  _disable();
  outp(port + 4, 0);
  outp(port + 1, 0);
  _enable();
}

// asm: EditCommsStringSlot c5b4..c6c5
void SerialInstallLinkIsr(uint16_t lines) {
  uint8_t vector;

  _disable();
  g_serial_link.irq_bit = UnmaskMasterIrq(lines, &vector);
  g_old_link_isr = SwapInterruptVector(vector, (uint32_t)CommsUartIsr);
  _enable();
}

// asm: EditCommsStringSlot c5b4..c6c5
void CloseCommsPort(uint16_t port) {
  uint8_t vector;
  uint8_t mask;

  if ((int16_t)port < 0) {
    return;
  }
  ShutDownUart(port);
  _disable();
  // UnmaskMasterIrq is called only for the number of the interrupt. The line
  // that it lets through is held back again below.
  //
  // A bug of the original: if no port was ever opened, irq_bit is 0 and
  // `mask` stays 0, which lets every interrupt line through and clears
  // vector 7. This happens when the player leaves the head-to-head page
  // without having chosen a port (port_base is then 0x00ff), comes back and
  // chooses one. (c660..c67e.)
  mask = 0;
  if (g_serial_link.irq_bit != 0) {
    (void)UnmaskMasterIrq(g_serial_link.irq_bit, &vector);
    mask = inp(MASTER_PIC_MASK_PORT);
  } else {
    vector = 7;
  }
  outp(MASTER_PIC_MASK_PORT, (uint8_t)(mask | g_serial_link.irq_bit));
  (void)SwapInterruptVector(vector, g_old_link_isr);
  _enable();
}

void SerialLinkSetFlags(uint16_t bits) {
  _disable();
  g_serial_link.flags |= bits;
  _enable();
}

void SerialLinkClearFlags(uint16_t bits) {
  _disable();
  g_serial_link.flags &= (uint8_t)~bits;
  _enable();
}

void SerialResetLink(void) {
  _disable();
  g_serial_link.flags = 0;
  g_serial_link.rx_write = g_serial_link.rx_read;
  _enable();
}

// asm: PlayHeadToHead c6c5..cc8c
void QueueSerialTxByte(uint8_t value) {
  uint16_t port = g_serial_link.port_base;
  uint8_t next;

  _disable();
  // Put the byte in the queue. If the queue is full, tx_limit stays, and the
  // next byte overwrites this one.
  g_serial_link.tx_ring[g_serial_link.tx_limit] = value;
  next = g_serial_link.tx_limit + 1;
  if (g_serial_link.tx_index != next) {
    g_serial_link.tx_limit = next;
  }
  // While the port is sending, the interrupt handler takes the bytes from
  // the queue. A port that is idle does not interrupt, so the first byte has
  // to be given to it here.
  if ((g_serial_link.flags & kLinkFlagTxBusy) == 0) {
    g_serial_link.flags |= kLinkFlagTxBusy;
    value = g_serial_link.tx_ring[g_serial_link.tx_index];
    ++g_serial_link.tx_index;
    outp(port, value);
  }
  _enable();
}

// asm: PlayHeadToHead c6c5..cc8c
void SendSerialBuffer(const uint8_t *bytes, uint16_t count) {
  do {
    QueueSerialTxByte(*bytes++);
  } while (--count != 0);
}

// asm: PlayHeadToHead c6c5..cc8c
uint8_t ReadSerialRxByte(uint8_t *value) {
  if (g_serial_link.rx_read == g_serial_link.rx_write) {
    return 0;
  }
  *value = g_serial_link.rx_ring[g_serial_link.rx_read];
  ++g_serial_link.rx_read;
  return 1;
}
