"""Minimal PySide6 GUI for the B&R X20 BC8083 I/O.

Shows the 12 digital inputs as LEDs, the 4 analog inputs as live values, and
lets you switch the 12 digital outputs and set the 4 analog outputs. It talks to
the C daemon exclusively through the ``powerlink_io`` package, so it is a good
template for a larger application (e.g. an oven control panel).

Run with::

    uv run --extra gui python examples/gui_pyside6.py

Requires the ``powerlinkd`` daemon to be running (creates /dev/shm/powerlink_io).
"""

from __future__ import annotations

import sys

from PySide6.QtCore import Qt, QTimer
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QDoubleSpinBox,
    QFrame,
    QGridLayout,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QVBoxLayout,
    QWidget,
)

# Allow running straight from the source tree without installing.
sys.path.insert(0, __file__.rsplit("examples", 1)[0] + "src")

from powerlink_io import PowerlinkIO, ShmError  # noqa: E402
from powerlink_io.shm import AI_COUNT, AO_COUNT, DI_COUNT, DO_COUNT  # noqa: E402

POLL_MS = 50


class Led(QLabel):
    """A small colored circle used as a digital-input indicator."""

    def __init__(self, label: str):
        super().__init__(label)
        self.setAlignment(Qt.AlignCenter)
        self.setFixedSize(44, 44)
        self.set_state(False)

    def set_state(self, on: bool) -> None:
        color = "#39d353" if on else "#30363d"
        text = "#0d1117" if on else "#8b949e"
        self.setStyleSheet(
            f"background:{color}; color:{text}; border-radius:22px; font-weight:bold;"
        )


class MainWindow(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle("B&R X20 BC8083 - POWERLINK I/O")
        self._io: PowerlinkIO | None = None

        root = QVBoxLayout(self)

        self._status = QLabel("connecting...")
        self._status.setFrameShape(QFrame.StyledPanel)
        self._status.setStyleSheet("padding:6px; font-family:monospace;")
        root.addWidget(self._status)

        root.addWidget(self._build_inputs())
        root.addWidget(self._build_outputs())

        self._timer = QTimer(self)
        self._timer.timeout.connect(self._poll)
        self._timer.start(POLL_MS)

    # -- UI construction -------------------------------------------------- #
    def _build_inputs(self) -> QGroupBox:
        box = QGroupBox("Inputs (read-only)")
        outer = QVBoxLayout(box)

        di_row = QHBoxLayout()
        di_row.addWidget(QLabel("DI 9371:"))
        self._di_leds = []
        for i in range(DI_COUNT):
            led = Led(str(i))
            self._di_leds.append(led)
            di_row.addWidget(led)
        di_row.addStretch(1)
        outer.addLayout(di_row)

        ai_row = QHBoxLayout()
        ai_row.addWidget(QLabel("AI 4622:"))
        self._ai_labels = []
        for i in range(AI_COUNT):
            lbl = QLabel(f"ch{i}: --")
            lbl.setStyleSheet("font-family:monospace; padding:4px; border:1px solid #444;")
            self._ai_labels.append(lbl)
            ai_row.addWidget(lbl)
        ai_row.addStretch(1)
        outer.addLayout(ai_row)
        return box

    def _build_outputs(self) -> QGroupBox:
        box = QGroupBox("Outputs (writable)")
        grid = QGridLayout(box)

        grid.addWidget(QLabel("DO 9322:"), 0, 0)
        do_row = QHBoxLayout()
        self._do_checks = []
        for i in range(DO_COUNT):
            cb = QCheckBox(str(i))
            cb.toggled.connect(lambda on, ch=i: self._on_do(ch, on))
            self._do_checks.append(cb)
            do_row.addWidget(cb)
        do_row.addStretch(1)
        grid.addLayout(do_row, 0, 1)

        grid.addWidget(QLabel("AO 4622:"), 1, 0)
        ao_row = QHBoxLayout()
        self._ao_spins = []
        for i in range(AO_COUNT):
            spin = QDoubleSpinBox()
            spin.setRange(-10.0, 10.0)
            spin.setSingleStep(0.1)
            spin.setSuffix(" V")
            spin.setPrefix(f"ch{i}: ")
            spin.valueChanged.connect(lambda v, ch=i: self._on_ao(ch, v))
            self._ao_spins.append(spin)
            ao_row.addWidget(spin)
        ao_row.addStretch(1)
        grid.addLayout(ao_row, 1, 1)
        return box

    # -- I/O actions ------------------------------------------------------ #
    def _on_do(self, channel: int, on: bool) -> None:
        if self._io is not None:
            self._io.write_do(channel, on)

    def _on_ao(self, channel: int, volts: float) -> None:
        if self._io is not None:
            self._io.write_ao_volts(channel, volts)

    # -- periodic update -------------------------------------------------- #
    def _ensure_connected(self) -> bool:
        if self._io is not None:
            return True
        try:
            self._io = PowerlinkIO()
            return True
        except ShmError as exc:
            self._status.setText(f"NOT CONNECTED: {exc}")
            for led in self._di_leds:
                led.set_state(False)
            return False

    def _poll(self) -> None:
        if not self._ensure_connected():
            return
        try:
            di = self._io.read_di()
            ai_raw = self._io.read_ai()
            ai_v = self._io.read_ai_volts()
            st = self._io.status()
        except ShmError as exc:
            # Daemon vanished -- drop the handle and show disconnected state.
            self._io = None
            self._status.setText(f"disconnected: {exc}")
            return

        for led, on in zip(self._di_leds, di):
            led.set_state(on)
        for lbl, r, v in zip(self._ai_labels, ai_raw, ai_v):
            lbl.setText(f"{r:+6d} ({v:+6.3f} V)")

        cn = "OPERATIONAL" if st.cn_operational else f"0x{st.cn_nmt_state:02X}"
        self._status.setText(
            f"stack={'run' if st.stack_running else 'down'}  "
            f"MN={'OP' if st.mn_operational else f'0x{st.mn_nmt_state:02X}'}  "
            f"CN(BC8083)={cn}  heartbeat={st.heartbeat}  cycles={st.cycle_count}"
        )


def main() -> int:
    app = QApplication(sys.argv)
    win = MainWindow()
    win.resize(900, 320)
    win.show()
    return app.exec()


if __name__ == "__main__":
    raise SystemExit(main())
