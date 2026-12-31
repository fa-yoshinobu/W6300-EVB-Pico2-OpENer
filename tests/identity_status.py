"""The Identity status must follow the I/O connections of a real board.

python tests/identity_status.py <board IP> <PC IP>
Disconnect the PLC first. This opens the I/O connections itself.
"""
import socket
import struct
import sys
import time

from robustness import Session

FAULTED, NONE, RUN, IDLE = 2, 3, 6, 7
MANAGER = bytes([0x20, 6, 0x24, 1])


def path(output):
    return bytes([0x20, 4, 0x24, 151, 0x2C, output, 0x2C, 100])


def open_io(session, serial, output, size):
    route = path(output)
    data = struct.pack("<BBIIHHI", 10, 14, 0, serial, serial, 0xFFFF, serial)
    data += struct.pack("<B3xIHIHBB", 2, 10000, 0x4000 | size, 10000, 0x4012, 1, len(route) // 2) + route
    status, reply = session.cip(0x54, MANAGER, data)
    if status:
        raise SystemExit("Forward Open was refused. Is a PLC connected?")
    return struct.unpack_from("<I", reply)[0]


def close_io(session, serial, output):
    route = path(output)
    status, _ = session.cip(0x4E, MANAGER, struct.pack("<BBHHIBB", 10, 14, serial, 0xFFFF, serial, len(route) // 2, 0) + route)
    assert status == 0, "Forward Close failed"


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    board, pc = sys.argv[1:]
    udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    udp.bind((pc, 2222))
    sequence, passed = 0, True

    def exchange(seconds, *connections):
        nonlocal sequence
        end = time.perf_counter() + seconds
        while time.perf_counter() < end:
            sequence += 1
            for connection, data in connections:
                item = struct.pack("<H", sequence & 0xFFFF) + data
                udp.sendto(struct.pack("<HHHIIHH", 2, 0x8002, 8, connection, sequence, 0xB1, len(item)) + item, (board, 2222))
            time.sleep(0.01)

    def expect(name, wanted):
        nonlocal passed
        monitor = Session(board)  # A timeout closes every session of this PC.
        status = struct.unpack("<H", monitor.cip(0x0E, bytes([0x20, 1, 0x24, 1, 0x30, 5]))[1])[0]
        monitor.close()
        ok = status >> 4 & 15 == wanted
        passed &= ok
        print(f"{'OK' if ok else 'NG'}  {name}: 0x{status:04X}, expected extended status {wanted}", flush=True)

    run, idle = struct.pack("<I", 1) + bytes(8), struct.pack("<I", 0) + bytes(8)
    plc = Session(board)
    owner = open_io(plc, 1, 150, 14)
    exchange(0.3, (owner, run))
    expect("owner in RUN", RUN)
    exchange(0.3, (owner, idle))
    expect("owner in IDLE", IDLE)
    watcher = open_io(plc, 2, 152, 2)
    exchange(0.3, (owner, run), (watcher, b""))
    expect("owner in RUN with Input Only", RUN)
    close_io(plc, 1, 150)
    exchange(0.3, (watcher, b""))
    expect("Input Only alone", IDLE)
    close_io(plc, 2, 152)
    time.sleep(0.1)
    expect("all closed", NONE)
    owner = open_io(plc, 3, 150, 14)
    exchange(0.3, (owner, run))
    time.sleep(0.5)
    expect("owner timed out", FAULTED)
    plc.socket.close()
    plc = Session(board)
    owner = open_io(plc, 4, 150, 14)
    exchange(0.3, (owner, run))
    expect("owner back in RUN", RUN)
    close_io(plc, 4, 150)
    time.sleep(0.1)
    expect("closed again", NONE)
    plc.close()
    print("PASS" if passed else "FAIL")
    return not passed


if __name__ == "__main__":
    sys.exit(main())
