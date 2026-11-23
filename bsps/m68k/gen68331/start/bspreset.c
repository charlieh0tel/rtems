/* SPDX-License-Identifier: BSD-2-Clause */

/**
 * @file
 *
 * @ingroup RTEMSBSPsM68kMRM332
 *
 * @brief Halts the CPU on shutdown.
 */

#include <bsp/bootcard.h>

/*
 * Halts the CPU in the double bus fault condition: with the stack
 * pointer odd, the push takes an address error, and stacking that
 * exception takes a second one (CPU32RM 6.3.1.4, 7.2.2.3).  The CPU
 * asserts HALT and stops until the next reset.  The start code leaves
 * the SIM's halt monitor off (SYPCR HME clear, MC68331UM 4.2.8, D.3.12),
 * so the halt does not reset the chip and restart the program; with
 * background debug mode enabled the CPU enters it instead.  A host
 * sees the program end: an emulator's run stops there.
 */
void bsp_reset( rtems_fatal_source source, rtems_fatal_code code )
{
  (void) source;
  (void) code;

  while (1) {
    __asm__ volatile (
      "oriw #0x0700,%%sr\n\t"
      "moveal #1,%%sp\n\t"
      "clrw %%sp@-"
      ::: "memory"
    );
  }
}
