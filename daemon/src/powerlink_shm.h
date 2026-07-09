/**
 * @file    powerlink_shm.h
 * @brief   Shared-memory contract between the POWERLINK daemon (C) and clients (Python).
 *
 * This header is the SINGLE SOURCE OF TRUTH for the layout of the POSIX shared
 * memory region `/dev/shm/powerlink_io`. The C daemon (`powerlinkd`) is the
 * only writer of the input/status area; a client (the Python `powerlink_io`
 * package, the CLI or the PySide6 GUI) mirrors this exact layout via
 * `ctypes.Structure` and is the only writer of the output area.
 *
 * Design notes
 * ------------
 *  - The struct is deliberately DECOUPLED from the openCONFIGURATOR-generated
 *    `xap.h`. The daemon translates the (fragile, auto-named) process-image
 *    fields into the stable fields below. Clients therefore never depend on
 *    openCONFIGURATOR naming.
 *  - `#pragma pack(1)` guarantees a byte-exact, compiler-independent layout so
 *    the Python ctypes mirror matches 1:1. All multi-byte fields are
 *    little-endian (x86_64 target).
 *  - Consistency for the input/status area uses a seqlock (`in_seq`): the daemon
 *    increments it to an odd value before writing and to an even value after.
 *    A reader retries while it is odd or changed. See shm.h for helpers.
 *  - Analog values are transported RAW (signed 16-bit, exactly as delivered by
 *    the B&R module). Engineering-unit scaling (Volt/mA) is done in the client.
 *
 * Hardware mapping (B&R X20 BC8083, node-ID 1):
 *   di[0..11]  : X20 DI 9371  (12 digital inputs)   -- CN -> MN
 *   ai[0..3]   : X20 AI 4622  (4 analog inputs)      -- CN -> MN
 *   dout[0..11]: X20 DO 9322  (12 digital outputs)   -- MN -> CN
 *   ao[0..3]   : X20 AO 4622  (4 analog outputs)     -- MN -> CN
 */

#ifndef POWERLINK_SHM_H_
#define POWERLINK_SHM_H_

#include <stdint.h>

/** POSIX shared-memory object name (maps to /dev/shm/powerlink_io). */
#define PL_SHM_NAME     "/powerlink_io"

/** Magic value ('P','L','K','1') identifying a valid, initialised region. */
#define PL_SHM_MAGIC    0x504C4B31u

/** Layout version. Bump on any incompatible change to this struct. */
#define PL_SHM_VERSION  1u

/** Number of channels per module (fixed for this hardware set). */
#define PL_DI_COUNT     12
#define PL_DO_COUNT     12
#define PL_AI_COUNT     4
#define PL_AO_COUNT     4

/* Bit flags for pl_shm_t.flags */
#define PL_FLAG_CN_OPERATIONAL  0x0001u  /**< CN reached NMT state OPERATIONAL   */
#define PL_FLAG_MN_OPERATIONAL  0x0002u  /**< MN reached NMT state OPERATIONAL   */
#define PL_FLAG_STACK_RUNNING   0x0004u  /**< openPOWERLINK stack is running     */

#pragma pack(push, 1)
/**
 * @brief Shared I/O image exchanged between daemon and clients.
 *
 * Writer responsibilities:
 *   - daemon: magic, version, in_seq, heartbeat, cycle_count, timestamp_ns,
 *             mn_nmt_state, cn_nmt_state, flags, di[], ai[]
 *   - client: out_seq, dout[], ao[]
 */
typedef struct
{
    /* ---- header / status (daemon-owned) ------------------------------- */
    uint32_t magic;          /**< PL_SHM_MAGIC once initialised            */
    uint32_t version;        /**< PL_SHM_VERSION                           */
    uint32_t in_seq;         /**< seqlock for input+status (even = stable) */
    uint32_t out_seq;        /**< incremented by client on each output write */
    uint32_t heartbeat;      /**< ++ every POWERLINK cycle (liveness)      */
    uint32_t flags;          /**< PL_FLAG_* bit field                      */
    uint16_t mn_nmt_state;   /**< raw MN NMT state code                    */
    uint16_t cn_nmt_state;   /**< raw CN (BC8083) NMT state code           */
    uint64_t cycle_count;    /**< total processed cycles                   */
    uint64_t timestamp_ns;   /**< CLOCK_MONOTONIC of last cycle, ns        */

    /* ---- inputs: CN -> MN (daemon-owned) ------------------------------ */
    uint8_t  di[PL_DI_COUNT];   /**< 0/1 per digital input channel         */
    int16_t  ai[PL_AI_COUNT];   /**< raw INT16 analog input value          */

    /* ---- outputs: MN -> CN (client-owned) ----------------------------- */
    uint8_t  dout[PL_DO_COUNT]; /**< 0/1 per digital output channel        */
    int16_t  ao[PL_AO_COUNT];   /**< raw INT16 analog output value         */
} pl_shm_t;
#pragma pack(pop)

#endif /* POWERLINK_SHM_H_ */
