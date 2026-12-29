#!/usr/bin/env python3
"""Read HU_NBT AMPLIFIER_VARIANT via ENET. UDS 22/3002 only."""
import socket
import struct
import sys
import time
from datetime import datetime
from ipaddress import IPv4Address
from pathlib import Path

TESTER, HU = 0xF4, 0x63
DID = 0x3002
REQUEST = struct.pack(">IH", 5, 1) + bytes((TESTER, HU, 0x22, 0x30, 0x02))
VALUES = {0: "internal", 1: "external", 2: "most"}


def link_local(ip):
    try:
        return IPv4Address(ip).is_link_local
    except ValueError:
        return False


def discover(timeout=5):
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as route:
        route.connect(("169.254.1.1", 9))
        src = route.getsockname()[0]
    if not link_local(src):
        raise OSError("Brak adresu ENET 169.254.x.x. Sprawdz kabel i VPN.")
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
        s.bind((src, 0))
        s.sendto(struct.pack(">IH", 0, 0x11), ("169.254.255.255", 6811))
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            s.settimeout(max(0.01, end - time.monotonic()))
            try:
                data, (host, _) = s.recvfrom(1024)
            except socket.timeout:
                break
            if link_local(host) and host != src and len(data) >= 6 and (
                    data[4:6] == b"\x00\x11" or b"BMWVIN" in data[6:]):
                return src, host
    raise OSError("Brak odpowiedzi bramki BMW. Sprawdz zaplon, ENET i VPN.")


def exact(s, n, deadline):
    data = bytearray()
    while len(data) < n:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError("Uplynal czas oczekiwania na odpowiedz.")
        s.settimeout(remaining)
        part = s.recv(n - len(data))
        if not part:
            raise ConnectionError("Bramka zamknela polaczenie.")
        data.extend(part)
    return bytes(data)


def read_3002(s, timeout=10):
    """Send only ReadDataByIdentifier 0x3002; accept ACK/pending replies."""
    s.sendall(REQUEST)
    deadline = time.monotonic() + timeout
    while True:
        size, kind = struct.unpack(">IH", exact(s, 6, deadline))
        if size > 65535:
            raise OSError("Nieprawidlowa dlugosc odpowiedzi bramki.")
        body = exact(s, size, deadline)
        if kind == 2:
            continue
        if kind != 1:
            raise OSError("Nieznana odpowiedz bramki: %04X." % kind)
        if len(body) < 2 or body[:2] != bytes((HU, TESTER)):
            continue
        uds = body[2:]
        if uds[:3] == b"\x62\x30\x02":
            return uds[3:]
        if len(uds) >= 3 and uds[:2] == b"\x7f\x22":
            if uds[2] == 0x78:
                continue
            raise OSError("HU_NBT odmowilo odczytu (7F 22 %02X)." % uds[2])


def decode(data):
    # F32 HU_NBT HmiMain3D NBT_L15184A; no inference for other software.
    if len(data) <= 0x1D or len(data) == 1000 or not any(data):
        raise ValueError("Niepelny lub podejrzany blok 3002; wynik nieustalony.")
    byte = data[0x1D]
    code = (byte & 0xC0) >> 6
    if code not in VALUES:
        raise ValueError("Nieznany wariant kodowania (%d); wynik nieustalony." % code)
    return VALUES[code], byte, code


def save_report(value, byte, code):
    folder = Path.home() / "NBT-Logi"
    folder.mkdir(parents=True, exist_ok=True)
    path = folder / ("NBT-AMPLIFIER-VARIANT-" + datetime.now().strftime("%Y%m%d-%H%M%S-%f") + ".txt")
    with path.open("x", encoding="utf-8") as f:
        f.write("AMPLIFIER_VARIANT = %s\n" % value)
        f.write("HU_NBT block 3002 byte 0x1D = 0x%02X; mask 0xC0; value %d\n" % (byte, code))
        f.write("Decode table: F32 HmiMain3D NBT_L15184A; verify on other software versions.\n")
        f.write("Read-only UDS 22; no VIN or raw block stored.\n")
    return path


def main():
    print("HU_NBT - odczyt AMPLIFIER_VARIANT przez ENET")
    print("Tylko odczyt: UDS 22 3002. Bez zmiany kodowania i restartu.")
    if input("Podlacz ENET, wlacz zaplon i iDrive. Enter rozpoczyna, Q anuluje: ").strip():
        print("Anulowano.")
        return 0
    src, host = discover()
    with socket.create_connection((host, 6801), timeout=5, source_address=(src, 0)) as s:
        value, byte, code = decode(read_3002(s))
    print("\nAMPLIFIER_VARIANT = %s" % value)
    print("Blok 3002, bajt 0x1D=0x%02X, maska 0xC0, wartosc=%d." % (byte, code))
    print("Interpretacja z HmiMain3D F32 NBT_L15184A; inne wersje wymagaja potwierdzenia.")
    try:
        print("Raport:", save_report(value, byte, code))
    except OSError as e:
        print("Nie zapisano raportu (%s). Wartosc jest wyswietlona powyzej." % e)
    return 0


if __name__ == "__main__":
    try:
        rc = main()
    except (OSError, ValueError) as e:
        print("Blad odczytu:", e)
        rc = 1
    except KeyboardInterrupt:
        print("\nAnulowano.")
        rc = 130
    try:
        input("\nEnter zamyka okno.")
    except (EOFError, KeyboardInterrupt):
        pass
    sys.exit(rc)
