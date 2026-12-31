"""Loopback-only Class 1 test. Bind a specific IP so two endpoints can share port 2222."""
import socket
import struct
import time
from pycomm3 import CIPDriver

target = "127.0.0.2"



def service(code, request):
    reply = driver.generic_message(service=code, class_code=6, instance=1,
                                   request_data=request, connected=False, route_path=False)
    if reply.error:
        raise RuntimeError(reply.error)
    return reply.value


def cycle(serial, close, input_only=False, originator=1234567):
    path = bytes([0x20, 4, 0x24, 151, 0x2c, 152 if input_only else 150, 0x2c, 100])
    origin = struct.pack("<HHI", serial, 65535, originator)
    payload = (struct.pack("<BBII", 10, 14, 0, 0x11223300 + serial) + origin +
               struct.pack("<B3xIHIHBB", 3, 20000, 0x4002 if input_only else 0x400e, 20000, 0x4012, 1, 4) + path)
    out_id, in_id = struct.unpack_from("<II", service(0x54, payload))
    previous = None
    received = 0
    expected = struct.pack("<Q", serial)
    for seq in range(1, 51):
        frame = struct.pack("<HHHIIHHHI", 2, 0x8002, 8, out_id, seq, 0xb1, 14, seq, 1)
        if input_only:
            frame = struct.pack("<HHHIIHHH", 2, 0x8002, 8, out_id, seq, 0xb1, 2, seq)
        else:
            frame += expected
        udp.sendto(frame, (target, 2222))
        deadline = time.monotonic() + .02
        while (remaining := deadline - time.monotonic()) > 0:
            udp.settimeout(remaining)
            try:
                reply, address = udp.recvfrom(512)
            except TimeoutError:
                break
            if address[0] != target or struct.unpack_from("<I", reply, 6)[0] != in_id:
                continue
            echo, counter, temp, uptime = struct.unpack_from("<8sIhH", reply, 20)
            if not input_only and echo != expected:
                if received:
                    raise RuntimeError("unexpected output")
                continue
            if previous is not None and counter != previous + 1:
                raise RuntimeError(f"counter gap {previous} -> {counter}")
            previous = counter
            received += 1
    print(serial, received, previous)
    if received < 20:
        raise RuntimeError("too few matching updates")
    if close:
        service(0x4e, bytes([10, 14]) + origin + bytes([4, 0]) + path)


with socket.socket(type=socket.SOCK_DGRAM) as udp:
    udp.bind(("127.0.0.1", 2222))
    with CIPDriver(target) as driver:
        cycle(1, False)
        time.sleep(2)  # Leave TCP open and stop UDP long enough for the watchdog.
    with CIPDriver(target) as driver:
        cycle(2, True, originator=7654321)  # Another scanner takes over.
        cycle(3, True)
        cycle(4, True, input_only=True)
