gen68331
========
```
CPU: MC68331 (CPU32, SIM, QSM, GPT)
RAM: 512k at 0x00000, the upper byte (even addresses) on CS0, the
     lower on CS1
ROM: 512k on CSBOOT at 0x80000, vector table at offset 0
```
   A generic MC68331 board, started from the mrm332 BSP.  It needs no
monitor: the start code takes the reset vectors from the ROM, programs
the SIM's chip selects, the watchdog and the clock synthesizer, and
sets up the SCI as the console: 8N1 at GEN68331_CONSOLE_BAUD (9600 by
default), interrupt-driven, or polled with GEN68331_CONSOLE_POLLED.  It
uses the SIM (PIT, chip selects), the QSM's SCI and the GPT's TCNT.

   The ROM and the RAM have GEN68331_ROM_WAIT_STATES (1) and
GEN68331_RAM_WAIT_STATES (0) wait states.  At 16.78 MHz the memories
must give data within these times of address and chip select (MC68331UM
Table A-6, note 15); each wait state adds 59.6 ns:

| Wait states | From address | From chip select |
| --- | --- | --- |
| 0 | 115.0 ns | 89.2 ns |
| 1 | 174.6 ns | 148.8 ns |

   The system clock is GEN68331_SYSTEM_CLOCK_HZ (16.78 MHz, the
MC68331's rating, by default) from a GEN68331_REFERENCE_CLOCK_HZ
reference (32.768 kHz).  The SIM's periodic interrupt timer gives one
interrupt a tick, each period the whole number of PIT clocks that ends
the tick at the first PIT clock at or after its true end (81 or 82 of
8192 Hz for 10 ms), so ticks are exact on average and never early; the
GPT's free-running TCNT is the timecounter, so time runs at its true
rate, with resolution between ticks.

   On shutdown bsp_reset halts the CPU in the double bus fault
condition, with the SIM's halt monitor left off, so the CPU stops
until the next reset (an emulator's run ends there) rather than
spinning or restarting.

   The mrm332 BSP was ported from the efi332 BSP by Matt Cross
(profesor@gweep.net), the efi332 BSP was written by John S Gwynne.


TODO
----
- integrate the interrupt driven stdin/stdout into RTEMS to (a) reduce
  the interrupt priority and (2) to prevent it from blocking.
- add a timer driver for the tmtest set.
