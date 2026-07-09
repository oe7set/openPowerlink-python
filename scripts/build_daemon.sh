#!/usr/bin/env bash
#
# Build the powerlinkd daemon against an already-built openPOWERLINK stack.
# Generates the bootstrap CDC if none is present.
#
# Usage: scripts/build_daemon.sh /path/to/openPOWERLINK_V2
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(dirname "${SCRIPT_DIR}")"
OPLK_BASE_DIR="${1:-${OPLK_BASE_DIR:-}}"
BUILD_TYPE="${CMAKE_BUILD_TYPE:-Release}"

if [[ -z "${OPLK_BASE_DIR}" || ! -f "${OPLK_BASE_DIR}/stack/include/oplk/oplk.h" ]]; then
    echo "error: pass the openPOWERLINK_V2 path as \$1 (or set OPLK_BASE_DIR)." >&2
    exit 1
fi

# Generate a bootstrap configuration if the CDC is missing.
if [[ ! -f "${REPO_DIR}/daemon/config/mnobd.cdc" ]]; then
    echo ">> No CDC found -- generating bootstrap config from modules.yaml"
    python3 "${REPO_DIR}/config-tools/gen_config.py" \
        "${REPO_DIR}/config-tools/modules.yaml" \
        -o "${REPO_DIR}/daemon/config"
fi

echo ">> Building powerlinkd (${BUILD_TYPE})"
cd "${REPO_DIR}/daemon"
cmake -B build -DOPLK_BASE_DIR="${OPLK_BASE_DIR}" -DCMAKE_BUILD_TYPE="${BUILD_TYPE}"
cmake --build build -j"$(nproc)"

echo ">> Done: ${REPO_DIR}/daemon/build/powerlinkd"
