/**
 * @file    pi_layout.h
 * @brief   Fixed POWERLINK process-image layout for the B&R X20 BC8083 node.
 *
 * These two structs overlay the process-image memory that the openPOWERLINK
 * stack allocates via oplk_allocProcessImage(). They MUST match, byte for byte,
 * the PDO mapping described by the loaded `mnobd.cdc` (and the generated
 * `xap.h`). Because our bootstrap generator (`config-tools/gen_config.py`)
 * emits both the CDC and a matching `xap.h` from the SAME module description,
 * this layout is consistent by construction.
 *
 * If you instead generate the configuration with openCONFIGURATOR, map the
 * channels in this order (inputs: DI then AI; outputs: DO then AO) so the byte
 * offsets match -- otherwise adjust the offsets here to match the generated
 * `xap.xml`/`xap.h`.
 *
 * Direction reminder (openPOWERLINK convention):
 *   PI_OUT == oplk_getProcessImageOut() == data the MN reads FROM the CNs (inputs)
 *   PI_IN  == oplk_getProcessImageIn()  == data the MN writes TO   the CNs (outputs)
 */

#ifndef PI_LAYOUT_H_
#define PI_LAYOUT_H_

#include <stdint.h>

#pragma pack(push, 1)

/** Inputs read from the CN (BC8083 -> MN): DI9371 + AI4622. */
typedef struct
{
    uint16_t digitalInput;   /**< X20 DI 9371: bit0..11 = DI channel 0..11 */
    int16_t  analogInput[4]; /**< X20 AI 4622: raw INT16 per channel        */
    uint8_t  padding[2];     /**< align total size to 4-byte boundary       */
} PI_OUT;

/** Outputs written to the CN (MN -> BC8083): DO9322 + AO4622. */
typedef struct
{
    uint16_t digitalOutput;  /**< X20 DO 9322: bit0..11 = DO channel 0..11 */
    int16_t  analogOutput[4];/**< X20 AO 4622: raw INT16 per channel        */
    uint8_t  padding[2];     /**< align total size to 4-byte boundary       */
} PI_IN;

#pragma pack(pop)

#endif /* PI_LAYOUT_H_ */
