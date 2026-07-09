#!/usr/bin/env python3
"""Bootstrap generator for the openPOWERLINK MN network configuration.

It emits, from a simple declarative description of ONE controlled node (the
B&R X20 BC8083 and its I/O modules):

  * ``mnobd.cdc``  -- binary concise device configuration loaded by the daemon
  * ``xap.h``      -- C process-image structs matching the daemon's pi_layout.h
  * ``mnobd.txt``  -- human-readable dump of the CDC for review

Why this exists
---------------
The authoritative way to produce these files is the openCONFIGURATOR tool with
the vendor's XDD device descriptions (see ``openconfigurator/README.md``). This
generator is a *bootstrap* so you can bring the bus up without that tool. It
reproduces, byte for byte, the record format that openCONFIGURATOR emits (as
observed in the reference project ``Demo_3CN``) and extends the single generic
CN mapping to cover the DI/DO/AI/AO module set.

.. warning::
   This is best-effort. The digital path closely follows the proven demo; the
   analog mapping and payload limits should be **verified against the real
   BC8083** (use Wireshark and check the CN reaches OPERATIONAL). Vendor XDDs
   may require additional/renamed objects. Treat the output as a starting point.

CDC binary format (little-endian)
---------------------------------
  ``[uint32 entryCount]`` followed by ``entryCount`` records::

      [uint16 index][uint8 subindex][uint32 size][size bytes value]

  A per-CN configuration is one record whose index is ``0x1F22`` and whose value
  is itself a concise DCF blob: ``[uint32 subEntryCount]`` + sub-records in the
  same layout. Integer values are stored little-endian.

PDO mapping value (64-bit) layout, from LSB::

      bits  0..15 : object index
      bits 16..23 : object subindex
      bits 24..31 : reserved (0)
      bits 32..47 : bit offset within the PDO payload
      bits 48..63 : bit length
"""

from __future__ import annotations

import argparse
import struct
import sys
from dataclasses import dataclass
from pathlib import Path

# --------------------------------------------------------------------------- #
# Standardised CiA401 object indices for generic digital/analog I/O.
# --------------------------------------------------------------------------- #
IDX_DIGITAL_INPUT = 0x6000   # UInt8   sub-channels, CN -> MN (TPDO)
IDX_DIGITAL_OUTPUT = 0x6200  # UInt8   sub-channels, MN -> CN (RPDO)
IDX_ANALOG_INPUT = 0x6401    # Int16   sub-channels, CN -> MN (TPDO)
IDX_ANALOG_OUTPUT = 0x6411   # Int16   sub-channels, MN -> CN (RPDO)

# MN aggregate process-image objects (see apps/common/objdicts/CiA302-4_MN).
MN_PI_IN_U8 = 0xA040    # input  PI, 1-byte entries  (digital inputs from CN)
MN_PI_IN_I16 = 0xA0C0   # input  PI, 2-byte entries  (analog inputs from CN)
MN_PI_OUT_U8 = 0xA4C0   # output PI, 1-byte entries  (digital outputs to CN)
MN_PI_OUT_I16 = 0xA540  # output PI, 2-byte entries  (analog outputs to CN)

# Configuration date/time constants copied from the reference project. They are
# only used for CFM "verify configuration" bookkeeping and are otherwise inert.
CONF_DATE = 0x00003124
CONF_TIME = 0x03735955


@dataclass
class NetworkConfig:
    """Declarative description of the (single) controlled node."""

    mn_node_id: int = 240
    cn_node_id: int = 1
    cycle_us: int = 5000
    di_count: int = 12   # X20 DI 9371
    do_count: int = 12   # X20 DO 9322
    ai_count: int = 4    # X20 AI 4622
    ao_count: int = 4    # X20 AO 4622
    # Payload limits (bytes) reserved in PReq/PRes frames. Generous defaults.
    preq_payload: int = 36
    pres_payload: int = 36

    @property
    def di_bytes(self) -> int:
        return (self.di_count + 7) // 8

    @property
    def do_bytes(self) -> int:
        return (self.do_count + 7) // 8


# --------------------------------------------------------------------------- #
# Low-level record builders
# --------------------------------------------------------------------------- #
def _mapping_value(index: int, sub: int, bit_offset: int, bit_length: int) -> int:
    return (index & 0xFFFF) | ((sub & 0xFF) << 16) | ((bit_offset & 0xFFFF) << 32) \
        | ((bit_length & 0xFFFF) << 48)


class Record:
    """A single object-write record ``[index][sub][size][value]``."""

    def __init__(self, index: int, sub: int, value: bytes):
        self.index = index
        self.sub = sub
        self.value = value

    def to_bytes(self) -> bytes:
        return struct.pack("<HBI", self.index, self.sub, len(self.value)) + self.value

    def to_text(self) -> str:
        # Values are shown MSB-first (big-endian) like openCONFIGURATOR's dump.
        val_be = self.value[::-1].hex().upper()
        return f"{self.index:04X}\t{self.sub:02X}\t{len(self.value):08X}\t{val_be}"


def u8(v: int) -> bytes:
    return struct.pack("<B", v & 0xFF)


def u16(v: int) -> bytes:
    return struct.pack("<H", v & 0xFFFF)


def u32(v: int) -> bytes:
    return struct.pack("<I", v & 0xFFFFFFFF)


def u64(v: int) -> bytes:
    return struct.pack("<Q", v & 0xFFFFFFFFFFFFFFFF)


# --------------------------------------------------------------------------- #
# Concise DCF for the controlled node (value of object 0x1F22/<nodeId>)
# --------------------------------------------------------------------------- #
def build_cn_dcf(cfg: NetworkConfig) -> list[Record]:
    """Build the per-CN configuration (mapping etc.) as a list of records."""
    recs: list[Record] = []

    # Disable PDO processing while remapping.
    recs.append(Record(0x1600, 0x00, u8(0)))
    recs.append(Record(0x1A00, 0x00, u8(0)))

    # Cycle length + CFM verify bookkeeping + error thresholds + loss tolerance.
    recs.append(Record(0x1006, 0x00, u32(cfg.cycle_us)))
    recs.append(Record(0x1020, 0x01, u32(CONF_DATE)))
    recs.append(Record(0x1020, 0x02, u32(CONF_TIME)))
    recs.append(Record(0x1C0B, 0x03, u32(0x50)))
    recs.append(Record(0x1C0D, 0x03, u32(0x50)))
    recs.append(Record(0x1C14, 0x00, u32(0x02FAF080)))
    recs.append(Record(0x1F98, 0x04, u16(cfg.preq_payload)))
    recs.append(Record(0x1F98, 0x05, u16(cfg.pres_payload)))

    # RPDO mapping: outputs the CN receives from the MN (DO then AO).
    rpdo_sub = 0
    bit_off = 0
    for ch in range(cfg.do_bytes):
        rpdo_sub += 1
        recs.append(Record(0x1600, rpdo_sub,
                            u64(_mapping_value(IDX_DIGITAL_OUTPUT, ch + 1, bit_off, 8))))
        bit_off += 8
    for ch in range(cfg.ao_count):
        rpdo_sub += 1
        recs.append(Record(0x1600, rpdo_sub,
                            u64(_mapping_value(IDX_ANALOG_OUTPUT, ch + 1, bit_off, 16))))
        bit_off += 16

    # TPDO mapping: inputs the CN sends to the MN (DI then AI).
    tpdo_sub = 0
    bit_off = 0
    for ch in range(cfg.di_bytes):
        tpdo_sub += 1
        recs.append(Record(0x1A00, tpdo_sub,
                            u64(_mapping_value(IDX_DIGITAL_INPUT, ch + 1, bit_off, 8))))
        bit_off += 8
    for ch in range(cfg.ai_count):
        tpdo_sub += 1
        recs.append(Record(0x1A00, tpdo_sub,
                            u64(_mapping_value(IDX_ANALOG_INPUT, ch + 1, bit_off, 16))))
        bit_off += 16

    # Re-enable PDO processing with the new entry counts.
    recs.append(Record(0x1600, 0x00, u8(rpdo_sub)))
    recs.append(Record(0x1A00, 0x00, u8(tpdo_sub)))

    return recs


def encode_dcf(records: list[Record]) -> bytes:
    """Encode a list of records as a concise DCF blob (count + records)."""
    body = b"".join(r.to_bytes() for r in records)
    return u32(len(records)) + body


# --------------------------------------------------------------------------- #
# Full MN CDC
# --------------------------------------------------------------------------- #
def build_mn_cdc(cfg: NetworkConfig) -> tuple[list[Record], list[Record]]:
    """Build the complete MN CDC. Returns (top_level_records, cn_dcf_records).

    The CN DCF records are returned separately so the text dump can expand them.
    """
    n = cfg.cn_node_id
    top: list[Record] = []

    # 1) Assign the CN node-ID (mandatory node, node exists + is a CN).
    top.append(Record(0x1F81, n, u32(0x00000007)))

    # 2) Clear the MN's own aggregate PDO mappings before (re)configuring.
    top.append(Record(0x1600, 0x00, u8(0)))
    top.append(Record(0x1A00, 0x00, u8(0)))

    # 3) MN cycle + timing/identity bookkeeping (mirrors the reference project).
    top.append(Record(0x1006, 0x00, u32(cfg.cycle_us)))
    top.append(Record(0x1C02, 0x03, u32(0x28)))
    top.append(Record(0x1C09, n, u32(0x28)))
    top.append(Record(0x1C14, 0x00, u32(0x02FAF080)))
    top.append(Record(0x1F26, n, u32(CONF_DATE)))
    top.append(Record(0x1F27, n, u32(CONF_TIME)))
    top.append(Record(0x1F8A, 0x02, u32(0x0007A120)))
    top.append(Record(0x1F92, n, u32(0x00030D40)))

    # 4) MN aggregate PDO mapping: link the CN's data to MN PI objects.
    #    RPDO (MN receives PRes = CN inputs)  -> input  PI objects
    #    TPDO (MN sends PReq   = CN outputs)  -> output PI objects
    top.append(Record(0x1400, 0x01, u8(n)))   # RxComm: source node = CN
    top.append(Record(0x1800, 0x01, u8(n)))   # TxComm: target node = CN

    rx_sub = 0
    bit_off = 0
    # digital inputs (1-byte entries) then analog inputs (2-byte entries)
    for ch in range(cfg.di_bytes):
        rx_sub += 1
        top.append(Record(0x1600, rx_sub,
                          u64(_mapping_value(MN_PI_IN_U8, ch + 1, bit_off, 8))))
        bit_off += 8
    for ch in range(cfg.ai_count):
        rx_sub += 1
        top.append(Record(0x1600, rx_sub,
                          u64(_mapping_value(MN_PI_IN_I16, ch + 1, bit_off, 16))))
        bit_off += 16

    tx_sub = 0
    bit_off = 0
    for ch in range(cfg.do_bytes):
        tx_sub += 1
        top.append(Record(0x1A00, tx_sub,
                          u64(_mapping_value(MN_PI_OUT_U8, ch + 1, bit_off, 8))))
        bit_off += 8
    for ch in range(cfg.ao_count):
        tx_sub += 1
        top.append(Record(0x1A00, tx_sub,
                          u64(_mapping_value(MN_PI_OUT_I16, ch + 1, bit_off, 16))))
        bit_off += 16

    top.append(Record(0x1600, 0x00, u8(rx_sub)))
    top.append(Record(0x1A00, 0x00, u8(tx_sub)))

    # 5) The CN's own configuration, transported as object 0x1F22/<nodeId>.
    cn_dcf = build_cn_dcf(cfg)
    top.append(Record(0x1F22, n, encode_dcf(cn_dcf)))

    # 6) Re-assign the node so the MN (re)boots it with the config applied.
    top.append(Record(0x1F81, n, u32(0x80000007)))

    return top, cn_dcf


def cdc_to_bytes(top: list[Record]) -> bytes:
    body = b"".join(r.to_bytes() for r in top)
    return u32(len(top)) + body


# --------------------------------------------------------------------------- #
# Text + header emitters
# --------------------------------------------------------------------------- #
def cdc_to_text(cfg: NetworkConfig, top: list[Record], cn_dcf: list[Record]) -> str:
    lines = [
        "//// Generated by gen_config.py (bootstrap; verify against hardware)",
        f"//// MN node {cfg.mn_node_id}, CN node {cfg.cn_node_id}, "
        f"cycle {cfg.cycle_us} us",
        f"{len(top):08X}",
    ]
    for r in top:
        if r.index == 0x1F22:
            # Expand the nested CN DCF for readability.
            lines.append(f"{r.index:04X}\t{r.sub:02X}\t{len(r.value):08X}")
            lines.append(f"{len(cn_dcf):08X}")
            for sub in cn_dcf:
                lines.append("  " + sub.to_text())
        else:
            lines.append(r.to_text())
    return "\n".join(lines) + "\n"


def build_xap_h(cfg: NetworkConfig) -> str:
    """Emit a C process-image header matching daemon/src/pi_layout.h.

    Field names/types are STABLE and identical to pi_layout.h so the daemon is
    decoupled from openCONFIGURATOR naming.
    """
    return f"""/* Autogenerated by gen_config.py -- do not edit by hand.
 * Process image for B&R X20 BC8083 (node {cfg.cn_node_id}).
 * This mirrors daemon/src/pi_layout.h and is provided for reference/validation.
 *
 * PI_OUT = oplk_getProcessImageOut() = inputs read FROM the CN.
 * PI_IN  = oplk_getProcessImageIn()  = outputs written TO the CN.
 */
#ifndef XAP_H_
#define XAP_H_

#include <stdint.h>

#pragma pack(push, 1)

typedef struct {{
    uint16_t digitalInput;                 /* X20 DI 9371: bit0..{cfg.di_count - 1} */
    int16_t  analogInput[{cfg.ai_count}];               /* X20 AI 4622: raw INT16       */
    uint8_t  padding[2];
}} PI_OUT;

typedef struct {{
    uint16_t digitalOutput;                /* X20 DO 9322: bit0..{cfg.do_count - 1} */
    int16_t  analogOutput[{cfg.ao_count}];              /* X20 AO 4622: raw INT16       */
    uint8_t  padding[2];
}} PI_IN;

#pragma pack(pop)

#endif /* XAP_H_ */
"""


# --------------------------------------------------------------------------- #
# YAML loading (optional dependency)
# --------------------------------------------------------------------------- #
def load_config(path: Path | None) -> NetworkConfig:
    cfg = NetworkConfig()
    if path is None:
        return cfg
    try:
        import yaml  # type: ignore
    except ImportError:
        print("PyYAML not installed; using built-in defaults "
              "(install with 'uv pip install pyyaml' to use a YAML file).",
              file=sys.stderr)
        return cfg

    data = yaml.safe_load(path.read_text()) or {}
    for key, value in data.items():
        if hasattr(cfg, key):
            setattr(cfg, key, value)
        else:
            print(f"Warning: unknown config key '{key}' ignored", file=sys.stderr)
    return cfg


# --------------------------------------------------------------------------- #
# Entry point
# --------------------------------------------------------------------------- #
def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("config", nargs="?", type=Path,
                        help="modules.yaml describing the node (optional)")
    parser.add_argument("-o", "--output", type=Path, default=Path("."),
                        help="output directory for mnobd.cdc / xap.h / mnobd.txt")
    args = parser.parse_args(argv)

    cfg = load_config(args.config)
    top, cn_dcf = build_mn_cdc(cfg)
    cdc_bytes = cdc_to_bytes(top)

    out = args.output
    out.mkdir(parents=True, exist_ok=True)
    (out / "mnobd.cdc").write_bytes(cdc_bytes)
    (out / "mnobd.txt").write_text(cdc_to_text(cfg, top, cn_dcf), encoding="ascii")
    (out / "xap.h").write_text(build_xap_h(cfg), encoding="ascii")

    print(f"Wrote {len(cdc_bytes)} byte CDC ({len(top)} top-level entries) to {out}")
    print("  mnobd.cdc  -- load with: powerlinkd -c <path>/mnobd.cdc")
    print("  xap.h      -- reference process image (matches daemon/src/pi_layout.h)")
    print("  mnobd.txt  -- human-readable dump for review")
    print()
    print("NOTE: bootstrap output -- verify the CN reaches OPERATIONAL and that")
    print("      DI/DO/AI/AO map correctly; adjust or switch to openCONFIGURATOR")
    print("      if the B&R BC8083 rejects the configuration.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
