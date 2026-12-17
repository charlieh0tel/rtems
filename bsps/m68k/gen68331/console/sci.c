/* SPDX-License-Identifier: BSD-2-Clause */

/**
 * @file
 *
 * @ingroup RTEMSBSPsM68kMRM332
 *
 * @brief The console driver: the QSM's SCI as a termios device,
 *   interrupt-driven or polled, and printk's polled output.
 */

/*
 * Copyright (C) 2026 Christopher Hoover
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR CONTRIBUTORS BE
 * LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR
 * CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF
 * SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS
 * INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN
 * CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
 * ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
 * POSSIBILITY OF SUCH DAMAGE.
 */

#include <bsp.h>
#include <bsp/fatal.h>
#include <rtems/bspIo.h>
#include <rtems/console.h>
#include <rtems/m68k/qsm.h>
#include <rtems/termiostypes.h>

#include <unistd.h>

#define SCI_DEVICE_NAME "/dev/sci"

/* The vector must be even: the QSPI's is the next (MC68331UM D.4.3). */
#define SCI_VECTOR 68
#define SCI_INTERRUPT_LEVEL 6
#define SCI_IARB 1

/*
 * SCCR1's fields (MC68331UM D.4.5): the interrupt enables and the frame.
 * Parity takes the last data bit (MC68331UM 6.4.3.4, Table 6-6): 8 bits
 * and parity need M's 9-bit characters, and 7 bits and parity 8-bit ones.
 */
#define SCI_FRAME (PT | PE | M)
#define SCI_FRAME_8N1 0
#define SCI_INTERRUPTS (TIE | TCIE | RIE | ILIE)

/* A received character's data bits; with 7 and parity, bit 7 is parity. */
static uint8_t sci_data_mask = 0xff;

static rtems_termios_device_context sci_context =
  RTEMS_TERMIOS_DEVICE_CONTEXT_INITIALIZER("SCI");

#define SCI_CONSOLE_DIVISOR GEN68331_SCI_DIVISOR(GEN68331_CONSOLE_BAUD)

/*
 * The console's baud rate as termios's constant, B9600 for 9600.  If the
 * compiler does not know it, neither does termios: GEN68331_CONSOLE_BAUD
 * must be a rate that has one.
 */
#define SCI_CONSOLE_SPEED RTEMS_XCONCAT(B, GEN68331_CONSOLE_BAUD)

/*
 * Sets the baud rate and the frame, if they change.  A change during a
 * transfer can disrupt it (MC68331UM D.4.4, D.4.5), so first let the
 * transmitter finish, the transmit interrupt held off and other
 * interrupts on.  A character being received may still be lost.
 */
static void sci_set_line(uint16_t divisor, uint16_t frame)
{
  rtems_interrupt_lock_context lock_context;

  rtems_termios_device_lock_acquire(&sci_context, &lock_context);

  if (*SCCR0 != divisor || (*SCCR1 & SCI_FRAME) != frame) {
    uint16_t transmit_interrupt = *SCCR1 & TIE;

    *SCCR1 &= ~TIE;

    while ((*SCSR & TC) == 0) {
      rtems_termios_device_lock_release(&sci_context, &lock_context);
      rtems_termios_device_lock_acquire(&sci_context, &lock_context);

      /* Flow control may have sent a character. */
      transmit_interrupt |= *SCCR1 & TIE;
      *SCCR1 &= ~TIE;
    }

    *SCCR0 = divisor;
    *SCCR1 = (*SCCR1 & ~SCI_FRAME) | frame | transmit_interrupt;
  }

  rtems_termios_device_lock_release(&sci_context, &lock_context);
}

/* Sets up the SCI for printk before the console is opened. */
void SciInitializeHardware(void)
{
  /*
   * The manual has STOP, the module's clock off, set in reset and also
   * clear after it (MC68331UM D.4.1), so clear it.
   */
  *QSMCR = SUPV | SCI_IARB;

  *SCCR1 = 0;
  sci_set_line(SCI_CONSOLE_DIVISOR, SCI_FRAME_8N1);
  *SCCR1 |= TE | RE;
}

/*
 * Busy-waits: printk comes here from any context, before the system is
 * up, in interrupts and in fatal errors, and its output must not let
 * other tasks run.
 */
void SCI_output_char(char c)
{
  while ((*SCSR & (TDRE | TC)) != (TDRE | TC)) {
    /* Wait */
  }

  *SCDR = (unsigned char) c;
}

BSP_output_char_function_type BSP_output_char = SCI_output_char;
BSP_polling_getchar_function_type BSP_poll_char = NULL;

static void sci_set_initial_speed(struct termios *term)
{
  term->c_ispeed = SCI_CONSOLE_SPEED;
  term->c_ospeed = SCI_CONSOLE_SPEED;
}

static bool sci_set_attributes(
  rtems_termios_device_context *base,
  const struct termios *term
)
{
  uint32_t baud = GEN68331_CONSOLE_BAUD;
  uint16_t frame = SCI_FRAME_8N1;
  uint8_t data_mask = 0xff;

  (void) base;

  if (term->c_ospeed != B0) {
    baud = rtems_termios_baud_to_number(term->c_ospeed);
    if (baud == 0 || !GEN68331_SCI_BAUD_OK(baud)) {
      return false;
    }
  }

  if ((term->c_cflag & PARENB) != 0) {
    frame |= PE;
    if ((term->c_cflag & PARODD) != 0) {
      frame |= PT;
    }
  }

  switch (term->c_cflag & CSIZE) {
    case CS8:
      if ((frame & PE) != 0) {
        frame |= M;
      }
      break;
    case CS7:
      /*
       * Without parity the SCI's frame is a bit too long: it would take
       * the next character's start bit for the stop bit.
       */
      if ((frame & PE) == 0) {
        return false;
      }
      data_mask = 0x7f;
      break;
    default:
      return false;
  }

  sci_set_line(GEN68331_SCI_DIVISOR(baud), frame);
  sci_data_mask = data_mask;

  return true;
}

/*
 * Returns the received character, or -1 if there is none.  One read of
 * SCSR decides, and reading SCDR then clears the flags that read saw and
 * no others (MC68331UM D.4.6).  So an overrun between the two reads
 * leaves OR set with RDRF clear: clear it too, or it may stop reception,
 * and drop what SCDR gives, read before.
 */
static int sci_receive(void)
{
  uint16_t status = *SCSR;
  uint16_t data;

  if ((status & (RDRF | OR)) == 0) {
    return -1;
  }

  data = *SCDR;

  return (status & RDRF) != 0 ? data & sci_data_mask : -1;
}

#ifdef GEN68331_CONSOLE_POLLED

static bool sci_first_open(
  rtems_termios_tty *tty,
  rtems_termios_device_context *base,
  struct termios *term,
  rtems_libio_open_close_args_t *args
)
{
  (void) tty;
  (void) base;
  (void) args;

  *SCCR1 &= ~SCI_INTERRUPTS;
  sci_set_initial_speed(term);
  sci_set_line(SCI_CONSOLE_DIVISOR, SCI_FRAME_8N1);
  sci_data_mask = 0xff;
  *SCCR1 |= TE | RE;

  return true;
}

static int sci_poll_read(rtems_termios_device_context *base)
{
  (void) base;

  return sci_receive();
}

static void sci_write(
  rtems_termios_device_context *base,
  const char *buf,
  size_t len
)
{
  size_t i;

  (void) base;

  for (i = 0; i < len; ++i) {
    SCI_output_char(buf[i]);
  }
}

#else /* GEN68331_CONSOLE_POLLED */

static rtems_termios_tty *sci_tty;

static rtems_isr sci_interrupt(rtems_vector_number vector)
{
  int received;

  (void) vector;

  if ((*SCCR1 & TIE) != 0 && (*SCSR & TDRE) != 0) {
    /* Calls sci_write for the next character, or with none */
    rtems_termios_dequeue_characters(sci_tty, 1);
  }

  while ((received = sci_receive()) >= 0) {
    char c = (char) received;

    rtems_termios_enqueue_raw_characters(sci_tty, &c, 1);
  }
}

static bool sci_first_open(
  rtems_termios_tty *tty,
  rtems_termios_device_context *base,
  struct termios *term,
  rtems_libio_open_close_args_t *args
)
{
  (void) base;
  (void) args;

  sci_tty = tty;

  *SCCR1 &= ~SCI_INTERRUPTS;
  sci_set_initial_speed(term);
  sci_set_line(SCI_CONSOLE_DIVISOR, SCI_FRAME_8N1);
  sci_data_mask = 0xff;

  (void) set_vector(sci_interrupt, SCI_VECTOR, 1);
  *QIVR = SCI_VECTOR;
  *QILR = (*QILR & ~ILSCI) | SCI_INTERRUPT_LEVEL;

  *SCCR1 |= TE | RE | RIE;

  return true;
}

/*
 * Sends the first of len characters, and the transmit interrupt asks for
 * the next.  With none to send, turns that interrupt off.  Termios holds
 * the device lock.
 */
static void sci_write(
  rtems_termios_device_context *base,
  const char *buf,
  size_t len
)
{
  (void) base;

  if (len == 0) {
    *SCCR1 &= ~TIE;
    return;
  }

  /* Waits only if printk has just sent a character */
  while ((*SCSR & TDRE) == 0) {
    /* Wait */
  }
  *SCDR = (unsigned char) buf[0];
  *SCCR1 |= TIE;
}

#endif /* GEN68331_CONSOLE_POLLED */

static void sci_last_close(
  rtems_termios_tty *tty,
  rtems_termios_device_context *base,
  rtems_libio_open_close_args_t *args
)
{
  rtems_interrupt_lock_context lock_context;

  (void) tty;
  (void) args;

  /*
   * The read ends the write before the CPU takes interrupts again: a
   * request withdrawn as the CPU acknowledges it is a spurious interrupt
   * (CPU32RM 6.2.11, SIMRM 6.4.3), which is fatal here.
   */
  rtems_termios_device_lock_acquire(base, &lock_context);
  *SCCR1 &= ~SCI_INTERRUPTS;
  (void) *SCCR1;
  rtems_termios_device_lock_release(base, &lock_context);
}

static const rtems_termios_device_handler sci_handler = {
  .first_open = sci_first_open,
  .last_close = sci_last_close,
  .write = sci_write,
  .set_attributes = sci_set_attributes,
#ifdef GEN68331_CONSOLE_POLLED
  .poll_read = sci_poll_read,
  .mode = TERMIOS_POLLED
#else
  .mode = TERMIOS_IRQ_DRIVEN
#endif
};

rtems_device_driver console_initialize(
  rtems_device_major_number major,
  rtems_device_minor_number minor,
  void *arg
)
{
  rtems_status_code sc;

  (void) major;
  (void) minor;
  (void) arg;

  rtems_termios_initialize();

  sc = rtems_termios_device_install(
    SCI_DEVICE_NAME,
    &sci_handler,
    NULL,
    &sci_context
  );
  if (sc != RTEMS_SUCCESSFUL) {
    bsp_fatal(BSP_FATAL_CONSOLE_INSTALL_0);
  }

  if (link(SCI_DEVICE_NAME, CONSOLE_DEVICE_NAME) != 0) {
    bsp_fatal(BSP_FATAL_CONSOLE_INSTALL_1);
  }

  return RTEMS_SUCCESSFUL;
}
