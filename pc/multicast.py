"""Send a diagnostic datagram to the W6300 probe on the selected local interface."""
import argparse
import socket

parser = argparse.ArgumentParser()
parser.add_argument("local_ip", help="PC IPv4 address on the test network")
args = parser.parse_args()

with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
    sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, socket.inet_aton(args.local_ip))
    sock.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_TTL, 1)
    sock.sendto(b"W6300 multicast probe", ("239.192.0.42", 2223))
