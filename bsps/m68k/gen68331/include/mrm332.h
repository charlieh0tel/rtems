/*  mrm332.h
 */

#ifndef _MRM332_H_
#define _MRM332_H_

/* SIM_MM (SIM Module Mapping) determines the location of the control
   register block. When MM=0, register addresses range fom 0x7ff000 to
   0x7FFFFF. When MM=1, register addresses range from 0xfff000 to
   0xffffff. */
#define SIM_MM 1

/* Interrupt related definitions */
#define SIM_IARB 15
#define QSM_IARB 10

#define MRM_PIV 64
#define ISRL_PIT 4		/* zero disables PIT */

#define EFI_QIVR 66		/* 66=>SCI and 67=>QSPI interrupt */
#define ISRL_QSPI 0

#define EFI_SPINT 24		/* spurious interrupt */
#define EFI_INT1 25		/* CTS interrupt */
#define ISRL_SCI 6

/*
 * The memory map the start code sets up with the SIM's chip selects,
 * as linkcmds links for (MC68331UM 4.8, D.3.23-D.3.26): a 512 Kbyte
 * ROM on CSBOOT at 0x80000 and a 512 Kbyte 16-bit RAM on CS0 at 0.
 * Out of reset CSBOOT decodes 1 Mbyte from 0 (MC68331UM Table 4-24),
 * so the ROM shows at both 0 and 0x80000: the reset vectors are read
 * from the copy at 0, and the code runs from 0x80000.
 */
#define GEN68331_ROM_BASE 0x80000
#define GEN68331_ROM_BLKSZ BS_512K
#define GEN68331_RAM_BASE 0x0
#define GEN68331_RAM_BLKSZ BS_512K
/* CSBARx: ADDR[23:11] in bits 15:3 (MC68331UM D.3.25); + for the
   assembler, whose comment character is |. */
#define GEN68331_CSBAR(base, blksz) (((base) >> 8) + (blksz))
/* CSPAR0 bits 3:2, the CS0 field: 11 a 16-bit port (MC68331UM D.3.23,
   Table D-10). */
#define GEN68331_CSPAR0_CS0_16BIT (0x3 << 2)

/* System Clock definitions */
#define XTAL 32768.0		/* crystal frequency in Hz */

/* Specify the CPU frequency. Do not specify a faster clock than your */
/* CPU is rated for! */
#if 0
/* Default MRM clock rate (8.388688 MHz) set by CPU32: */
#define MRM_W 0			/* system clock parameters */
#define MRM_X 0
#define MRM_Y 0x3f
#endif

#if 0
/* 16.77722 MHz: */
#define MRM_W 1			/* system clock parameters */
#define MRM_X 1
#define MRM_Y 0x0f
#endif

#if 1
/* 25.16582 MHz: */
#define MRM_W 1			/* system clock parameters */
#define MRM_X 1
#define MRM_Y 0x17
#define SET_EDIV
#endif

#define SYS_CLOCK (XTAL*4.0*(MRM_Y+1)*(1 << (2*MRM_W+MRM_X)))
#define SCI_BAUD 19200		/* RS232 Baud Rate */

/* macros/functions */

#ifndef ASM

/*
 *  This prototype really should have the noreturn attribute but
 *  that causes a warning. Not sure how to fix that.
 */
/*   static void reboot(void) __attribute__ ((noreturn)); */
static void reboot(void);
__inline__ static void reboot() {__asm__ ("trap #15; .word 0x0063");}

#endif /* ASM */

#endif /* _MRM_H_ */
