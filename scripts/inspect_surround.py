"""Read knob.log, an installer diagnostic ZIP, or a Statistics JSON offline.

The BMW source number is a player snapshot. TX means submitted by our app.
Neither indicates amplifier acceptance or physical speaker placement.
"""
import argparse
import io
import json
from pathlib import Path
import re
import zipfile


LINE = re.compile(r"(\d{1,10}\.\d{3}) \[(Surround|FC142|Source|FC gap|Wheel->AA)\] (.*)")
ROUTE = re.compile(r"source=(00F3|00FC) active=1 apac=([01]) amp22/02=(01[\dA-F]{2}) "
                   r"player24/(40|50)=((?:10|20)[\dA-F]{2}) me=([\dA-F]{4})")
TX = re.compile(r"C2A (report|restore) dst=[\dA-F]{4} slot=(\d+) channels=([\dA-F]{2}) queued=([01])\b")
GAPS = {"empty C03 during playback, deferring pause", "00FC returned", "interrupted, cancelled",
        "still empty, preparing output", "playback or route changed, cancelled",
        "one 00FC request, output ready", "no confirmed route, ending recovery"}


def events(lines):
    source = tag = asked = None
    active = False
    last = -1
    in_knob = True
    for line in lines:
        line = line.strip()
        if line in ("NBT_BEGIN", "NBT_END") or line.startswith("=== "):
            in_knob = line.startswith("=== knob.log ")
            source = tag = asked = None
            continue
        if not in_knob:
            continue
        match = LINE.fullmatch(line)
        if not match:
            continue
        stamp, kind, body = match.groups()
        now = int(stamp.replace(".", ""))
        if now < last:
            source = tag = asked = None
        last = now
        if kind == "Source":
            if re.fullmatch(r"[A-F0-9]{2} -> [A-F0-9]{2} \(table:.*\)", body):
                source = tag = asked = None
                if body == "FC -> FF (table:)":
                    yield stamp + " 00FC empty"
            continue
        if kind == "FC gap" and body in GAPS:
            yield stamp + " 00FC " + body
        if kind == "Wheel->AA" and body in ("AUX_LEFT_PAUSE K 85 1", "FC_LEFT_PAUSE K 127 1"):
            yield stamp + " key " + body.split()[0]
        if kind not in ("Surround", "FC142"):
            continue
        if body.startswith("source"):
            tag, source, asked = kind, None, None
            if kind == "FC142":
                body = body.replace("sourceFC=1 ", "source=00FC active=1 ").replace("hdd24/", "player24/")
            route = ROUTE.fullmatch(body)
            if (route and (route[1], route[4]) in (("00FC", "40"), ("00F3", "50"))
                    and route[6] not in ("0000", route[3], route[5])):
                source, active = route[1], route[2] == "1"
            continue
        if kind != tag or not source:
            continue
        if body.startswith("C2A get"):
            asked = now if active and re.fullmatch(r"C2A get attempt=[12] queued=1", body) else None
        elif body.startswith("BMW C2A="):
            recent = asked is not None and 0 <= now - asked <= 1000
            asked = None
            if not recent or not re.fullmatch(r"BMW C2A=(?:[0-9A-F]{2} ){7}[0-9A-F]{2}", body):
                continue
            data = bytes.fromhex(body[8:])
            if data[2] != 255 or data[4:7] != bytes([0, 0, 16]):
                continue
            if data[0] == 0 and data[7] == 255:
                yield f"{stamp} {source} BMW reset"
            elif data[0] in (1, 2) and data[7] == 2:
                yield f"{stamp} {source} BMW SrcNr={data[0]} layout={data[3]:02X}"
        elif tx := TX.match(body):
            yield f"{stamp} {source} TX {tx[1]} SrcNr={tx[2]} layout={tx[3]} queued={tx[4]}"


def control(row):
    if not isinstance(row, dict):
        return None
    source = row.get("source")
    if source not in ("00F3", "00FC") or row.get("format") not in (65, 66):
        return None
    if any(type(row.get(k)) is not int for k in ("playing", "apac", "errors", "isolated", "blocks", "ageMs")):
        return None
    if (row["playing"] != 1 or row["apac"] != 1 or row["blocks"] <= 0 or
            row["errors"] < 0 or not 0 <= row["ageMs"] <= 30000):
        return None
    peaks, pair = row.get("peak"), row.get("monitor")
    if not (isinstance(peaks, list) and len(peaks) == 6 and isinstance(pair, list) and len(pair) == 2):
        return None
    if any(type(x) is not int or not 0 <= x <= 32768 for x in peaks + pair):
        return None
    # Require at least -60 dBFS on Ls, with all other measured channels silent.
    if peaks[4] < 33 or sum(peaks) != peaks[4]:
        return None
    if source == "00F3" and row["isolated"] == 1 and pair == [0, 0]:
        return "00F3 isolated Ls, slots 0-1 zero"
    if row["isolated"] == 0 and pair[0] and not pair[1]:
        return source + " Ls with left monitor"
    return None


def rear_test(data):
    if (not isinstance(data, dict) or data.get("schema") != 1 or
            data.get("channels") != ["L", "R", "C", "LFE", "Ls", "Rs"] or
            data.get("monitorSlots") != [0, 1] or not isinstance(data.get("samples"), list)):
        raise ValueError("unexpected Statistics format")
    prev = label = None
    spans = {}
    for row in data["samples"]:
        name = control(row)
        if name:
            if (label != name or any(row.get(k) != prev.get(k) for k in ("format", "errors", "amp", "player")) or
                    row["blocks"] <= prev["blocks"] or not 0 < prev["ageMs"] - row["ageMs"] <= 1500):
                start = row["ageMs"]
                count = 0
            count += 1
            if count >= 3 and start - row["ageMs"] >= 1000:
                spans[name] = max(spans.get(name, 0), start - row["ageMs"])
        prev, label = row, name
    return " / ".join(f"{k}, span={v}ms" for k, v in spans.items()) or "No continuous Ls control"


def status_samples(data):
    """Distinct observations in a Statistics export. A TX never implies a BMW response."""
    seen = set()
    for row in data["samples"]:
        if not isinstance(row, dict):
            continue
        route = row.get("source")
        if route not in ("00F3", "00FC") or any(type(row.get(k)) is not int or row[k] != 1
                                              for k in ("playing", "apac")):
            continue
        if type(row.get("ageMs")) is not int or not 0 <= row["ageMs"] <= 30000:
            continue
        observations = []
        fields = [row.get(k) for k in ("bmwKind", "bmwSrc", "bmwLayout", "bmwToAmp", "bmwAgeMs")]
        if all(type(x) is int for x in fields):
            kind, src, layout, amp, age = fields
            if amp in (0, 1) and 0 <= age < 2**32:
                target = "amp" if amp else "client"
                if kind == 1 and src == 0 and layout == 2:
                    observations.append(f"{route} BMW reset to {target}")
                elif kind == 2 and src in (1, 2) and layout in (2, 13):
                    observations.append(f"{route} BMW SrcNr={src} layout={layout:02X} to {target}")
        tx = row.get("txSrc")
        if (type(row.get("queued")) is int and row["queued"] == 1 and
                type(tx) is int and tx == (1 if route == "00F3" else 2)):
            observations.append(f"{route} TX queued SrcNr={tx} layout=0D")
        for item in observations:
            if item not in seen:
                seen.add(item)
                yield item


def inspect_file(path):
    limit = 32 * 1024 * 1024
    if path.suffix.lower() == ".zip":
        with zipfile.ZipFile(path) as archive:
            logs = [f for f in archive.infolist() if f.filename.rsplit("/", 1)[-1] == "knob.log"]
            if len(logs) != 1 or logs[0].file_size > limit:
                raise ValueError("expected one knob.log up to 32 MiB")
            with archive.open(logs[0]) as src, io.TextIOWrapper(src, encoding="utf-8-sig", errors="replace") as stream:
                yield from events(stream)
    elif path.stat().st_size > limit:
        raise ValueError("input too large")
    else:
        with path.open(encoding="utf-8-sig", errors="replace") as stream:
            if path.suffix.lower() == ".json":
                data = json.load(stream)
                yield rear_test(data)
                yield from status_samples(data)
            else:
                yield from events(stream)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("files", nargs="+", type=Path)
    failed = False
    for i, path in enumerate(parser.parse_args().files, 1):
        print(f"Input {i}")
        try:
            rows = list(inspect_file(path))
            print("\n".join(rows) or "No attributable events")
        except (OSError, ValueError, RuntimeError, zipfile.BadZipFile) as exc:
            print("Cannot read input", type(exc).__name__)
            failed = True
    raise SystemExit(int(failed))
