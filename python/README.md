# powerlink-io

Python access to a B&R X20 BC8083 POWERLINK node through the `powerlinkd`
shared-memory interface.

The C daemon (`../daemon`) runs the real-time POWERLINK Managing Node and
publishes the process image to `/dev/shm/powerlink_io`. This package attaches to
that region and offers a small, safe API plus a CLI.

## Install (uv)

```bash
uv sync                 # core (pure stdlib)
uv sync --extra gui     # + PySide6 for the example GUI
```

## Library

```python
from powerlink_io import PowerlinkIO

with PowerlinkIO() as io:
    io.write_do(0, True)            # digital output 0 on
    io.write_ao_volts(1, 4.5)       # analog output 1 -> 4.5 V
    inputs = io.read_di()           # list[bool] (12)
    analog = io.read_ai_volts()     # list[float] (4)
    if not io.status().cn_operational:
        print("BC8083 not operational")
```

## CLI

```bash
pl-io read            # dump all I/O + status
pl-io watch           # live view
pl-io do 0 1          # digital output 0 on
pl-io ao 1 --volts 3  # analog output 1 to 3 V
pl-io status          # daemon / network status
```

## GUI example

```bash
uv run --extra gui python examples/gui_pyside6.py
```

Requires the daemon to be running. See the repository `README.md` for the full
build and deployment guide.
