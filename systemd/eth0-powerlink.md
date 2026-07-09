# Preparing `eth0` for POWERLINK

POWERLINK is a real-time Ethernet protocol that takes **exclusive** control of
the link. A few points for the target (Debian/antiX):

## Dedicate the interface

- Use a NIC that carries *only* the POWERLINK segment (here: the USB Realtek
  `eth0`). Do not run DHCP, IPv6 autoconfig or other traffic on it.
- The openPOWERLINK stack creates a virtual Ethernet interface and assigns the
  MN IP itself (default `192.168.100.240`), so `eth0` needs no IP of its own.

Optionally stop the network manager from touching `eth0`. With
`systemd-networkd` create `/etc/systemd/network/10-eth0-powerlink.network`:

```ini
[Match]
Name=eth0

[Link]
Unmanaged=yes
```

With ifupdown, leave `eth0` out of `/etc/network/interfaces` (or mark it
`manual`). With NetworkManager: `nmcli dev set eth0 managed no`.

## The interface only needs to be "up"

The systemd unit runs `ip link set eth0 up` before starting the daemon. No IP,
netmask or gateway is required on `eth0`.

## Real-time / jitter notes (USB NIC)

`eth0` is a USB adapter (`r8152`). USB adds latency jitter compared to a PCIe
NIC, so:

- Start with a **conservative cycle time** (5000-10000 µs) in `modules.yaml` /
  `mnobd.cdc` and lower it only if timing is stable.
- Keep the USB adapter on its own USB controller/port; avoid sharing the bus
  with high-throughput devices.
- The daemon boosts its own scheduling; `set_prio eth0` additionally raises the
  NIC IRQ thread priority (run automatically by the service if installed).
- If you see frequent "loss of PRes"/cycle errors, prefer an Intel PCIe NIC with
  the kernel Edrv for hard real-time.

## Verify

```bash
ip link show eth0            # state UP
sudo powerlinkd -d eth0 -c daemon/config/mnobd.cdc   # foreground test
sudo journalctl -u powerlinkd -f                     # service logs
```
