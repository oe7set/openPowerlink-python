#!/usr/bin/env bash
#
# Sync this repository from the development machine to the target and (re)build
# the daemon there. Intended to be run from a POSIX shell (Git Bash on Windows,
# or Linux/macOS).
#
# Usage: scripts/deploy.sh user@target[:/dest/path] [/path/to/openPOWERLINK_V2/on/target]
#
# Example:
#   scripts/deploy.sh user@169.254.162.205 /home/user/openPOWERLINK_V2
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(dirname "${SCRIPT_DIR}")"

TARGET="${1:-}"
OPLK_ON_TARGET="${2:-}"
if [[ -z "${TARGET}" ]]; then
    echo "usage: $0 user@target[:/dest] [/path/to/openPOWERLINK_V2/on/target]" >&2
    exit 1
fi

# Split optional :/dest suffix.
DEST_PATH="/opt/openPowerlink-python"
if [[ "${TARGET}" == *:* ]]; then
    DEST_PATH="${TARGET#*:}"
    TARGET="${TARGET%%:*}"
fi

echo ">> Syncing ${REPO_DIR} -> ${TARGET}:${DEST_PATH}"
rsync -avz --delete \
    --exclude '.git/' \
    --exclude 'daemon/build/' \
    --exclude 'python/.venv/' \
    --exclude '__pycache__/' \
    --exclude '*.pyc' \
    "${REPO_DIR}/" "${TARGET}:${DEST_PATH}/"

if [[ -n "${OPLK_ON_TARGET}" ]]; then
    echo ">> Building daemon on ${TARGET}"
    ssh "${TARGET}" "cd '${DEST_PATH}' && OPLK_BASE_DIR='${OPLK_ON_TARGET}' bash scripts/build_daemon.sh '${OPLK_ON_TARGET}'"
fi

echo ">> Deploy complete."
