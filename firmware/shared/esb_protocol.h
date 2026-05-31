/**
 * esb_protocol.h -- ESB packet layout shared between master and slave
 * ==================================================================
 * Single source of truth for the 6-byte state frame carried over
 * Enhanced ShockBurst (2 Mbps, DPL, pipe 0).  Include this header in
 * any translation unit that builds or parses the ESB payload.
 *
 * Frame format:
 *   byte[0]     seq_num  -- wrapping drop-detection counter (uint8_t)
 *   byte[1]     pat_idx  -- active pattern index, 0..NUM_PATTERNS-1
 *   byte[2..5]  tick_ms  -- master's wall-clock ms, little-endian uint32_t
 *
 * The slave never receives pixel data.  It reconstructs the same visual
 * output by calling the identical deterministic pattern function with the
 * received tick_ms, then extrapolating with a local DWT cycle counter.
 */

#ifndef ESB_PROTOCOL_H__
#define ESB_PROTOCOL_H__

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* -- Pipe address (E7:E7:E7:E7:E7) --------------------------------------- */

/** Base address bytes for pipe 0 (4 bytes, prefix applied separately). */
#define ESB_BASE_ADDR_0    { 0xE7u, 0xE7u, 0xE7u, 0xE7u }

/** Pipe 0 address prefix (1 byte). */
#define ESB_ADDR_PREFIX0   { 0xE7u }

/* -- Frame field offsets -------------------------------------------------- */

#define ESB_PKT_SEQ_IDX    0u   /**< Sequence counter (1 byte)                */
#define ESB_PKT_PAT_IDX    1u   /**< Pattern index (1 byte)                   */
#define ESB_PKT_TICK_IDX   2u   /**< tick_ms, 4 bytes little-endian           */
#define ESB_PKT_LEN        6u   /**< Total frame length in bytes               */

/* -- NRF_ESB_MAX_PAYLOAD_LENGTH note ------------------------------------- */
/*
 * nrf_esb.h uses NRF_ESB_MAX_PAYLOAD_LENGTH as a compile-time constant for
 * internal buffer sizing.  It must be defined identically in every translation
 * unit that includes nrf_esb.h.  Set it via the Makefile:
 *
 *   CFLAGS += -DNRF_ESB_MAX_PAYLOAD_LENGTH=64
 *
 * 64 is a safe margin; the actual frame is only 6 bytes.
 */

#ifdef __cplusplus
}
#endif

#endif /* ESB_PROTOCOL_H__ */
