/**
 *  @file
 *
 *  MRM332 C Start Up Code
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

#include <bsp.h>
#include <bsp/bootcard.h>
#include <gen68331.h>
#include <rtems/m68k/sim.h>
#define __START_C__

/*
 *  This prototype really should have the noreturn attribute but
 *  that causes a warning. Not sure how to fix that.
 */
/* void dumby_start ()  __attribute__ ((noreturn)); */
void start_c(void);

/*
 * The synthesizer's lock time after W or Y changes, at most 20 ms
 * (MC68331UM Table A-4, note 5), in passes of the loop below.  A pass
 * takes at least four clocks: an internal read and an opcode fetch, two
 * clocks each.
 */
#define LOCK_TIME_PASSES (GEN68331_SYSTEM_CLOCK_HZ / 50 / 4)

/*
 * Programs the clock synthesizer (MC68331UM 4.3.2, D.3.3).  A change of W
 * or Y unlocks it, and no manual says how soon SLOCK shows that, so wait
 * the longest lock time before trusting SLOCK.  X is clear meanwhile,
 * which halves the system clock, and goes on once locked; it is outside
 * the loop and needs no lock.
 */
static void set_system_clock(void)
{
	uint16_t wy = SAM(MRM_W, 15, VCO) | SAM(MRM_Y, 8, COUNTER);

	if ((*SYNCR & (VCO | COUNTER)) != wy) {
		uint32_t pass;

		*SYNCR = wy;
		for (pass = 0; pass < LOCK_TIME_PASSES; ++pass) {
			(void) *SYNCR;
		}
	}
	while ((*SYNCR & SLOCK) == 0) {
		/* Wait */
	}
	*SYNCR = wy | SAM(MRM_X, 14, PRESCALE);
}

void start_c(void) {

	set_system_clock();

	/* Periodic Interrupr Control Register */
	/*    see section 3.8.2 of the SIM Reference Manual */
	*PICR = (unsigned short int) (SAM(0, 8, PIRQL) | SAM(MRM_PIV, 0, PIV));
	/*     ^^^ zero disables interrupt, don't enable here or ram_init will
	 be wrong. It's enabled below. */

	/* Periodic Interrupt Timer Register */
	/*    see section 3.8.3 of the SIM Reference Manual */
	*PITR = (unsigned short int) (SAM(0, 0, PITM));
	/*    off until the clock driver sets it (MC68331UM 4.2.11) */

	/* Port C Data */
	/*    load values before enabled */
	*PORTC = (unsigned char) 0x0;

	/*
	 * Ports E and F keep their reset values: each pin the bus control or
	 * interrupt signal, or the input, that DATA[9:8] chose at reset
	 * (MC68331UM 4.9).
	 */

	/* end of SIM initalization code */
	/* end include in ram_init.S */

	/*
	 * Initialize RAM by copying the .data section out of ROM (if
	 * needed) and "zero-ing" the .bss section.
	 */
	{
		register char *src = _etext;
		register char *dst = _copy_start;
		uintptr_t copy_data_from_rom = (uintptr_t) _copy_data_from_rom;

		/* The compiler assumes an object's address is not zero. */
		RTEMS_OBFUSCATE_VARIABLE(copy_data_from_rom);
		if (copy_data_from_rom != 0) {
			/* ROM has data at end of text; copy it. */
			while (dst < _edata)
				*dst++ = *src++;
		}
		/* Zero bss */
		for (dst = _clear_start; dst < end; dst++) {
			*dst = 0;
		}
	}

	/*
	 * Initialize vector table: a copy of start.S's table in ROM, until
	 * Spurious_Initialize and the drivers install their handlers.
	 */
	{
		rtems_isr_entry *rom_vector_table;
		int vector;

		m68k_get_vbr(rom_vector_table);

		for (vector = 0; vector < 256; vector++)
			M68Kvec[vector] = rom_vector_table[vector];

		m68k_set_vbr(&M68Kvec);
	}

	/* The SCI, for printk before the console opens. */
	SciInitializeHardware();


  /*
   * Execute main with arguments argc and agrv.
   */
  boot_card((void*)0);

}
