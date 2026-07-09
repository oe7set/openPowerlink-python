/**
 * @file    config.h
 * @brief   Compile-time defaults for the POWERLINK daemon.
 *
 * All of these can be overridden at runtime via command-line options
 * (see powerlinkd.c). They only provide sensible defaults for this project.
 */

#ifndef POWERLINKD_CONFIG_H_
#define POWERLINKD_CONFIG_H_

/** Default Ethernet interface the MN runs on. */
#define PL_DEFAULT_DEV_NAME     "eth0"

/** Default path of the concise device configuration (network config). */
#define PL_DEFAULT_CDC_FILE     "mnobd.cdc"

/** MN node-ID (0xF0 = 240, the standard openPOWERLINK MN node-ID). */
#define PL_MN_NODE_ID           0xF0

/** Controlled-node ID of the B&R X20 BC8083 (hardware rotary switch = 1). */
#define PL_CN_NODE_ID           1

/**
 * Default POWERLINK cycle length in microseconds used for stack error
 * detection. The AUTHORITATIVE cycle time comes from object 0x1006 in the
 * loaded CDC (the MN stack is built with CONFIG_CFM_CONFIGURE_CYCLE_LENGTH),
 * so this value is a fallback only.
 */
#define PL_DEFAULT_CYCLE_US     5000

/** MN IP address base (host part is replaced by the node-ID). */
#define PL_IP_ADDR              0xC0A86401u   /* 192.168.100.1  */
#define PL_SUBNET_MASK          0xFFFFFF00u   /* 255.255.255.0  */
#define PL_DEFAULT_GATEWAY      0xC0A864FEu   /* 192.168.100.254 */

#endif /* POWERLINKD_CONFIG_H_ */
