/*  gen68331.h
 */

#ifndef LIBBSP_M68K_GEN68331_GEN68331_H
#define LIBBSP_M68K_GEN68331_GEN68331_H

#include <bspopts.h>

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
 * ROM on CSBOOT at 0x80000 and a 512 Kbyte 16-bit RAM at 0, its upper
 * byte (DATA[15:8], even addresses) on CS0 and its lower on CS1.
 * Out of reset CSBOOT decodes 1 Mbyte from 0 (MC68331UM Table 4-24),
 * so the ROM shows at both 0 and 0x80000: the reset vectors are read
 * from the copy at 0, and the code runs from 0x80000.
 */
#define GEN68331_ROM_BASE 0x80000
#define GEN68331_ROM_BLKSZ BS_512K
#define GEN68331_RAM_BASE 0x0
#define GEN68331_RAM_BLKSZ BS_512K
/* CSORx: wait states in the DSACK field, bits 9:6, 0 to 13 (MC68331UM
   D.3.26, Table D-12). */
#if GEN68331_ROM_WAIT_STATES < 0 || GEN68331_ROM_WAIT_STATES > 13
#error "GEN68331_ROM_WAIT_STATES is not 0 to 13"
#endif
#if GEN68331_RAM_WAIT_STATES < 0 || GEN68331_RAM_WAIT_STATES > 13
#error "GEN68331_RAM_WAIT_STATES is not 0 to 13"
#endif
#define GEN68331_CSOR_WAIT_STATES(n) ((n) << 6)
/* CSBARx: ADDR[23:11] in bits 15:3 (MC68331UM D.3.25); + for the
   assembler, whose comment character is |. */
#define GEN68331_CSBAR(base, blksz) (((base) >> 8) + (blksz))
/* CSPAR0 bits 3:2 and 5:4, the CS0 and CS1 fields: 11 a 16-bit port
   (MC68331UM D.3.23, Tables D-8 and D-10). */
#define GEN68331_CSPAR0_RAM_16BIT ((0x3 << 2) + (0x3 << 4))

/*
 * The ratings: a reference of 25 to 50 kHz, a system clock of 131 kHz to
 * 20.97 MHz, 640 times the 32.768 kHz reference, for the fastest part
 * (MC68331UM Tables A-4, A-4a).
 */
#if GEN68331_REFERENCE_CLOCK_HZ < 25000 || GEN68331_REFERENCE_CLOCK_HZ > 50000
#error "GEN68331_REFERENCE_CLOCK_HZ is not 25 to 50 kHz"
#endif
#if GEN68331_SYSTEM_CLOCK_HZ < 131000 || GEN68331_SYSTEM_CLOCK_HZ > 20971520
#error "GEN68331_SYSTEM_CLOCK_HZ is not 131 kHz to 20.97 MHz"
#endif

/*
 * System clock (MC68331UM 4.3.2): fsys = fref * 4 (Y + 1) 2^(2W + X),
 * fref GEN68331_REFERENCE_CLOCK_HZ.  With X set, fsys is half the VCO
 * frequency, whose maximum is twice the maximum fsys (MC68331UM Table
 * A-4), so fsys = fref * 8 (Y + 1) 4^W: W is 0 if Y fits, else 1.
 */
#define GEN68331_SYNCR_STEP (8 * GEN68331_REFERENCE_CLOCK_HZ)
#if GEN68331_SYSTEM_CLOCK_HZ % GEN68331_SYNCR_STEP == 0 && \
    GEN68331_SYSTEM_CLOCK_HZ / GEN68331_SYNCR_STEP <= 64
#define MRM_W 0
#define MRM_Y (GEN68331_SYSTEM_CLOCK_HZ / GEN68331_SYNCR_STEP - 1)
#elif GEN68331_SYSTEM_CLOCK_HZ % (4 * GEN68331_SYNCR_STEP) == 0 && \
    GEN68331_SYSTEM_CLOCK_HZ / (4 * GEN68331_SYNCR_STEP) <= 64
#define MRM_W 1
#define MRM_Y (GEN68331_SYSTEM_CLOCK_HZ / (4 * GEN68331_SYNCR_STEP) - 1)
#else
#error "GEN68331_SYSTEM_CLOCK_HZ is not 8 (Y + 1) 4^W times the reference"
#endif
#define MRM_X 1

#define SYS_CLOCK ((double) GEN68331_SYSTEM_CLOCK_HZ)
/*
 * The SCI's baud rate divisor, SCBR in SCCR0[12:0]: fsys / (32 baud),
 * rounded, 1 to 8191 (MC68331UM 6.4.3.3, D.4.4).
 */
#define GEN68331_SCI_DIVISOR(baud) \
  ((GEN68331_SYSTEM_CLOCK_HZ + 16 * (baud)) / (32 * (baud)))
/*
 * Whether the SCI can give a baud rate: the divisor is in range, and the
 * rate it gives is within 3 % of the one asked for.  The manuals state no
 * tolerance; two ends that differ by 5 % are half a bit apart at the end
 * of a 10-bit frame.
 */
#define GEN68331_SCI_BAUD_OK(baud) \
  (GEN68331_SCI_DIVISOR(baud) >= 1 && GEN68331_SCI_DIVISOR(baud) <= 8191 && \
   100 * GEN68331_SYSTEM_CLOCK_HZ >= \
     97 * 32 * GEN68331_SCI_DIVISOR(baud) * (baud) && \
   100 * GEN68331_SYSTEM_CLOCK_HZ <= \
     103 * 32 * GEN68331_SCI_DIVISOR(baud) * (baud))
#if !GEN68331_SCI_BAUD_OK(GEN68331_CONSOLE_BAUD)
#error "the SCI cannot give GEN68331_CONSOLE_BAUD at this system clock"
#endif

#endif /* LIBBSP_M68K_GEN68331_GEN68331_H */
