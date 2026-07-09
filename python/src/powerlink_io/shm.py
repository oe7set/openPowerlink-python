"""ctypes mirror of the daemon's shared-memory contract (``powerlink_shm.h``).

The layout here MUST match ``daemon/src/powerlink_shm.h`` field for field.
Both use byte packing (C ``#pragma pack(1)`` / ctypes ``_pack_ = 1``) so no
padding is inserted and the mapping is compiler-independent.
"""

from __future__ import annotations

import ctypes
import mmap
import os

# Must equal the C definitions in powerlink_shm.h
SHM_PATH = "/dev/shm/powerlink_io"
SHM_MAGIC = 0x504C4B31          # 'PLK1'
SHM_VERSION = 1

DI_COUNT = 12
DO_COUNT = 12
AI_COUNT = 4
AO_COUNT = 4

# flags bit field
FLAG_CN_OPERATIONAL = 0x0001
FLAG_MN_OPERATIONAL = 0x0002
FLAG_STACK_RUNNING = 0x0004


class PlShm(ctypes.Structure):
    """Binary-compatible mirror of ``pl_shm_t``."""

    _pack_ = 1
    _fields_ = [
        ("magic", ctypes.c_uint32),
        ("version", ctypes.c_uint32),
        ("in_seq", ctypes.c_uint32),
        ("out_seq", ctypes.c_uint32),
        ("heartbeat", ctypes.c_uint32),
        ("flags", ctypes.c_uint32),
        ("mn_nmt_state", ctypes.c_uint16),
        ("cn_nmt_state", ctypes.c_uint16),
        ("cycle_count", ctypes.c_uint64),
        ("timestamp_ns", ctypes.c_uint64),
        ("di", ctypes.c_uint8 * DI_COUNT),
        ("ai", ctypes.c_int16 * AI_COUNT),
        ("dout", ctypes.c_uint8 * DO_COUNT),
        ("ao", ctypes.c_int16 * AO_COUNT),
    ]


class ShmError(RuntimeError):
    """Raised when the shared-memory region is missing or invalid."""


class ShmMap:
    """Attach to the daemon's shared memory and provide consistent access.

    Reads of the daemon-owned input/status area use the seqlock in ``in_seq``:
    a snapshot is only accepted when the counter is even and unchanged across
    the copy. Output fields (``dout``/``ao``) are written in place and each
    write bumps ``out_seq``.
    """

    def __init__(self, path: str = SHM_PATH):
        if not os.path.exists(path):
            raise ShmError(
                f"{path} not found -- is the powerlinkd daemon running?"
            )
        self._path = path
        self._fd = os.open(path, os.O_RDWR)
        size = ctypes.sizeof(PlShm)
        try:
            self._mm = mmap.mmap(self._fd, size, mmap.MAP_SHARED,
                                 mmap.PROT_READ | mmap.PROT_WRITE)
        except Exception:
            os.close(self._fd)
            raise
        # Live view for writing outputs.
        self._live = PlShm.from_buffer(self._mm)

        if self._live.magic != SHM_MAGIC:
            self.close()
            raise ShmError(
                f"bad magic 0x{self._live.magic:08X} (expected 0x{SHM_MAGIC:08X}) "
                "-- daemon not initialised yet?"
            )
        if self._live.version != SHM_VERSION:
            self.close()
            raise ShmError(
                f"version mismatch: shm={self._live.version} client={SHM_VERSION}"
            )

    # -- reading ---------------------------------------------------------- #
    def snapshot(self, retries: int = 100) -> PlShm:
        """Return a consistent copy of the shared memory (seqlock read)."""
        for _ in range(retries):
            s1 = self._live.in_seq
            if s1 & 1:                      # writer in progress
                continue
            snap = PlShm.from_buffer_copy(self._mm)
            if self._live.in_seq == s1:     # unchanged during copy -> consistent
                return snap
        # Fall back to a best-effort copy rather than spinning forever.
        return PlShm.from_buffer_copy(self._mm)

    # -- writing outputs -------------------------------------------------- #
    def set_digital_output(self, channel: int, value: bool) -> None:
        if not 0 <= channel < DO_COUNT:
            raise IndexError(f"DO channel {channel} out of range 0..{DO_COUNT - 1}")
        self._live.dout[channel] = 1 if value else 0
        self._live.out_seq += 1

    def set_analog_output(self, channel: int, raw: int) -> None:
        if not 0 <= channel < AO_COUNT:
            raise IndexError(f"AO channel {channel} out of range 0..{AO_COUNT - 1}")
        # clamp into signed 16-bit range
        raw = max(-32768, min(32767, int(raw)))
        self._live.ao[channel] = raw
        self._live.out_seq += 1

    # -- lifecycle -------------------------------------------------------- #
    def close(self) -> None:
        # Drop the ctypes view before closing the mmap to release the buffer.
        try:
            del self._live
        except AttributeError:
            pass
        if getattr(self, "_mm", None) is not None:
            self._mm.close()
            self._mm = None
        if getattr(self, "_fd", None) is not None:
            os.close(self._fd)
            self._fd = None

    def __enter__(self) -> "ShmMap":
        return self

    def __exit__(self, *exc) -> None:
        self.close()
