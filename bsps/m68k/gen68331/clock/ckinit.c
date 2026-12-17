/* SPDX-License-Identifier: BSD-2-Clause */

/**
 * @file
 *
 * @ingroup RTEMSBSPsM68kMRM332
 *
 * @brief The clock driver: the SIM's periodic interrupt timer counts
 *   ticks, the GPT's free-running counter keeps time.
 */

/*
 *  COPYRIGHT (c) 1989-2014.
 *  On-Line Applications Research Corporation (OAR).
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
#include <gen68331.h>
#include <rtems/clockdrv.h>
#include <rtems/timecounter.h>
#include <rtems/m68k/sim.h>

#define CLOCK_VECTOR MRM_PIV

/*
 * The PIT counts the reference divided by four, with its prescaler (PTP)
 * off (MC68331UM 4.2.11, D.3.14).
 */
#define PIT_CLOCK_DIVISOR 4
#define PITM_MAX 255

/* GPT registers (MC68331UM D.2) and TMSK2's CPR field (D.2.12). */
#define GPT_TCNT ((volatile uint16_t *) 0xfff90a)
#define GPT_TMSK2 ((volatile uint8_t *) 0xfff921)
/* CPR selects TCNT's clock, fsys / 2^(CPR + 2) (MC68331UM 7.7). */
#define GPT_CPR_MAX 6
#define GPT_CPR_LEAST_SHIFT 2
#define GPT_TCNT_MASK 0xffff
/*
 * TCNT wraps no sooner than GPT_WRAP_MARGIN ticks if it can, and never
 * sooner than a tick and 1 / GPT_LATENESS_PART of one, so a tick's
 * interrupt that is late by less never misses a wrap.
 */
#define GPT_WRAP_MARGIN 4
#define GPT_LATENESS_PART 8

volatile uint32_t Clock_driver_ticks;

/*
 * The reference rarely divides a tick exactly (a 32.768 kHz one gives
 * 8192 PIT clocks a second, so a 10 ms tick is 81.92 of them), so each
 * tick is the whole number of PIT clocks that ends it at the first PIT
 * clock at or after its true end: 81 or 82 for 10 ms.  Ticks are then
 * never early, late by less than one PIT clock, and exact on average.
 *
 * A tick longer than PITM_MAX clocks is several periods, as even as can
 * be, the same number for every tick; the last one's interrupt counts
 * the tick.  A period written to PITR takes effect when the current one
 * ends (MC68331UM 4.2.11), so each interrupt writes the period after
 * next.
 *
 * Clock_tick_length is the tick in PIT clocks times CLOCK_SCALE, so that
 * it is a whole number; Clock_lateness is the lateness of the last tick
 * laid out, likewise scaled.
 */
#define CLOCK_SCALE ((uint64_t) PIT_CLOCK_DIVISOR * 1000000)

static uint64_t Clock_tick_length;
static uint64_t Clock_lateness;
static uint32_t Clock_periods_per_tick;

/* Of the tick being laid out: what is not yet in a period */
static uint32_t Clock_clocks_left;
static uint32_t Clock_periods_left;

/* Interrupts until the next tick */
static uint32_t Clock_interrupts_left;

static struct timecounter Clock_tc;

static uint32_t Clock_get_timecount(struct timecounter *tc)
{
  (void) tc;

  return *GPT_TCNT;
}

/* The next tick's length in PIT clocks; sets the lateness it leaves. */
static uint32_t Clock_next_tick_clocks(void)
{
  uint32_t clocks = (uint32_t)
    ((Clock_tick_length - Clock_lateness + CLOCK_SCALE - 1) / CLOCK_SCALE);

  Clock_lateness += clocks * CLOCK_SCALE - Clock_tick_length;

  return clocks;
}

/* The next period's PITR value */
static uint16_t Clock_next_pitr(void)
{
  uint32_t pitm;

  if (Clock_periods_left == 0) {
    Clock_periods_left = Clock_periods_per_tick;
    Clock_clocks_left = Clock_next_tick_clocks();
  }

  pitm = (Clock_clocks_left + Clock_periods_left - 1) / Clock_periods_left;
  Clock_clocks_left -= pitm;
  --Clock_periods_left;

  return SAM(pitm, 0, PITM);
}

static rtems_isr Clock_isr(rtems_vector_number vector)
{
  (void) vector;

  *PITR = Clock_next_pitr();

  --Clock_interrupts_left;
  if (Clock_interrupts_left == 0) {
    Clock_interrupts_left = Clock_periods_per_tick;
    Clock_driver_ticks += 1;
    rtems_timecounter_tick();
  }
}

/*
 * Sets up the periods for a tick of us_per_tick, at least one PIT clock
 * long.  Returns the longest tick in microseconds.
 */
static uint64_t Clock_set_tick(uint32_t us_per_tick)
{
  uint64_t longest;

  Clock_tick_length = (uint64_t) us_per_tick * GEN68331_REFERENCE_CLOCK_HZ;
  if (Clock_tick_length < CLOCK_SCALE) {
    bsp_fatal(GEN68331_FATAL_CLOCK_TICK_TOO_SHORT);
  }

  longest = (Clock_tick_length + CLOCK_SCALE - 1) / CLOCK_SCALE;
  Clock_lateness = 0;
  Clock_periods_per_tick = (uint32_t) ((longest + PITM_MAX - 1) / PITM_MAX);
  Clock_periods_left = 0;
  Clock_interrupts_left = Clock_periods_per_tick;

  return longest * CLOCK_SCALE / GEN68331_REFERENCE_CLOCK_HZ;
}

/* TCNT's time from wrap to wrap in microseconds */
static uint64_t Clock_gpt_wrap_us(uint32_t cpr)
{
  return ((uint64_t) (GPT_TCNT_MASK + 1) << (cpr + GPT_CPR_LEAST_SHIFT))
    * 1000000 / GEN68331_SYSTEM_CLOCK_HZ;
}

/* The GPT's prescaler tap whose TCNT wraps no sooner than needed. */
static uint32_t Clock_gpt_prescaler(uint64_t tick_us)
{
  uint32_t cpr;

  for (cpr = 0; cpr < GPT_CPR_MAX; ++cpr) {
    if (Clock_gpt_wrap_us(cpr) >= GPT_WRAP_MARGIN * tick_us) {
      break;
    }
  }

  if (Clock_gpt_wrap_us(cpr) < tick_us + tick_us / GPT_LATENESS_PART) {
    bsp_fatal(GEN68331_FATAL_CLOCK_TICK_TOO_LONG);
  }

  return cpr;
}

void _Clock_Initialize( void )
{
  uint64_t tick_us = Clock_set_tick(
    rtems_configuration_get_microseconds_per_tick()
  );
  uint32_t cpr = Clock_gpt_prescaler(tick_us);

  Clock_driver_ticks = 0;

  /*
   * TCNT runs from reset; CPR takes one write after it (MC68331UM 7.7).
   */
  *GPT_TMSK2 = (uint8_t) cpr;
  Clock_tc.tc_get_timecount = Clock_get_timecount;
  Clock_tc.tc_counter_mask = GPT_TCNT_MASK;
  Clock_tc.tc_frequency = GEN68331_SYSTEM_CLOCK_HZ >> (cpr + GPT_CPR_LEAST_SHIFT);
  Clock_tc.tc_quality = RTEMS_TIMECOUNTER_QUALITY_CLOCK_DRIVER;
  rtems_timecounter_install(&Clock_tc);

  (void) set_vector( Clock_isr, CLOCK_VECTOR, 1 );

  /* The first period, then the second, which waits for the first's end */
  *PITR = Clock_next_pitr();
  *PITR = Clock_next_pitr();
  *PICR = (unsigned short int)
    ( SAM(ISRL_PIT,8,PIRQL) | SAM(CLOCK_VECTOR,0,PIV) );
}
