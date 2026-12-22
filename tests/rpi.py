"""Measure the scheduler on the local MinGW fixture, using one Owner connection."""
import argparse
import math
import socket
import statistics
import struct
import subprocess
import time
from pathlib import Path

from pycomm3 import CIPDriver

TARGET = "127.0.0.2"
CONNECTION_PATH = bytes.fromhex("20 04 24 97 2c 96 2c 64")
ORIGIN = struct.pack("<HHI", 1, 65535, 1234567)


def service(driver, code, request):
    reply = driver.generic_message(service=code, class_code=6, instance=1,
                                   request_data=request, connected=False, route_path=False)
    if reply.error:
        raise RuntimeError(reply.error)
    return reply.value


def measure(tick_ms, rpi_ms, seconds):
    rpi_us = rpi_ms * 1000
    open_request = (struct.pack("<BBII", 10, 14, 0, 0x11223301) + ORIGIN +
                    struct.pack("<B3xIHIHBB", 7, rpi_us, 0x400e, rpi_us, 0x4012, 1, 4) +
                    CONNECTION_PATH)
    close_request = bytes([10, 14]) + ORIGIN + bytes([4, 0]) + CONNECTION_PATH
    times, sequences = [], []
    with socket.socket(type=socket.SOCK_DGRAM) as udp, CIPDriver(TARGET) as driver:
        udp.bind(("127.0.0.1", 2222))
        udp.setblocking(False)
        reply = service(driver, 0x54, open_request)
        try:
            out_id, in_id = struct.unpack_from("<II", reply)
            if struct.unpack_from("<II", reply, 16) != (rpi_us, rpi_us):
                raise RuntimeError("Forward Open returned unexpected packet intervals")
            clock = time.perf_counter_ns
            start = next_send = clock()
            warmup_end = start + 200_000_000
            end = warmup_end + int(seconds * 1_000_000_000)
            sent = 0
            pattern = 0x123456789ABCDEF0
            while (current := clock()) < end:
                if current >= next_send:
                    sent += 1
                    frame = struct.pack("<HHHIIHHHIQ", 2, 0x8002, 8, out_id, sent,
                                        0xb1, 14, sent & 0xffff, 1, pattern)
                    udp.sendto(frame, (TARGET, 2222))
                    next_send = max(current, next_send) + rpi_us * 1000
                try:
                    frame, address = udp.recvfrom(512)
                except BlockingIOError:
                    continue
                received = clock()
                if (received < warmup_end or address[0] != TARGET or len(frame) != 36 or
                        struct.unpack_from("<I", frame, 6)[0] != in_id):
                    continue
                if struct.unpack_from("<Q", frame, 20)[0] != pattern:
                    raise RuntimeError("Assembly loopback mismatch")
                sequences.append(struct.unpack_from("<I", frame, 10)[0])
                times.append(received)
        finally:
            service(driver, 0x4e, close_request)

    intervals = sorted((b - a) / 1_000_000 for a, b in zip(times, times[1:]))
    if len(intervals) < 30:
        raise RuntimeError("Insufficient periodic packets")
    gaps = sum((b - a) % (2 ** 32) != 1 for a, b in zip(sequences, sequences[1:]))
    median = statistics.median(intervals)
    p95 = intervals[math.ceil(0.95 * len(intervals)) - 1]
    average = statistics.mean(intervals)
    print(f"tick={tick_ms} ms, RPI={rpi_ms} ms, packets={len(times)}, "
          f"median={median:.3f} ms, average={average:.3f} ms, "
          f"p95={p95:.3f} ms, max={intervals[-1]:.3f} ms, sequence gaps={gaps}")
    expected_period = max(tick_ms, rpi_ms)
    if gaps or not 0.8 * expected_period <= average <= 1.2 * expected_period:
        raise RuntimeError(f"Expected an average period of about {expected_period} ms without gaps")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--tick-ms", type=int, choices=(1, 10), required=True)
    parser.add_argument("--rpi-ms", type=int, choices=(1, 10, 20), default=1)
    parser.add_argument("--seconds", type=float, default=3)
    args = parser.parse_args()
    if not math.isfinite(args.seconds) or args.seconds <= 0:
        parser.error("--seconds must be positive and finite")
    target = Path("build-host" if args.tick_ms == 10 else "build-host-1ms") / "adapter.exe"
    with subprocess.Popen([str(target.resolve())], stdout=subprocess.DEVNULL,
                          stderr=subprocess.DEVNULL) as server:
        try:
            time.sleep(0.4)
            if server.poll() is not None:
                raise RuntimeError("Host adapter exited at startup")
            measure(args.tick_ms, args.rpi_ms, args.seconds)
        finally:
            if server.poll() is None:
                server.terminate()


if __name__ == "__main__":
    main()
