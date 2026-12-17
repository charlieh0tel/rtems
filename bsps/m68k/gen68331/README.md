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
reference (32.768 kHz).  The SIM's periodic interrupt timer counts
ticks, each the whole number of PIT clocks that ends it at the first PIT
clock at or after its true end (81 or 82 of 8192 Hz for 10 ms), so ticks
are exact on average, never early and late by less than 122 us.  A tick
of more than 255 PIT clocks, 31.1 ms, takes several interrupts.  The
GPT's free-running TCNT is the timecounter, so time runs at its true
rate, with resolution between ticks.

   At the default clocks a tick may be 123 us to 888 ms long: no shorter
than a PIT clock, and no longer than TCNT can time.  Any other length is
a fatal error at start.  At 16.78 MHz ticks of 200 us and less take the
whole CPU, and nothing else runs.

   The SCI's baud rates are the system clock over 32 times a whole
number, 1 to 8191.  One more than 3 % from the rate asked for is refused:
for GEN68331_CONSOLE_BAUD when the BSP is built, else by tcsetattr().
At 16.78 MHz that leaves termios's rates from 75 to 76800 baud, within
2.5 %.  A system clock of 14.68 MHz (GEN68331_SYSTEM_CLOCK_HZ 14680064)
gives those from 75 to 460800 baud, within 0.44 %.

   Characters are 8 bits, or 7 or 8 bits and parity, with one stop bit.
tcsetattr() refuses other sizes; it ignores CSTOPB.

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
