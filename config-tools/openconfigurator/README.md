# Generating `mnobd.cdc` + `xap.h` with openCONFIGURATOR

This is the **authoritative** way to produce the POWERLINK network configuration
for the B&R X20 BC8083. Use it to validate (or replace) the bootstrap output of
`../gen_config.py` once you have the vendor device descriptions.

## What openCONFIGURATOR produces

From an XDD/XDC device description per node it generates four files in the
project's `output/` folder:

| File         | Purpose                                                        |
|--------------|----------------------------------------------------------------|
| `mnobd.cdc`  | Binary config the MN downloads to itself and every CN at boot. |
| `mnobd.txt`  | Human-readable dump of the CDC (diagnostics only).             |
| `xap.xml`    | Process-image channel definition (names, offsets, sizes).      |
| `xap.h`      | C process-image structs (`PI_IN` / `PI_OUT`).                  |

The daemon consumes `mnobd.cdc` (via `powerlinkd -c`) and the process image is
described by `xap.h`.

## Get the tool

openCONFIGURATOR is maintained by Kalycito / the EPSG:

- Eclipse-based GUI: <https://sourceforge.net/projects/openconf/> or the
  "Ethernet POWERLINK openCONFIGURATOR" Eclipse plugin.
- Sources: <https://github.com/Kalycito-open-automation/openconfigurator-core-plugin>

A reference project you can copy from ships with openPOWERLINK at
`apps/common/openCONFIGURATOR_projects/Demo_3CN/`.

## Get the B&R device descriptions (XDD)

The BC8083 and each module need an XDD. Obtain them from one of:

- **B&R Automation Studio** — configure the X2X bus (BC8083 + DI9371 + DO9322 +
  AI4622 + AO4622) and export the POWERLINK device description (XDD/XDC).
- The B&R website download area for each article number.

> Community note: exports from the older *Fieldbus Designer* can raise
> import warnings in openCONFIGURATOR (missing datatype declarations in the
> `0x2000-0x21FF` manufacturer range). Prefer a current Automation Studio export.

## Steps

1. **New project** → set the Managing Node to node-ID **240**.
2. **Add a Controlled Node** → node-ID **1** (must match the BC8083 rotary
   switch). Import its XDD/XDC as the device description.
3. **Map the process data.** Map the module channels into PDOs in this order so
   the byte layout matches `daemon/src/pi_layout.h`:
   - Inputs (CN→MN, TPDO): 12 × DI (`0x6000`), then 4 × AI INT16 (`0x6401`).
   - Outputs (MN→CN, RPDO): 12 × DO (`0x6200`), then 4 × AO INT16 (`0x6411`).
   (B&R may expose these under vendor-specific indices — use whatever the XDD
   declares; only the resulting `xap.h` layout matters.)
4. **Set the cycle time** (e.g. 5000 µs to start) in the MN settings.
5. **Generate** the output.
6. **Copy** `output/mnobd.cdc` and `output/xap.h` into `daemon/config/`.

## Align the daemon with the generated `xap.h`

The daemon accesses the process image through the fixed struct in
`daemon/src/pi_layout.h`. If the generated `xap.h` uses the same field order
(DI, AI for inputs; DO, AO for outputs) the byte offsets already match. If it
differs, update `pi_layout.h` so the offsets line up with `xap.xml`, or adapt
the field accesses in `daemon/src/app.c`.

## Verify

Start `powerlinkd`, watch the log and confirm the CN (node 1) reaches
`OPERATIONAL`. If inputs stay `0` while status LEDs are on, the TPDO mapping or
the payload limits are wrong — recheck step 3.
