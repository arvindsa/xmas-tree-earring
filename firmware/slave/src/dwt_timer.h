/**
 * dwt_timer.h -- Cortex-M4 DWT cycle-counter millisecond timer
 * =============================================================
 * Uses the ARM Data Watchpoint and Trace unit's CYCCNT free-running
 * 32-bit register to measure elapsed time without consuming a hardware
 * timer peripheral.
 *
 * Specification
 * -------------
 *   CPU clock:     64 MHz (nRF52832 and nRF52840 default)
 *   Resolution:    1 ms  (64 000 cycles per millisecond)
 *   Wrap period:   ~67 s (2^32 / 64 000 000)
 *   Wrap safety:   unsigned subtraction keeps dwt_timer_ms_elapsed()
 *                  correct across a CYCCNT roll-over, as long as the
 *                  measurement window is shorter than ~67 s.
 *
 * Typical usage -- tick extrapolation between ESB sync packets:
 *
 *   // In the ESB ISR (on every received packet):
 *   uint32_t anchor_cyc = dwt_timer_now_cyc();
 *   uint32_t anchor_ms  = decoded_tick_ms;
 *
 *   // In the main render loop (~33 ms later):
 *   uint32_t tick = anchor_ms + dwt_timer_ms_elapsed(anchor_cyc);
 *   k_patterns[pat_idx].fn(tick, groups);
 */

#ifndef DWT_TIMER_H__
#define DWT_TIMER_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** CPU clock in Hz (nRF52832 and nRF52840 both default to 64 MHz). */
#define DWT_CPU_HZ         64000000u

/** Cycles per millisecond at DWT_CPU_HZ. */
#define DWT_CYCLES_PER_MS  (DWT_CPU_HZ / 1000u)   /* 64 000 */

/**
 * @brief  Enable the DWT cycle counter.
 *
 * Must be called once, before any other dwt_timer_* function.
 * Sets CoreDebug->DEMCR TRCENA, clears CYCCNT, then starts the counter.
 */
void dwt_timer_init(void);

/**
 * @brief  Read the current DWT cycle counter value.
 *
 * Capture this immediately after a sync event (e.g. ESB receive) to
 * form the local-time anchor for subsequent dwt_timer_ms_elapsed() calls.
 *
 * @return  Current CYCCNT value.
 */
uint32_t dwt_timer_now_cyc(void);

/**
 * @brief  Return milliseconds elapsed since a CYCCNT snapshot.
 *
 * Uses unsigned 32-bit subtraction so the result is correct even if
 * CYCCNT has wrapped since @p anchor_cyc was recorded.
 *
 * @param anchor_cyc  Value previously returned by dwt_timer_now_cyc().
 * @return            Elapsed milliseconds.
 */
uint32_t dwt_timer_ms_elapsed(uint32_t anchor_cyc);

#ifdef __cplusplus
}
#endif

#endif /* DWT_TIMER_H__ */
