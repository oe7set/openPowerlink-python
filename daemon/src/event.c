/**
 * @file    event.c
 * @brief   openPOWERLINK stack event handler for the MN daemon.
 *
 * Compared to the demo this handler is headless: instead of printing to a
 * console UI it keeps the shared-memory status fields (MN/CN NMT state and the
 * operational flags) up to date so Python clients can observe the network.
 */

#include "event.h"
#include "config.h"

#include <oplk/oplk.h>
#include <oplk/debugstr.h>

#include <stdio.h>
#include <string.h>

//------------------------------------------------------------------------------
// module local vars
//------------------------------------------------------------------------------
static tEventConfig instance_l;

//------------------------------------------------------------------------------
// local function prototypes
//------------------------------------------------------------------------------
static tOplkError processStateChangeEvent(const tEventNmtStateChange* pStateChange_p);
static tOplkError processErrorWarningEvent(const tEventError* pError_p);
static tOplkError processNodeEvent(const tOplkApiEventNode* pNode_p);
static tOplkError processCfmResultEvent(const tOplkApiEventCfmResult* pResult_p);
static tOplkError processCfmProgressEvent(const tCfmEventCnProgress* pProgress_p);
static void       setFlag(uint32_t flag_p, int on_p);

//============================================================================//
//            P U B L I C   F U N C T I O N S                                 //
//============================================================================//

void initEvents(const tEventConfig* pConfig)
{
    memcpy(&instance_l, pConfig, sizeof(instance_l));
}

tOplkError processEvents(tOplkApiEventType eventType_p,
                         const tOplkApiEventArg* pEventArg_p,
                         void* pUserArg_p)
{
    tOplkError ret = kErrorOk;

    (void)pUserArg_p;

    switch (eventType_p)
    {
        case kOplkApiEventNmtStateChange:
            ret = processStateChangeEvent(&pEventArg_p->nmtStateChange);
            break;

        case kOplkApiEventCriticalError:
        case kOplkApiEventWarning:
            ret = processErrorWarningEvent(&pEventArg_p->internalError);
            break;

        case kOplkApiEventNode:
            ret = processNodeEvent(&pEventArg_p->nodeEvent);
            break;

        case kOplkApiEventCfmResult:
            ret = processCfmResultEvent(&pEventArg_p->cfmResult);
            break;

        case kOplkApiEventCfmProgress:
            ret = processCfmProgressEvent(&pEventArg_p->cfmProgress);
            break;

        default:
            break;
    }

    return ret;
}

//============================================================================//
//            P R I V A T E   F U N C T I O N S                               //
//============================================================================//

static tOplkError processStateChangeEvent(const tEventNmtStateChange* pStateChange_p)
{
    tNmtState state = pStateChange_p->newNmtState;

    if (instance_l.pShm != NULL)
        __atomic_store_n(&instance_l.pShm->mn_nmt_state, (uint16_t)state, __ATOMIC_RELEASE);

    switch (state)
    {
        case kNmtGsOff:
            /* Stack shut down (CTRL-C or critical error) -> exit main loop. */
            printf("[powerlinkd] MN reached NMT_GS_OFF\n");
            setFlag(PL_FLAG_STACK_RUNNING | PL_FLAG_MN_OPERATIONAL, 0);
            if (instance_l.pfGsOff != NULL)
                *instance_l.pfGsOff = TRUE;
            return kErrorShutdown;

        case kNmtMsOperational:
            printf("[powerlinkd] MN is OPERATIONAL\n");
            setFlag(PL_FLAG_MN_OPERATIONAL | PL_FLAG_STACK_RUNNING, 1);
            break;

        default:
            printf("[powerlinkd] MN state: %s\n", debugstr_getNmtStateStr(state));
            setFlag(PL_FLAG_STACK_RUNNING, 1);
            setFlag(PL_FLAG_MN_OPERATIONAL, 0);
            break;
    }

    return kErrorOk;
}

static tOplkError processErrorWarningEvent(const tEventError* pError_p)
{
    fprintf(stderr,
            "[powerlinkd] stack error/warning: %s (0x%04x)\n",
            debugstr_getRetValStr(pError_p->oplkError),
            pError_p->oplkError);

    return kErrorOk;
}

static tOplkError processNodeEvent(const tOplkApiEventNode* pNode_p)
{
    switch (pNode_p->nodeEvent)
    {
        case kNmtNodeEventFound:
            printf("[powerlinkd] found node %u\n", pNode_p->nodeId);
            break;

        case kNmtNodeEventNmtState:
            printf("[powerlinkd] node %u state: %s\n",
                   pNode_p->nodeId,
                   debugstr_getNmtStateStr(pNode_p->nmtState));

            if ((pNode_p->nodeId == PL_CN_NODE_ID) && (instance_l.pShm != NULL))
            {
                __atomic_store_n(&instance_l.pShm->cn_nmt_state,
                                 (uint16_t)pNode_p->nmtState,
                                 __ATOMIC_RELEASE);
                setFlag(PL_FLAG_CN_OPERATIONAL,
                        (pNode_p->nmtState == kNmtCsOperational) ? 1 : 0);
            }
            break;

        case kNmtNodeEventError:
            /* The CN posted an NMT/emergency error. errorCode is an EPL error
             * code (E_xxx from EPL); print it so the cause is visible. */
            fprintf(stderr,
                    "[powerlinkd] node %u reported an error: errorCode 0x%04X\n",
                    pNode_p->nodeId,
                    pNode_p->errorCode);
            break;

        default:
            break;
    }

    return kErrorOk;
}

static tOplkError processCfmResultEvent(const tOplkApiEventCfmResult* pResult_p)
{
    switch (pResult_p->nodeCommand)
    {
        case kNmtNodeCommandConfOk:
            printf("[powerlinkd] node %u: configuration OK\n", pResult_p->nodeId);
            break;

        case kNmtNodeCommandConfErr:
            fprintf(stderr, "[powerlinkd] node %u: configuration ERROR\n", pResult_p->nodeId);
            break;

        default:
            break;
    }

    return kErrorOk;
}

static tOplkError processCfmProgressEvent(const tCfmEventCnProgress* pProgress_p)
{
    /* Report which object the CFM is downloading and, crucially, the SDO abort
     * code if the CN rejects one -- this pinpoints the offending CDC record. */
    if ((pProgress_p->sdoAbortCode != 0) || (pProgress_p->error != kErrorOk))
    {
        fprintf(stderr,
                "[powerlinkd] node %u CFM download REJECTED at object "
                "0x%04X/%02X: SDO abort 0x%08X, error %s (0x%04X) "
                "[%zu/%zu bytes]\n",
                pProgress_p->nodeId,
                pProgress_p->objectIndex,
                pProgress_p->objectSubIndex,
                pProgress_p->sdoAbortCode,
                debugstr_getRetValStr(pProgress_p->error),
                pProgress_p->error,
                pProgress_p->bytesDownloaded,
                pProgress_p->totalNumberOfBytes);
    }
    else
    {
        /* Trace every object as it is downloaded so we can see the LAST one the
         * CN accepted before it drops off the bus (E_NMT_NO_STATUS_RES). */
        printf("[powerlinkd]   CFM -> node %u write 0x%04X/%02X [%zu/%zu bytes]\n",
               pProgress_p->nodeId,
               pProgress_p->objectIndex,
               pProgress_p->objectSubIndex,
               pProgress_p->bytesDownloaded,
               pProgress_p->totalNumberOfBytes);
    }

    return kErrorOk;
}

static void setFlag(uint32_t flag_p, int on_p)
{
    uint32_t cur;

    if (instance_l.pShm == NULL)
        return;

    cur = __atomic_load_n(&instance_l.pShm->flags, __ATOMIC_ACQUIRE);
    if (on_p)
        cur |= flag_p;
    else
        cur &= ~flag_p;
    __atomic_store_n(&instance_l.pShm->flags, cur, __ATOMIC_RELEASE);
}
