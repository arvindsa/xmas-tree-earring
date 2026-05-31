/**
 * dwt_timer.c -- Cortex-M4 DWT cycle-counter millisecond timer
 * =============================================================
 * See dwt_timer.h for full documentation.
 *
 * CoreDebug and DWT are defined in core_cm4.h, which is included
 * transitively via nrf.h -> <device>.h -> core_cm4.h (ARM CMSIS).
 */

#include "dwt_timer.h"
#include "nrf.h"   /* provides CoreDebug, DWT via CMSIS core_cm4.h */

void dwt_timer_init(void)
{
    /* Enable the DWT trace subsystem. */
    CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;

    /* Reset and start the free-running cycle counter. */
    DWT->CYCCNT = 0u;
    DWT->CTRL  |= DWT_CTRL_CYCCNTENA_Msk;
}

uint32_t dwt_timer_now_cyc(void)
{
    return DWT->CYCCNT;
}

uint32_t dwt_timer_ms_elapsed(uint32_t anchor_cyc)
{
    /* Unsigned subtraction is wrap-safe:
     * if CYCCNT has rolled over since anchor_cyc was taken, the result
     * is still the correct positive elapsed count (modulo 2^32). */
    uint32_t elapsed_cyc = DWT->CYCCNT - anchor_cyc;
    return elapsed_cyc / DWT_CYCLES_PER_MS;
}
