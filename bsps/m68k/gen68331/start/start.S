/**
 *  @file
 *
 *  MRM332 Assembly Start Up Code
 */

/*
 *  COPYRIGHT (c) 2000.
 *  Matt Cross <profesor@gweep.net>
 *
 *  The license and distribution terms for this file may be
 *  found in the file LICENSE in this distribution or at
 *  http://www.rtems.org/license/LICENSE.
 *
 */

#include "gen68331.h"
#include <rtems/asm.h>
#include <rtems/m68k/sim.h>

BEGIN_CODE

  /*
   * The exception vector table, at ROM offset 0 (CPU32RM 6.2.2, Table
   * 6-1).  Out of reset the CPU reads the initial SSP and PC from the
   * ROM's copy at 0; the PC points into the copy at GEN68331_ROM_BASE,
   * which stays mapped once CSBOOT moves there.  Every other vector
   * stops the CPU until start_c installs RTEMS's handlers.
   */
	.section .vectors, "a"
vector_table:
	.long	_ISR_Stack_area_end		/* 0: reset initial SSP */
	.long	start				/* 1: reset initial PC */
	.rept	254
	.long	early_exception
	.endr

	.text
.global start
	start:

	oriw   #0x0700,sr 			/* Mask off interupts */

	/*
	 * System Protection Control Register: the software watchdog,
	 * enabled out of reset, off; the bus monitor on; the halt monitor
	 * off, so that bsp_reset's halt stops the CPU instead of resetting
	 * the chip.  It takes one write after reset (MC68331UM D.3.12).
	 */
	moveb	#BME, SYPCR

  /*
   * Initalize the SIM module.
   * The stack pointer is not usable until the RAM chip select lines
   * are configured. The following code must remain inline.
   */

  /* Module Configuration Register */
  /*    see section(s) 3.1.3-3.1.6 of the SIM Reference Manual */
  /* SIMCR etc and SAM macro all defined in sim.h found at     */
  /* /cpukit/score/cpu/m68k/rtems/m68k/sim.h				   */
  /* The code below does the following:						   */
  /*	- Sets Freeze Software Enable						   */
  /*	- Turns off Show Cycle Enable						   */
  /* 	- Sets the location of SIM module mapping			   */
  /* 	- Sets the SIM Interrupt Arbitration Field			   */
	lea	SIMCR, a0
	movew	#FRZSW,d0
	oriw	#SAM(0,8,SHEN),d0
	oriw	#(MM*SIM_MM),d0
	oriw	#SAM(SIM_IARB,0,IARB),d0
	movew	d0, a0@

	/*
	 * Chip selects (MC68331UM 4.8, D.3.23-D.3.26).  CSBOOT first, so
	 * the RAM at 0 never overlaps it: the ROM, read only, both bytes,
	 * in supervisor and user space.  Then the RAM,
	 * read/write, on a 16-bit port with a select for each byte: a byte
	 * write drives the byte on both halves of the data bus, so the
	 * other half's memory must not be selected (SIMRM 5.5.2, 5.7.2).
	 */
	movew	#GEN68331_CSBAR(GEN68331_ROM_BASE, GEN68331_ROM_BLKSZ), CSBARBT
	movew	#(BothBytes+ReadOnly+SyncAS+GEN68331_CSOR_WAIT_STATES(GEN68331_ROM_WAIT_STATES)+UserSupSpace), CSORBT
	movew	#GEN68331_CSBAR(GEN68331_RAM_BASE, GEN68331_RAM_BLKSZ), CSBAR0
	movew	#(UpperByte+ReadWrite+SyncAS+GEN68331_CSOR_WAIT_STATES(GEN68331_RAM_WAIT_STATES)+UserSupSpace), CSOR0
	movew	#GEN68331_CSBAR(GEN68331_RAM_BASE, GEN68331_RAM_BLKSZ), CSBAR1
	movew	#(LowerByte+ReadWrite+SyncAS+GEN68331_CSOR_WAIT_STATES(GEN68331_RAM_WAIT_STATES)+UserSupSpace), CSOR1
	oriw	#GEN68331_CSPAR0_RAM_16BIT, CSPAR0

	/* The ROM vector table until start_c moves it to RAM */
	lea	vector_table, a0
	movecl	a0,vbr

	/* Set stack pointer */
	movel	#_ISR_Stack_area_end,d0
	movel	d0,sp
	movel	d0,a6

	jsr	start_c /* Jump to the C startup code */

/* An exception before start_c installed RTEMS's handlers */
early_exception:
	stop	#0x2700
	bras	early_exception

END_CODE
