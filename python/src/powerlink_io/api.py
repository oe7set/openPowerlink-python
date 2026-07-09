"""High-level API for the B&R X20 BC8083 I/O over the powerlinkd shared memory.

Typical use::

    from powerlink_io import PowerlinkIO

    with PowerlinkIO() as io:
        io.write_do(0, True)             # switch digital output 0 on
        io.write_ao_volts(1, 4.5)        # set analog output 1 to 4.5 V
        di = io.read_di()                # list[bool], 12 channels
        ai = io.read_ai_volts()          # list[float], 4 channels
        if not io.status().cn_operational:
            print("BC8083 not operational!")

This module is the intended integration point for a larger application (e.g. an
oven controller): import ``PowerlinkIO`` and drive the I/O; the real-time
POWERLINK cycle is handled entirely by the C daemon.
"""

from __future__ import annotations

import time
from dataclasses import dataclass

from .shm import (
    AI_COUNT,
    AO_COUNT,
    DI_COUNT,
    DO_COUNT,
    FLAG_CN_OPERATIONAL,
    FLAG_MN_OPERATIONAL,
    FLAG_STACK_RUNNING,
    SHM_PATH,
    ShmError,
    ShmMap,
)

__all__ = ["PowerlinkIO", "Status", "ShmError"]


@dataclass(frozen=True)
class Status:
    """Snapshot of daemon/network status."""

    heartbeat: int
    cycle_count: int
    mn_nmt_state: int
    cn_nmt_state: int
    stack_running: bool
    mn_operational: bool
    cn_operational: bool
    timestamp_ns: int


class PowerlinkIO:
    """Convenient, safe access to the process image via shared memory.

    Analog values are stored raw (signed 16-bit). The ``*_volts`` helpers apply
    a simple linear scaling assuming ``full_scale_raw`` (default 32767) maps to
    ``full_scale_v`` (default 10.0 V), matching the ±10 V range of the X20
    AI/AO 4622 modules. Override the scaling for current mode (0-20 mA) etc.
    """

    def __init__(
        self,
        path: str = SHM_PATH,
        *,
        ai_full_scale_v: float = 10.0,
        ao_full_scale_v: float = 10.0,
        full_scale_raw: int = 32767,
    ):
        self._shm = ShmMap(path)
        self._ai_scale = ai_full_scale_v
        self._ao_scale = ao_full_scale_v
        self._raw_scale = full_scale_raw

    # ------------------------------------------------------------------ #
    # Inputs (read from the CN)
    # ------------------------------------------------------------------ #
    def read_di(self) -> list[bool]:
        """Return the 12 digital inputs (X20 DI 9371) as booleans."""
        snap = self._shm.snapshot()
        return [bool(snap.di[i]) for i in range(DI_COUNT)]

    def read_ai(self) -> list[int]:
        """Return the 4 analog inputs (X20 AI 4622) as raw INT16 values."""
        snap = self._shm.snapshot()
        return [int(snap.ai[i]) for i in range(AI_COUNT)]

    def read_ai_volts(self) -> list[float]:
        """Return the 4 analog inputs scaled to volts."""
        return [self._raw_to_v(r, self._ai_scale) for r in self.read_ai()]

    # ------------------------------------------------------------------ #
    # Outputs (write to the CN) -- with read-back of commanded values
    # ------------------------------------------------------------------ #
    def write_do(self, channel: int, value: bool) -> None:
        """Set digital output ``channel`` (X20 DO 9322) on/off."""
        self._shm.set_digital_output(channel, value)

    def write_do_all(self, values) -> None:
        """Set all digital outputs from an iterable of booleans."""
        for ch, val in enumerate(values):
            self._shm.set_digital_output(ch, bool(val))

    def write_ao(self, channel: int, raw: int) -> None:
        """Set analog output ``channel`` (X20 AO 4622) to a raw INT16 value."""
        self._shm.set_analog_output(channel, raw)

    def write_ao_volts(self, channel: int, volts: float) -> None:
        """Set analog output ``channel`` to a voltage (scaled to raw INT16)."""
        self._shm.set_analog_output(channel, self._v_to_raw(volts, self._ao_scale))

    def read_do(self) -> list[bool]:
        """Read back the commanded digital outputs."""
        snap = self._shm.snapshot()
        return [bool(snap.dout[i]) for i in range(DO_COUNT)]

    def read_ao(self) -> list[int]:
        """Read back the commanded analog outputs (raw INT16)."""
        snap = self._shm.snapshot()
        return [int(snap.ao[i]) for i in range(AO_COUNT)]

    def read_ao_volts(self) -> list[float]:
        """Read back the commanded analog outputs in volts."""
        return [self._raw_to_v(r, self._ao_scale) for r in self.read_ao()]

    # ------------------------------------------------------------------ #
    # Status / liveness
    # ------------------------------------------------------------------ #
    def status(self) -> Status:
        snap = self._shm.snapshot()
        flags = snap.flags
        return Status(
            heartbeat=int(snap.heartbeat),
            cycle_count=int(snap.cycle_count),
            mn_nmt_state=int(snap.mn_nmt_state),
            cn_nmt_state=int(snap.cn_nmt_state),
            stack_running=bool(flags & FLAG_STACK_RUNNING),
            mn_operational=bool(flags & FLAG_MN_OPERATIONAL),
            cn_operational=bool(flags & FLAG_CN_OPERATIONAL),
            timestamp_ns=int(snap.timestamp_ns),
        )

    def is_alive(self, poll_s: float = 0.2) -> bool:
        """Return True if the daemon heartbeat advances within ``poll_s``."""
        h0 = self._shm.snapshot().heartbeat
        time.sleep(poll_s)
        return self._shm.snapshot().heartbeat != h0

    # ------------------------------------------------------------------ #
    # Scaling helpers
    # ------------------------------------------------------------------ #
    def _raw_to_v(self, raw: int, scale: float) -> float:
        return raw / self._raw_scale * scale

    def _v_to_raw(self, volts: float, scale: float) -> int:
        raw = round(volts / scale * self._raw_scale)
        return max(-32768, min(32767, raw))

    # ------------------------------------------------------------------ #
    # Lifecycle
    # ------------------------------------------------------------------ #
    def close(self) -> None:
        self._shm.close()

    def __enter__(self) -> "PowerlinkIO":
        return self

    def __exit__(self, *exc) -> None:
        self.close()
