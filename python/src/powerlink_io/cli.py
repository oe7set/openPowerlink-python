"""Command-line tool for the POWERLINK I/O (``pl-io``).

Examples::

    pl-io read                 # one-shot dump of all I/O + status
    pl-io watch                # live view (refreshes until Ctrl-C)
    pl-io do 0 1               # switch digital output 0 on
    pl-io do 3 0               # switch digital output 3 off
    pl-io ao 1 --volts 4.5     # set analog output 1 to 4.5 V
    pl-io ao 2 --raw 16000     # set analog output 2 to raw INT16 16000
    pl-io status               # daemon / network status only
"""

from __future__ import annotations

import argparse
import sys
import time

from .api import PowerlinkIO
from .shm import SHM_PATH, ShmError


def _fmt_bits(values) -> str:
    return " ".join(f"{i:2d}:{'1' if v else '0'}" for i, v in enumerate(values))


def _fmt_analog(raw, volts) -> str:
    return " ".join(f"{i}:{r:+6d}({v:+6.3f}V)" for i, (r, v) in enumerate(zip(raw, volts)))


def _print_all(io: PowerlinkIO) -> None:
    st = io.status()
    print(f"stack_running={st.stack_running} mn_op={st.mn_operational} "
          f"cn_op={st.cn_operational} heartbeat={st.heartbeat} "
          f"cycles={st.cycle_count} mn_state=0x{st.mn_nmt_state:02X} "
          f"cn_state=0x{st.cn_nmt_state:02X}")
    print(f"DI  {_fmt_bits(io.read_di())}")
    print(f"AI  {_fmt_analog(io.read_ai(), io.read_ai_volts())}")
    print(f"DO  {_fmt_bits(io.read_do())}")
    print(f"AO  {_fmt_analog(io.read_ao(), io.read_ao_volts())}")


def _cmd_read(io: PowerlinkIO, args) -> int:
    _print_all(io)
    return 0


def _cmd_watch(io: PowerlinkIO, args) -> int:
    try:
        while True:
            # ANSI clear screen + home
            sys.stdout.write("\x1b[2J\x1b[H")
            print(f"powerlink watch  ({time.strftime('%H:%M:%S')})  Ctrl-C to quit\n")
            _print_all(io)
            sys.stdout.flush()
            time.sleep(args.interval)
    except KeyboardInterrupt:
        print()
    return 0


def _cmd_do(io: PowerlinkIO, args) -> int:
    io.write_do(args.channel, bool(args.value))
    print(f"DO[{args.channel}] = {int(bool(args.value))}")
    return 0


def _cmd_ao(io: PowerlinkIO, args) -> int:
    if args.volts is not None:
        io.write_ao_volts(args.channel, args.volts)
        print(f"AO[{args.channel}] = {args.volts:+.3f} V")
    else:
        io.write_ao(args.channel, args.raw)
        print(f"AO[{args.channel}] = raw {args.raw}")
    return 0


def _cmd_status(io: PowerlinkIO, args) -> int:
    st = io.status()
    for key, value in vars(st).items():
        print(f"{key:16s}: {value}")
    print(f"{'alive':16s}: {io.is_alive()}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(prog="pl-io", description=__doc__.splitlines()[0])
    p.add_argument("--shm", default=SHM_PATH, help="shared-memory path")
    sub = p.add_subparsers(dest="command", required=True)

    sub.add_parser("read", help="one-shot dump of all I/O + status").set_defaults(func=_cmd_read)

    w = sub.add_parser("watch", help="live view until Ctrl-C")
    w.add_argument("-i", "--interval", type=float, default=0.2, help="refresh seconds")
    w.set_defaults(func=_cmd_watch)

    d = sub.add_parser("do", help="set a digital output")
    d.add_argument("channel", type=int)
    d.add_argument("value", type=int, choices=(0, 1))
    d.set_defaults(func=_cmd_do)

    a = sub.add_parser("ao", help="set an analog output")
    a.add_argument("channel", type=int)
    g = a.add_mutually_exclusive_group(required=True)
    g.add_argument("--volts", type=float, help="value in volts")
    g.add_argument("--raw", type=int, help="raw INT16 value")
    a.set_defaults(func=_cmd_ao)

    sub.add_parser("status", help="daemon / network status").set_defaults(func=_cmd_status)

    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        with PowerlinkIO(args.shm) as io:
            return args.func(io, args)
    except ShmError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
