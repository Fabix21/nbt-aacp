"""Synthetic inputs only. No BMW files are needed to run these tests."""
import struct
import unittest

from audit_f3_routes import audit


def fixture():
    buf = bytearray(4096)
    buf[:6] = b"\x7fELF\x01\x01"
    struct.pack_into("<H", buf, 18, 40)
    struct.pack_into("<I", buf, 28, 52)
    struct.pack_into("<HH", buf, 42, 32, 2)
    struct.pack_into("<8I", buf, 52, 1, 0, 0x1000, 0, 2048, 2048, 5, 4)
    struct.pack_into("<8I", buf, 84, 1, 2048, 0x3000, 0, 2048, 2048, 6, 4)
    for i, (name, inst, widths, source) in enumerate((
        (b"AuxInOE1", 0x50, [4], 0xf3), (b"AuxInHDD1", 0x40, [4, 12], 0xfc)
    )):
        pos = 256 + i * 512
        title = 1408 + i * 32
        buf[title:title+len(name)] = name
        code = [0xe3a01001, 0xe3a02024, 0xe3a03000 + inst, 0xeb000000]
        for key, width in enumerate(widths, 1):
            code += [0xe3a03000 + key, 0xe54b3048, 0x13a02000, 0x15c32000,
                     0x13a02000 + width, 0x15c32001, 0xeb000000]
        literal = pos - 16 if i else pos + 192
        delta = literal - (pos + len(code)*4 + 8)
        code += [(0xe51f1000 if delta < 0 else 0xe59f1000) + abs(delta)]
        struct.pack_into("<%dI" % len(code), buf, pos, *code)
        struct.pack_into("<I", buf, literal, title + 0x1000)
        struct.pack_into("<8I", buf, 1600 + 32*i, 1, 0x1000+title, i+1, 0, 1, 0, 2, i*5)
        struct.pack_into("<6I", buf, 2048+24*i, 0x3400, source, 0x1640+32*i, 0, 0x1000+title, 0)
    return buf


class AuditTest(unittest.TestCase):
    def test_both_literal_directions_and_distinct_segments(self):
        result = audit(fixture())
        self.assertEqual(result["AuxInOE1"]["resources"], {1: 4})
        self.assertEqual(result["AuxInHDD1"]["resources"], {1: 4, 2: 12})
        self.assertEqual(result["AuxInHDD1"]["routes"], {(0xfc, 2, 5): 1})

    def test_unknown_resource_layout_is_not_reported_as_stereo(self):
        buf = fixture()
        struct.pack_into("<I", buf, 768+15*4, 0)
        with self.assertRaises(ValueError):
            audit(buf)

    def test_other_architecture_and_short_file(self):
        buf = fixture()
        buf[18] = 3
        for data in (buf, buf[:4], fixture()[:250]):
            with self.assertRaises(ValueError):
                audit(data)


if __name__ == "__main__":
    unittest.main()
