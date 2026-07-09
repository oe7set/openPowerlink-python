/**
 * @file    event.h
 * @brief   openPOWERLINK stack event handler for the MN daemon.
 */

#ifndef POWERLINKD_EVENT_H_
#define POWERLINKD_EVENT_H_

#include <oplk/oplk.h>
#include "powerlink_shm.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Configuration passed to the event module.
 */
typedef struct
{
    BOOL*     pfGsOff;  /**< Set to TRUE when the stack reached NMT_GS_OFF.   */
    pl_shm_t* pShm;     /**< Shared memory to publish MN/CN status into.      */
} tEventConfig;

/** @brief Initialise the event module with the given configuration. */
void initEvents(const tEventConfig* pConfig);

/**
 * @brief Stack event handler (registered as pfnCbEvent).
 * @return tOplkError error code (kErrorShutdown requests a stack shutdown).
 */
tOplkError processEvents(tOplkApiEventType eventType_p,
                         const tOplkApiEventArg* pEventArg_p,
                         void* pUserArg_p);

#ifdef __cplusplus
}
#endif

#endif /* POWERLINKD_EVENT_H_ */
