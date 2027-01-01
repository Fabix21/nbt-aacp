import io
import json
import tempfile
import unittest
import zipfile
from pathlib import Path

from inspect_surround import events, inspect_file, rear_test, status_samples


START = "0.010 [Surround] source=00F3 active=1 apac=1 amp22/02=0102 player24/50=2043 me=2033\n"
GET = "0.410 [Surround] C2A get attempt=1 queued=1\n"
BMW = "0.490 [Surround] BMW C2A=01 0D FF 02 00 00 10 02\n"
REPORT = "0.491 [Surround] C2A report dst=0102 slot=1 channels=0D queued=1 (not confirmation)\n"


def sample(age, blocks):
    return dict(ageMs=age, source="00F3", format=65, playing=1, apac=1, errors=0,
                isolated=1, monitor=[0, 0], blocks=blocks, peak=[0, 0, 0, 0, 5000, 0])


def recording():
    return dict(schema=1, channels=["L", "R", "C", "LFE", "Ls", "Rs"], monitorSlots=[0, 1],
                samples=[sample(2000, 1), sample(1000, 51), sample(0, 101)])


class Inspector(unittest.TestCase):
    def test_matched_status_and_tx_are_independent(self):
        data = recording()
        self.assertEqual(list(status_samples(data)), [])
        for row in data["samples"]:
            row.update(bmwKind=1, bmwSrc=0, bmwLayout=2, bmwToAmp=0, bmwAgeMs=12000,
                       queued=1, txSrc=1, nativeCC=13)
        expected = ["00F3 BMW reset to client", "00F3 TX queued SrcNr=1 layout=0D"]
        self.assertEqual(list(status_samples(data)), expected)
        data["samples"][-1].update(bmwKind=2, bmwSrc=2, bmwLayout=2, bmwToAmp=1, queued=0, txSrc=0)
        self.assertEqual(list(status_samples(data)), expected + ["00F3 BMW SrcNr=2 layout=02 to amp"])
        for row in data["samples"]:
            row.update(bmwKind=2, bmwSrc=True, txSrc=2, queued=1)
        self.assertEqual(list(status_samples(data)), [])
        for row in data["samples"]:
            row.update(bmwSrc=1, queued=1, txSrc=1, playing=0)
        self.assertEqual(list(status_samples(data)), [])

    def test_incoming_not_outgoing(self):
        rows = list(events(io.StringIO(START + GET + BMW + REPORT)))
        self.assertEqual(rows, ["0.490 00F3 BMW SrcNr=1 layout=02",
                                "0.491 00F3 TX report SrcNr=1 layout=0D queued=1"])
        self.assertFalse(any(" BMW " in r for r in events(io.StringIO(START + REPORT))))

    def test_legacy_and_reset(self):
        start = "0.000 [FC142] sourceFC=1 apac=1 amp22/02=0102 hdd24/40=2031 me=2033\n"
        log = (GET + BMW.replace("01 0D", "02 0D")).replace("Surround", "FC142")
        self.assertIn("0.490 00FC BMW SrcNr=2 layout=02", list(events(io.StringIO(start + log))))
        reset = BMW.replace("01 0D", "00 0D").replace("10 02", "10 FF")
        self.assertEqual(list(events(io.StringIO(START + GET + reset))), ["0.490 00F3 BMW reset"])

    def test_active_non_apac_restore_only(self):
        state = START.replace("apac=1", "apac=0")
        log = state + GET + BMW + REPORT.replace("report", "restore").replace("0D", "02")
        self.assertEqual(list(events(io.StringIO(log))), ["0.491 00F3 TX restore SrcNr=1 layout=02 queued=1"])

    def test_reject_unattributed_status(self):
        for state in (START.replace("2043", "0000"), START.replace("2043", "2033"),
                      START.replace("0102", "0000")):
            self.assertEqual(list(events(io.StringIO(state + GET + BMW))), [])

    def test_stale_data(self):
        data = recording()
        data["samples"][1]["peak"][4] = 1
        self.assertEqual(rear_test(data), "No continuous Ls control")
        data = recording()
        data["samples"][1]["player"] = "2055"
        self.assertEqual(rear_test(data), "No continuous Ls control")

    def test_avoid_bad_attribution(self):
        for log in (BMW, START + BMW, START + GET + BMW.replace("0.490", "1.920"),
                    START + GET + BMW.replace("0.490", "0.001"),
                    START.replace("/50", "/40") + GET + BMW,
                    START + GET + START.replace("0.010", "0.420").replace("active=1", "active=0") + BMW,
                    START + GET + BMW.replace("10 02", "10 FF")):
            self.assertFalse(any("BMW SrcNr" in s for s in events(io.StringIO(log))), log)

    def test_installer_archive(self):
        with tempfile.TemporaryDirectory() as d:
            p = Path(d) / "logs.zip"
            with zipfile.ZipFile(p, "w") as z:
                z.writestr("fs/ram3/nbt-aa-native/knob.log", START + GET + BMW)
                z.writestr("foreign.log", START + GET + BMW)
            self.assertEqual(list(inspect_file(p)), ["0.490 00F3 BMW SrcNr=1 layout=02"])
            self.assertEqual(list(Path(d).iterdir()), [p])

    def test_gaps(self):
        log = "355.890 [Source] FC -> FF (table:)\n355.892 [Wheel->AA] AUX_LEFT_PAUSE K 85 1\n"
        log += "356.100 [FC gap] one 00FC request, output ready\n356.201 [FC gap] 00FC returned\n"
        self.assertEqual(len(list(events(io.StringIO(log)))), 4)

    def test_collector_boundaries(self):
        body = "NBT_BEGIN\n=== slog-audio ===\n" + START + GET + BMW
        body += "=== knob.log ===\n" + START + GET + "=== carplay.log ===\n" + BMW + "NBT_END\n"
        self.assertEqual(list(events(io.StringIO(body))), [])
        valid = "NBT_BEGIN\n=== knob.log ===\n" + START + GET + BMW + "NBT_END\n"
        self.assertEqual(list(events(io.StringIO(valid))), ["0.490 00F3 BMW SrcNr=1 layout=02"])
        header = "=== knob.log 2026-12-30 23:21:50 UTC, version 0146 (slot-b): ./nbt_knob\n"
        self.assertEqual(list(events(io.StringIO(header + START + GET + BMW))),
                         ["0.490 00F3 BMW SrcNr=1 layout=02"])
        self.assertEqual(list(events(io.StringIO(START + GET + header + BMW))), [])

    def test_only_consecutive_valid_left_rear_samples(self):
        self.assertEqual(rear_test(recording()), "00F3 isolated Ls, slots 0-1 zero, span=2000ms")
        for change in (dict(blocks=1), dict(errors=1), dict(peak=[3,0,0,0,5000,0]),
                       dict(source=None), dict(apac=0), dict(playing=0), dict(format=23),
                       dict(monitor=[30,0]), dict(ageMs=5000), dict(isolated=0)):
            data = recording()
            data["samples"][1].update(change)
            self.assertEqual(rear_test(data), "No continuous Ls control")
        for route, label in (("00FC", "00FC"), ("00F3", "00F3")):
            data = recording()
            for row in data["samples"]:
                row.update(source=route, isolated=0, monitor=[2000,0])
            self.assertTrue(rear_test(data).startswith(label + " Ls with left monitor"))
        with self.assertRaises(ValueError):
            rear_test(json.loads('{"schema":1,"samples":[]}'))


if __name__ == "__main__":
    unittest.main()
