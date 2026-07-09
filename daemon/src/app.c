/**
 * @file    app.c
 * @brief   Synchronous data application for the POWERLINK MN daemon.
 *
 * This is the real-time heart of the daemon. It is called once per POWERLINK
 * cycle (registered as pfnCbSync in the direct-link configuration). It mirrors
 * the CN's inputs into shared memory and applies the client's outputs to the
 * CN, using the fixed process-image layout in pi_layout.h.
 */

#include "app.h"
#include "pi_layout.h"
#include "shm.h"

#include <oplk/oplk.h>
#include <oplk/debugstr.h>

#include <obdpi.h>

#include <stdio.h>
#include <time.h>

//------------------------------------------------------------------------------
// module local vars
//------------------------------------------------------------------------------
static PI_IN*        pProcessImageIn_l  = NULL;  /* outputs MN -> CN */
static const PI_OUT* pProcessImageOut_l = NULL;  /* inputs  CN -> MN */
static pl_shm_t*     pShm_l             = NULL;

//------------------------------------------------------------------------------
// local function prototypes
//------------------------------------------------------------------------------
static tOplkError initProcessImage(void);
static uint64_t    getMonotonicNs(void);

//============================================================================//
//            P U B L I C   F U N C T I O N S                                 //
//============================================================================//

tOplkError initApp(pl_shm_t* pShm)
{
    pShm_l = pShm;
    return initProcessImage();
}

void shutdownApp(void)
{
    tOplkError ret = oplk_freeProcessImage();

    if (ret != kErrorOk)
    {
        fprintf(stderr,
                "oplk_freeProcessImage() failed with \"%s\" (0x%04x)\n",
                debugstr_getRetValStr(ret),
                ret);
    }
}

tOplkError processSync(void)
{
    tOplkError ret;
    uint16_t   digitalIn;
    uint16_t   digitalOut;
    int        i;

    /* Wait for the SoC/sync trigger (bounded, so shutdown stays responsive). */
    ret = oplk_waitSyncEvent(100000);
    if (ret != kErrorOk)
        return ret;

    /* ---- 1) fetch inputs from the stack (CN -> MN) ---------------------- */
    ret = oplk_exchangeProcessImageOut();
    if (ret != kErrorOk)
        return ret;

    digitalIn = pProcessImageOut_l->digitalInput;

    /* ---- 2) publish inputs + liveness to shared memory (seqlock) -------- */
    shm_publish_begin(pShm_l);

    for (i = 0; i < PL_DI_COUNT; i++)
        pShm_l->di[i] = (uint8_t)((digitalIn >> i) & 0x1u);

    for (i = 0; i < PL_AI_COUNT; i++)
        pShm_l->ai[i] = pProcessImageOut_l->analogInput[i];

    pShm_l->heartbeat++;
    pShm_l->cycle_count++;
    pShm_l->timestamp_ns = getMonotonicNs();

    shm_publish_end(pShm_l);

    /* ---- 3) apply client outputs to the stack (MN -> CN) ---------------- */
    digitalOut = 0;
    for (i = 0; i < PL_DO_COUNT; i++)
    {
        if (pShm_l->dout[i])
            digitalOut |= (uint16_t)(1u << i);
    }
    pProcessImageIn_l->digitalOutput = digitalOut;

    for (i = 0; i < PL_AO_COUNT; i++)
        pProcessImageIn_l->analogOutput[i] = pShm_l->ao[i];

    ret = oplk_exchangeProcessImageIn();

    return ret;
}

//============================================================================//
//            P R I V A T E   F U N C T I O N S                               //
//============================================================================//

static tOplkError initProcessImage(void)
{
    tOplkError ret;
    UINT       errorIndex;

    printf("Allocating process image: In(outputs)=%lu Out(inputs)=%lu bytes\n",
           (unsigned long)sizeof(PI_IN),
           (unsigned long)sizeof(PI_OUT));

    ret = oplk_allocProcessImage(sizeof(PI_IN), sizeof(PI_OUT));
    if (ret != kErrorOk)
    {
        fprintf(stderr,
                "oplk_allocProcessImage() failed with \"%s\" (0x%04x)\n",
                debugstr_getRetValStr(ret),
                ret);
        return ret;
    }

    pProcessImageIn_l  = (PI_IN*)oplk_getProcessImageIn();
    pProcessImageOut_l = (const PI_OUT*)oplk_getProcessImageOut();
    if ((pProcessImageIn_l == NULL) || (pProcessImageOut_l == NULL))
    {
        fprintf(stderr, "Process image pointers are NULL!\n");
        return kErrorApiPINotAllocated;
    }

    /* Link the generic MN process-image objects (0xA000..0xA8C1) to the image.
     * This routine is configuration-independent and reused from openPOWERLINK. */
    errorIndex = obdpi_setupProcessImage();
    if (errorIndex != 0)
    {
        fprintf(stderr, "obdpi_setupProcessImage() failed at index 0x%04x\n", errorIndex);
        return kErrorApiPINotAllocated;
    }

    return kErrorOk;
}

static uint64_t getMonotonicNs(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0;

    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}
