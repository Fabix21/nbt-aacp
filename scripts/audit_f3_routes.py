"""Read-only comparison of OE1 and HDD1 in the 2013/14 ARM AudioProcess layout.

The descriptor words and allocation values are raw numbers, not speaker counts.
Only named devices with a verified constructor and source table are reported.
"""
import argparse
from collections import Counter
from pathlib import Path
import struct


def segments(data):
    if len(data) < 52 or data[:6] != b"\x7fELF\x01\x01" or data[18:20] != b"\x28\0":
        raise ValueError("expected little-endian ARM ELF32")
    offset, = struct.unpack_from("<I", data, 28)
    step, count = struct.unpack_from("<HH", data, 42)
    if step != 32 or offset + step * count > len(data):
        raise ValueError("invalid program headers")
    for pos in range(offset, offset + step * count, step):
        kind, start, va, _, size, _, flags, _ = struct.unpack_from("<8I", data, pos)
        if kind == 1:
            if start + size > len(data):
                raise ValueError("truncated load segment")
            yield start, start + size, va, flags


def matches(data, start, end, pattern):
    pos = data.find(pattern, start, end)
    while pos >= 0:
        yield pos
        pos = data.find(pattern, pos + 1, end)


def resources(data, segs, instance, names):
    # ARM state. Match the constructor arguments, byte stores and the subsequent
    # PC-relative device name. Reject new compiler patterns instead of guessing.
    prefix = struct.pack("<3I", 0xe3a01001, 0xe3a02024, 0xe3a03000 + instance)
    found = []
    for start, end, _, flags in segs:
        if not flags & 1:
            continue
        for pos in matches(data, start, end, prefix):
            if pos % 4 or pos + 16 > end or data[pos+15] != 0xeb:
                continue
            records = {}
            key = None
            for pc in range(pos+16, min(pos+256, end-3), 4):
                op, = struct.unpack_from("<I", data, pc)
                if op == 0xe3a01001:
                    break
                if op & 0xffffff00 == 0xe3a03000:
                    if key is not None or (op & 255) in records:
                        raise ValueError("unexpected resource key")
                    key = op & 255
                if op == 0x13a02000 and pc + 16 <= end:
                    store, width, store_next = struct.unpack_from("<3I", data, pc+4)
                    if (key is None or store != 0x15c32000 or store_next != 0x15c32001
                            or width & 0xffffff00 != 0x13a02000):
                        raise ValueError("unrecognized resource record")
                    records[key] = width & 255
                    key = None
                if op & 0xff7ff000 == 0xe51f1000:
                    delta = op & 4095
                    literal = pc + 8 + (delta if op & 0x800000 else -delta)
                    if start <= literal <= end-4 and struct.unpack_from("<I", data, literal)[0] in names:
                        if not records or key is not None:
                            raise ValueError("incomplete resource list")
                        found.append(records)
                    break
    if len(found) != 1:
        raise ValueError(f"unrecognized or ambiguous constructor for 24/{instance:02X}")
    return found[0]


def audit(data):
    segs = list(segments(data))
    result = {}
    for name, instance, expected in (("AuxInOE1", 0x50, 0xf3), ("AuxInHDD1", 0x40, 0xfc)):
        names = {va+p-start for start, end, va, _ in segs
                 for p in matches(data, start, end, name.encode() + b"\0")}
        records = resources(data, segs, instance, names)
        # Source rows reference a descriptor. Its second word points to the
        # device name. Inspect all such references, including differently named aliases.
        desc = {}
        for start, end, va, _ in segs:
            for ptr in names:
                for p in matches(data, start+4, end-24, struct.pack("<I", ptr)):
                    if p % 4 == 0:
                        fields = struct.unpack_from("<8I", data, p-4)
                        desc[va+p-start-4] = fields[2], fields[7]
        routes = Counter()
        for start, end, _, flags in segs:
            if flags & 2:
                for ptr, (selector, layout) in desc.items():
                    for p in matches(data, start+8, end-12, struct.pack("<I", ptr)):
                        if p % 4 == 0:
                            source, = struct.unpack_from("<I", data, p-4)
                            routes[source, selector, layout] += 1
        if not any(s == expected for s, _, _ in routes):
            raise ValueError(f"no matching route table for {name}")
        result[name] = dict(instance=instance, resources=records, routes=routes)
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("images", type=Path, nargs="+")
    for image in parser.parse_args().images:
        try:
            report = audit(image.read_bytes())
        except (ValueError, OSError) as exc:
            parser.error(f"{image}: {exc}")
        print(image.parent.name, image.name)
        for name, dev in report.items():
            print(f"  {name} 24/{dev['instance']:02X} key -> raw allocation {dev['resources']}")
            for (source, selector, layout), count in sorted(dev["routes"].items()):
                print(f"    {source:04X} descriptor[2,7] = {selector},{layout} ({count} rows)")
