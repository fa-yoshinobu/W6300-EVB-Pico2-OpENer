"""Run on an isolated test adapter with no implicit owner during --write."""
import argparse
import struct
from pycomm3 import CIPDriver

parser = argparse.ArgumentParser()
parser.add_argument("ip")
parser.add_argument("--write", action="store_true", help="write a test pattern to Output 150")
parser.add_argument("--identity-only", action="store_true")
args = parser.parse_args()
identity = CIPDriver.list_identity(args.ip)
if not identity:
    raise SystemExit("ListIdentity failed")
print(identity)
if args.identity_only:
    raise SystemExit(0)

with CIPDriver(args.ip) as driver:
    def request(cls, instance, attr, connected, payload=b""):
        reply = driver.generic_message(
            service=0x10 if payload else 0x0E, class_code=cls, instance=instance,
            attribute=attr, request_data=payload, connected=connected, route_path=False)
        if reply.error:
            raise RuntimeError(reply.error)
        return reply.value

    for connected in (False, True):
        vendor = request(1, 1, 1, connected)
        print("connected", connected, "vendor", struct.unpack("<H", vendor)[0])
        if vendor != b"\xff\xff":
            raise SystemExit("Expected the lab vendor ID")
    pattern = bytes.fromhex("01 23 45 67 89 ab cd ef")
    if args.write:
        request(4, 150, 3, False, pattern)
    frame = request(4, 100, 3, True)
    echo, count, temp, up = struct.unpack("<8sIhH", frame)
    print("echo", echo.hex(), "count", count, "temp_x10", temp, "uptime", up)
    if args.write and echo != pattern:
        raise SystemExit("Loopback mismatch")
