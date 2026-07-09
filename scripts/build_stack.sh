#!/usr/bin/env bash
#
# Build and install the openPOWERLINK complete MN library (liboplkmn) on the
# target. Uses the default Linux Edrv (raw sockets, PF_PACKET) which works with
# the USB Realtek NIC -- no libpcap required.
#
# Usage: scripts/build_stack.sh /path/to/openPOWERLINK_V2
#
set -euo pipefail

OPLK_BASE_DIR="${1:-${OPLK_BASE_DIR:-}}"
BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}"

if [[ -z "${OPLK_BASE_DIR}" || ! -f "${OPLK_BASE_DIR}/stack/include/oplk/oplk.h" ]]; then
    echo "error: pass the openPOWERLINK_V2 path as \$1 (or set OPLK_BASE_DIR)." >&2
    echo "       it must contain stack/include/oplk/oplk.h" >&2
    exit 1
fi

echo ">> Building openPOWERLINK stack (liboplkmn, ${BUILD_TYPE}) in ${OPLK_BASE_DIR}"
cd "${OPLK_BASE_DIR}/stack/build/linux"
cmake -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" ../..
make -j"$(nproc)"
make install

echo ">> Done. Library installed under ${OPLK_BASE_DIR}/stack/lib/linux/$(uname -m | sed 's/x86_64/x86_64/')"
