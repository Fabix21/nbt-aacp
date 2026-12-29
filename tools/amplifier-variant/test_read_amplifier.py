import importlib.util
import struct
from pathlib import Path

spec = importlib.util.spec_from_file_location("reader", Path(__file__).with_name("read_amplifier.py"))
reader = importlib.util.module_from_spec(spec)
spec.loader.exec_module(reader)


def packet(body, kind=1):
    return struct.pack(">IH", len(body), kind) + body


class Socket:
    def __init__(self, data):
        self.data = data
        self.sent = []

    def sendall(self, value):
        self.sent.append(value)

    def settimeout(self, value):
        assert 0 < value <= 10

    def recv(self, count):
        part = self.data[:min(count, 3)]
        self.data = self.data[len(part):]
        return part


block = bytearray(150)
block[0x1D] = 0x90
response = (packet(b"ack", 2) + packet(bytes.fromhex("63f47f2278")) +
            packet(bytes.fromhex("63f4623002") + block))
s = Socket(response)
assert reader.decode(reader.read_3002(s)) == ("most", 0x90, 2)
assert s.sent == [bytes.fromhex("000000050001f463223002")]
for raw, expected in ((0x10, "internal"), (0x50, "external"), (0x90, "most")):
    block[0x1D] = raw
    assert reader.decode(block)[0] == expected
for data in (b"", bytes(150), bytes(1000), bytes(29), bytes(29) + b"\xc0"):
    try:
        reader.decode(data)
    except ValueError:
        pass
    else:
        raise AssertionError("Invalid block was accepted")
for data in (packet(bytes.fromhex("63f47f2231")), struct.pack(">IH", 65536, 1), b""):
    try:
        reader.read_3002(Socket(data))
    except (OSError, ValueError):
        pass
    else:
        raise AssertionError("Invalid response was accepted")
print("PASS: read-only request, fragmented ACK/pending, variants and errors")
