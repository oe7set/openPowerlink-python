/**
 * @file    shm.h
 * @brief   POSIX shared-memory management for the POWERLINK daemon.
 *
 * Creates/maps the /dev/shm/powerlink_io region and provides seqlock helpers
 * used by the synchronous data handler to publish inputs/status atomically.
 */

#ifndef POWERLINKD_SHM_H_
#define POWERLINKD_SHM_H_

#include "powerlink_shm.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Create (or re-create) and map the shared-memory region.
 *
 * The region is truncated to sizeof(pl_shm_t), zero-initialised and stamped
 * with magic/version. World read/write permissions are applied so an
 * unprivileged client (Python GUI) can attach while the daemon runs as root.
 *
 * @return Pointer to the mapped region, or NULL on failure (errno set).
 */
pl_shm_t* shm_create(void);

/**
 * @brief Unmap and unlink the shared-memory region.
 * @param pShm  Pointer previously returned by shm_create() (may be NULL).
 */
void shm_destroy(pl_shm_t* pShm);

/**
 * @brief Begin a consistent update of the input/status area (seqlock write).
 *
 * Makes in_seq odd and issues a memory barrier. Call shm_publish_end() when
 * the input/status fields have been written.
 */
static inline void shm_publish_begin(pl_shm_t* pShm)
{
    __atomic_add_fetch(&pShm->in_seq, 1, __ATOMIC_RELEASE);
    __atomic_thread_fence(__ATOMIC_RELEASE);
}

/**
 * @brief Finish a consistent update of the input/status area (seqlock write).
 */
static inline void shm_publish_end(pl_shm_t* pShm)
{
    __atomic_thread_fence(__ATOMIC_RELEASE);
    __atomic_add_fetch(&pShm->in_seq, 1, __ATOMIC_RELEASE);
}

#ifdef __cplusplus
}
#endif

#endif /* POWERLINKD_SHM_H_ */
