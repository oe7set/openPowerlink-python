/**
 * @file    app.h
 * @brief   Synchronous data application: process image <-> shared memory.
 */

#ifndef POWERLINKD_APP_H_
#define POWERLINKD_APP_H_

#include <oplk/oplk.h>
#include "powerlink_shm.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialise the synchronous data application.
 *
 * Allocates the process image, links it to the object dictionary and stores
 * the shared-memory pointer used by processSync().
 *
 * @param[in] pShm  Mapped shared-memory region (must not be NULL).
 * @return tOplkError error code.
 */
tOplkError initApp(pl_shm_t* pShm);

/** @brief Shut down the synchronous data application (frees process image). */
void shutdownApp(void);

/**
 * @brief Synchronous data handler (registered as the stack sync callback).
 *
 * Each POWERLINK cycle: reads inputs (DI/AI) from the CN into shared memory
 * and writes outputs (DO/AO) from shared memory to the CN.
 *
 * @return tOplkError error code.
 */
tOplkError processSync(void);

#ifdef __cplusplus
}
#endif

#endif /* POWERLINKD_APP_H_ */
