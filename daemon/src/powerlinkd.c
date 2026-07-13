/**
 * @file    powerlinkd.c
 * @brief   openPOWERLINK Managing-Node daemon for a B&R X20 BC8083 node.
 *
 * Headless production daemon derived from the openPOWERLINK `demo_mn_console`.
 * It runs the MN stack on a fixed Ethernet interface, loads the concise device
 * configuration (mnobd.cdc) and exchanges the process image with a POSIX
 * shared-memory region (see app.c / powerlink_shm.h) that Python clients use.
 *
 * Build model: the complete MN library (liboplkmn, direct-link) is linked in,
 * so the stack calls processSync() directly from its own sync context.
 *
 * Requires CAP_NET_RAW + CAP_NET_ADMIN (run as root or grant the caps).
 */

#include "app.h"
#include "event.h"
#include "shm.h"
#include "config.h"

#include <oplk/oplk.h>
#include <oplk/debugstr.h>

#include <system/system.h>
#include <obdcreate/obdcreate.h>

#include <unistd.h>
#include <sys/mman.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

//------------------------------------------------------------------------------
// local types
//------------------------------------------------------------------------------
typedef struct
{
    char     devName[128];
    char     cdcFile[256];
    uint32_t cycleUs;
} tOptions;

//------------------------------------------------------------------------------
// module local vars
//------------------------------------------------------------------------------
static BOOL      fGsOff_l = FALSE;
static pl_shm_t* pShm_l   = NULL;

//------------------------------------------------------------------------------
// local function prototypes
//------------------------------------------------------------------------------
static int        getOptions(int argc, char* argv[], tOptions* pOpts);
static tOplkError initPowerlink(const tOptions* pOpts);
static void       shutdownPowerlink(void);
static void       loopMain(void);

//============================================================================//
//            P U B L I C   F U N C T I O N S                                 //
//============================================================================//

int main(int argc, char* argv[])
{
    tOplkError   ret;
    tOptions     opts;
    tEventConfig eventConfig;

    if (getOptions(argc, argv, &opts) < 0)
        return 1;

    printf("----------------------------------------------------\n");
    printf("openPOWERLINK MN daemon (powerlinkd)\n");
    printf("Stack version : %s\n", oplk_getVersionString());
    printf("Interface     : %s\n", opts.devName);
    printf("CDC file      : %s\n", opts.cdcFile);
    printf("Cycle (us)    : %u (CDC 0x1006 is authoritative)\n", opts.cycleUs);
    printf("----------------------------------------------------\n");

    /* Set RT scheduling / affinity and install SIGINT/SIGTERM handlers. */
    if (system_init() != 0)
    {
        fprintf(stderr, "system_init() failed!\n");
        return 1;
    }

    /* Lock all memory to avoid page faults in the RT path (best effort). */
    if (mlockall(MCL_CURRENT | MCL_FUTURE) != 0)
        fprintf(stderr, "Warning: mlockall() failed (continuing without it)\n");

    /* Create the shared-memory region before the stack starts producing data. */
    pShm_l = shm_create();
    if (pShm_l == NULL)
    {
        fprintf(stderr, "Failed to create shared memory!\n");
        system_exit();
        return 1;
    }

    memset(&eventConfig, 0, sizeof(eventConfig));
    eventConfig.pfGsOff = &fGsOff_l;
    eventConfig.pShm    = pShm_l;
    initEvents(&eventConfig);

    /* Supervisor loop: (re)initialise the whole stack and run until it either
     * shuts down cleanly (SIGTERM) or hits a critical error. On a critical
     * error we tear down and rebuild rather than exiting, so a transient fault
     * (CN drop, link glitch, config abort) never leaves the daemon dead. */
    while (system_getTermSignalState() == FALSE)
    {
        ret = initPowerlink(&opts);
        if (ret == kErrorOk)
            ret = initApp(pShm_l);

        if (ret == kErrorOk)
            loopMain();

        /* Always tear the stack back down before a retry (or before exit). */
        shutdownApp();
        shutdownPowerlink();

        if (system_getTermSignalState() != FALSE)
            break;

        fprintf(stderr,
                "[powerlinkd] stack stopped (last ret 0x%04x); "
                "restarting in 2s...\n", ret);
        /* Clear the liveness/operational flags so Python clients see the gap. */
        __atomic_store_n(&pShm_l->flags, 0u, __ATOMIC_RELEASE);
        system_msleep(2000);
    }

    shm_destroy(pShm_l);
    system_exit();

    return 0;
}

//============================================================================//
//            P R I V A T E   F U N C T I O N S                               //
//============================================================================//

static tOplkError initPowerlink(const tOptions* pOpts)
{
    tOplkError        ret;
    tOplkApiInitParam initParam;
    static char       devName[128];

    strncpy(devName, pOpts->devName, sizeof(devName) - 1);
    devName[sizeof(devName) - 1] = '\0';

    memset(&initParam, 0, sizeof(initParam));
    initParam.sizeOfInitParam = sizeof(initParam);

    initParam.hwParam.pDevName = devName;
    initParam.nodeId           = PL_MN_NODE_ID;
    initParam.ipAddress        = (0xFFFFFF00u & PL_IP_ADDR) | initParam.nodeId;

    /* All-zero MAC -> Edrv uses the real hardware address of the interface. */
    memset(initParam.aMacAddress, 0, sizeof(initParam.aMacAddress));

    initParam.fAsyncOnly           = FALSE;
    initParam.featureFlags         = UINT_MAX;
    initParam.cycleLen             = pOpts->cycleUs;   /* error detection; CDC overrides */
    initParam.isochrTxMaxPayload   = 256;
    initParam.isochrRxMaxPayload   = 1490;
    initParam.presMaxLatency       = 50000;
    initParam.preqActPayloadLimit  = 36;
    initParam.presActPayloadLimit  = 36;
    initParam.asndMaxLatency       = 150000;
    initParam.multiplCylceCnt      = 0;
    initParam.asyncMtu             = 1500;
    initParam.prescaler            = 2;
    initParam.lossOfFrameTolerance = 500000;
    initParam.asyncSlotTimeout     = 3000000;
    initParam.waitSocPreq          = 1000;
    initParam.deviceType           = UINT_MAX;
    initParam.vendorId             = UINT_MAX;
    initParam.productCode          = UINT_MAX;
    initParam.revisionNumber       = UINT_MAX;
    initParam.serialNumber         = UINT_MAX;
    initParam.subnetMask           = PL_SUBNET_MASK;
    initParam.defaultGateway       = PL_DEFAULT_GATEWAY;
    sprintf((char*)initParam.sHostname, "%02x-%08x", initParam.nodeId, initParam.vendorId);
    initParam.syncNodeId           = C_ADR_SYNC_ON_SOA;
    initParam.fSyncOnPrcNode       = FALSE;

    /* Callbacks: event handler + direct-link synchronous data handler. */
    initParam.pfnCbEvent = processEvents;
    initParam.pfnCbSync  = processSync;

    ret = obdcreate_initObd(&initParam.obdInitParam);
    if (ret != kErrorOk)
    {
        fprintf(stderr, "obdcreate_initObd() failed: %s (0x%04x)\n",
                debugstr_getRetValStr(ret), ret);
        return ret;
    }

    ret = oplk_initialize();
    if (ret != kErrorOk)
    {
        fprintf(stderr, "oplk_initialize() failed: %s (0x%04x)\n",
                debugstr_getRetValStr(ret), ret);
        return ret;
    }

    ret = oplk_create(&initParam);
    if (ret != kErrorOk)
    {
        fprintf(stderr, "oplk_create() failed: %s (0x%04x)\n",
                debugstr_getRetValStr(ret), ret);
        return ret;
    }

    ret = oplk_setCdcFilename(pOpts->cdcFile);
    if (ret != kErrorOk)
    {
        fprintf(stderr, "oplk_setCdcFilename() failed: %s (0x%04x)\n",
                debugstr_getRetValStr(ret), ret);
        return ret;
    }

    return kErrorOk;
}

static void loopMain(void)
{
    tOplkError ret;

    /* Start the NMT state machine (reads the CDC, boots the CN). */
    ret = oplk_execNmtCommand(kNmtEventSwReset);
    if (ret != kErrorOk)
    {
        fprintf(stderr, "oplk_execNmtCommand(SwReset) failed: %s (0x%04x)\n",
                debugstr_getRetValStr(ret), ret);
        return;
    }

    printf("[powerlinkd] running. Send SIGTERM/SIGINT to stop.\n");

    /* With the direct-link stack, processSync() is driven by the stack's own
     * sync context; this loop only supervises liveness and termination. */
    while (TRUE)
    {
        if (system_getTermSignalState() != FALSE)
        {
            printf("[powerlinkd] termination signal received, shutting down...\n");
            break;
        }

        if (oplk_checkKernelStack() == FALSE)
        {
            fprintf(stderr, "[powerlinkd] kernel stack has gone, exiting!\n");
            break;
        }

        if (fGsOff_l != FALSE)
            break;

        system_msleep(100);
    }
}

static void shutdownPowerlink(void)
{
    UINT       i;
    tOplkError ret;

    fGsOff_l = FALSE;

    /* Halt the NMT state machine so POWERLINK frame processing stops. */
    ret = oplk_execNmtCommand(kNmtEventSwitchOff);
    if (ret != kErrorOk)
    {
        fprintf(stderr, "oplk_execNmtCommand(SwitchOff) failed: %s (0x%04x)\n",
                debugstr_getRetValStr(ret), ret);
    }

    /* Wait (bounded) for the stack to reach NMT_GS_OFF. */
    for (i = 0; i < 1000; i++)
    {
        if (fGsOff_l)
            break;
        system_msleep(10);
    }

    printf("[powerlinkd] stack is off, cleaning up.\n");
    oplk_destroy();
    oplk_exit();
}

static int getOptions(int argc, char* argv[], tOptions* pOpts)
{
    int opt;

    strncpy(pOpts->devName, PL_DEFAULT_DEV_NAME, sizeof(pOpts->devName) - 1);
    pOpts->devName[sizeof(pOpts->devName) - 1] = '\0';
    strncpy(pOpts->cdcFile, PL_DEFAULT_CDC_FILE, sizeof(pOpts->cdcFile) - 1);
    pOpts->cdcFile[sizeof(pOpts->cdcFile) - 1] = '\0';
    pOpts->cycleUs = PL_DEFAULT_CYCLE_US;

    while ((opt = getopt(argc, argv, "d:c:y:h")) != -1)
    {
        switch (opt)
        {
            case 'd':
                strncpy(pOpts->devName, optarg, sizeof(pOpts->devName) - 1);
                pOpts->devName[sizeof(pOpts->devName) - 1] = '\0';
                break;

            case 'c':
                strncpy(pOpts->cdcFile, optarg, sizeof(pOpts->cdcFile) - 1);
                pOpts->cdcFile[sizeof(pOpts->cdcFile) - 1] = '\0';
                break;

            case 'y':
                pOpts->cycleUs = (uint32_t)strtoul(optarg, NULL, 10);
                break;

            case 'h':
            default:
                printf("Usage: %s [-d DEV] [-c CDC-FILE] [-y CYCLE_US]\n", argv[0]);
                printf("  -d DEV       Ethernet interface (default: %s)\n", PL_DEFAULT_DEV_NAME);
                printf("  -c CDC-FILE  Concise device configuration (default: %s)\n", PL_DEFAULT_CDC_FILE);
                printf("  -y CYCLE_US  Cycle length hint in us (default: %u)\n", PL_DEFAULT_CYCLE_US);
                return -1;
        }
    }

    return 0;
}
