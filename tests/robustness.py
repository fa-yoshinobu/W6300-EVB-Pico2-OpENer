"""Bad TCP clients must not stop the cyclic I/O of a real board.

python tests/robustness.py <board IP> <PC IP>
Disconnect the PLC first. This opens the Exclusive Owner connection itself.
"""
import random
import socket
import struct
import sys
import threading
import time

PERIOD = 0.010
LIMIT = 0.160  # The I/O timeout of the connection opened below (16 x 10 ms).


class Session:
    def __init__(self, ip, timeout=2):
        self.socket = socket.create_connection((ip, 44818), timeout)
        self.socket.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.handle = 0
        self.handle = self.request(0x65, struct.pack("<HH", 1, 0))[0]

    def receive(self, size):
        data = b""
        while len(data) < size:
            part = self.socket.recv(size - len(data))
            if not part:
                raise EOFError("closed by the board")
            data += part
        return data

    def packet(self, command, data):
        return struct.pack("<HHII8xI", command, len(data), self.handle, 0, 0) + data

    def request(self, command, data=b""):
        self.socket.sendall(self.packet(command, data))
        _, size, handle, _ = struct.unpack("<HHII12x", self.receive(24))
        return handle, self.receive(size)

    def cip(self, service, path, data=b""):
        message = bytes([service, len(path) // 2]) + path + data
        reply = self.request(0x6F, unconnected(message))[1][16:]
        return reply[2], reply[4 + 2 * reply[3]:]

    def vendor(self):
        return self.cip(0x0E, bytes([0x20, 1, 0x24, 1, 0x30, 1]))

    def open(self, serial):
        path = bytes([0x20, 4, 0x24, 151, 0x2C, 150, 0x2C, 100])
        data = struct.pack("<BBIIHHI", 10, 14, 0, serial, serial, 0xFFFF, serial)
        data += struct.pack("<B3xIHIHBB", 2, 10000, 0x400E, 10000, 0x4012, 1, len(path) // 2) + path
        status, reply = self.cip(0x54, bytes([0x20, 6, 0x24, 1]), data)
        if status:
            raise SystemExit("Forward Open was refused. Is a PLC connected?")
        return struct.unpack_from("<I", reply)[0]

    def close(self, serial=None):
        if serial:
            path = bytes([0x20, 4, 0x24, 151, 0x2C, 150, 0x2C, 100])
            self.cip(0x4E, bytes([0x20, 6, 0x24, 1]),
                     struct.pack("<BBHHIBB", 10, 14, serial, 0xFFFF, serial, len(path) // 2, 0) + path)
        self.socket.close()


def unconnected(message):
    return struct.pack("<IHHHHHH", 0, 0, 2, 0, 0, 0xB2, len(message)) + message


class Owner(threading.Thread):
    """Keeps cyclic I/O running and records when frames arrive."""

    def __init__(self, board, pc):
        super().__init__(daemon=True)
        self.board, self.arrivals, self.running = board, [], True
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.bind((pc, 2222))
        self.udp.settimeout(0.002)
        self.serial = random.randint(1, 60000)
        self.session = Session(board)
        self.connection = self.session.open(self.serial)
        self.start()

    def run(self):
        sequence, due = 0, time.perf_counter()
        while self.running:
            now = time.perf_counter()
            if now >= due:
                sequence, due = sequence + 1, max(due + PERIOD, now)
                item = struct.pack("<HI", sequence & 0xFFFF, 1) + bytes(8)
                self.udp.sendto(struct.pack("<HHHIIHH", 2, 0x8002, 8, self.connection, sequence, 0xB1, len(item)) + item,
                                (self.board, 2222))
            try:
                if self.udp.recvfrom(600)[1][0] == self.board:
                    self.arrivals.append(time.perf_counter())
            except (TimeoutError, ConnectionError):
                pass

    def vanish(self):
        self.running = False
        self.join()
        self.udp.close()
        self.session.socket.close()

    def stop(self):
        self.running = False
        self.join()
        try:
            self.session.close(self.serial)
        except (OSError, EOFError):
            pass
        self.udp.close()


def silent(ip):
    kept = []
    for _ in range(30):
        try:
            kept.append(socket.create_connection((ip, 44818), 0.5))
        except OSError:  # The board may refuse or ignore connections above its limit.
            break
    return kept


def sessions(ip):
    kept = []
    for _ in range(30):
        try:
            kept.append(Session(ip).socket)
        except (OSError, EOFError):
            break
    return kept


def partial(ip):
    client = socket.create_connection((ip, 44818), 2)
    client.sendall(b"\x65\x00\x04\x00")
    return [client]


def never_reads(ip):
    client = Session(ip)
    client.socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
    client.socket.settimeout(0.5)
    packet = client.packet(0x6F, unconnected(bytes([1, 2, 0x20, 1, 0x24, 1])))
    try:
        for _ in range(3000):
            client.socket.sendall(packet)
    except OSError:
        pass
    return [client.socket]


def resets(ip):
    for _ in range(40):
        client = socket.create_connection((ip, 44818), 5)  # A burst may lose a SYN; Windows sends it again.
        client.sendall(b"\x65\x00\x04")
        client.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("hh", 1, 0))
        client.close()
    return []


def malformed(ip):
    end = time.time() + 5
    while time.time() < end:
        try:
            client = Session(ip, 1)
            for _ in range(20):
                message = bytearray(bytes([0x0E, 3, 0x20, 1, 0x24, 1, 0x30, 1]) + random.randbytes(random.choice([0, 4, 40])))
                message = bytearray(unconnected(bytes(message)))
                for _ in range(random.randint(1, 4)):
                    message[random.randrange(len(message))] = random.randrange(256)
                client.request(random.choice([0x6F, 0x70, 0x63, 4]), bytes(message))
        except (OSError, EOFError, struct.error):
            pass
        client.socket.close()
    return []


def connect(ip):
    # Clients of the previous step may still hold every place for up to 10 s.
    end = time.time() + 13
    while True:
        try:
            client = Session(ip)
            assert client.vendor()[0] == 0
            client.close()
            return
        except (OSError, EOFError):
            if time.time() > end:
                raise
            time.sleep(0.5)


def main():
    if len(sys.argv) != 3:
        raise SystemExit(__doc__)
    board, pc = sys.argv[1:]
    random.seed(1)
    passed = True
    owner = Owner(board, pc)
    try:
        for name, step in (("no bad client", lambda ip: []), ("30 connections without a session", silent),
                           ("30 sessions", sessions), ("message cut after 4 bytes", partial),
                           ("client never reads", never_reads), ("40 resets", resets),
                           ("malformed requests", malformed)):
            owner.arrivals.clear()
            start = time.perf_counter()
            kept = step(board)
            time.sleep(max(0, 3 - (time.perf_counter() - start)))
            times = [start, *owner.arrivals, time.perf_counter()]
            gap = max(b - a for a, b in zip(times, times[1:]))
            if step is sessions:  # These are valid, so they keep their places until they leave.
                for client in kept:
                    client.close()
            try:
                connect(board)
                answer = "a new client is served"
            except (OSError, EOFError, AssertionError) as error:
                answer, gap = f"no answer: {error!r}", LIMIT
            for client in kept:
                client.close()
            passed &= gap < LIMIT
            print(f"{'OK' if gap < LIMIT else 'NG'}  {name}: longest I/O gap {gap * 1000:.0f} ms, {answer}", flush=True)
        owner.vanish()
        time.sleep(1)
        owner = Owner(board, pc)  # Exits when the board refuses the new originator.
        print("OK  another scanner becomes the owner after a timeout", flush=True)
    finally:
        if owner.running:
            owner.stop()
    print("PASS" if passed else "FAIL")
    return not passed


if __name__ == "__main__":
    sys.exit(main())
