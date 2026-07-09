#!/usr/bin/env bash
#
# Install the daemon binary, configuration and systemd unit, then enable the
# service so it starts on boot. Run as root on the target.
#
# Usage: sudo scripts/install_service.sh
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_DIR="$(dirname "${SCRIPT_DIR}")"

if [[ "${EUID}" -ne 0 ]]; then
    echo "error: run as root (sudo)." >&2
    exit 1
fi

BIN="${REPO_DIR}/daemon/build/powerlinkd"
CDC="${REPO_DIR}/daemon/config/mnobd.cdc"

[[ -x "${BIN}" ]] || { echo "error: ${BIN} not found -- run build_daemon.sh first." >&2; exit 1; }
[[ -f "${CDC}" ]] || { echo "error: ${CDC} not found -- generate the config first." >&2; exit 1; }

echo ">> Installing binary and configuration"
install -Dm755 "${BIN}" /usr/local/bin/powerlinkd
install -Dm644 "${CDC}" /etc/powerlink/mnobd.cdc

# Optional NIC-priority helper shipped with openPOWERLINK.
if [[ -n "${OPLK_BASE_DIR:-}" && -f "${OPLK_BASE_DIR}/tools/linux/set_prio" ]]; then
    install -Dm755 "${OPLK_BASE_DIR}/tools/linux/set_prio" /usr/local/bin/set_prio
fi

# Default env file -- do not overwrite an existing one.
if [[ ! -f /etc/default/powerlinkd ]]; then
    install -Dm644 "${REPO_DIR}/systemd/powerlinkd.default" /etc/default/powerlinkd
fi

echo ">> Installing systemd unit"
install -Dm644 "${REPO_DIR}/systemd/powerlinkd.service" /etc/systemd/system/powerlinkd.service

systemctl daemon-reload
systemctl enable powerlinkd.service

echo ">> Installed. Start now with:  systemctl start powerlinkd"
echo "   Logs:                       journalctl -u powerlinkd -f"
