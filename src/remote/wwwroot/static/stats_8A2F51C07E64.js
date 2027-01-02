// The statistics (stats.hpp): asked for only while the tab is in front.
var stats_active = false, stats_sort = 2, stats_down = true, stats_history = [], stats_memory = [], stats_last;
const stats_input = document.getElementById("statsMs");

function Stats_Ask() {
    const on = stats_active && !document.hidden;
    if (socket !== undefined && socket.readyState === WebSocket.OPEN)
        socket.send(JSON.stringify({ "action": "stats", "content": JSON.stringify({ "on": on ? 1 : 0, "ms": Math.round(Number(stats_input.value) * 1000) || [[_statsMs]] }) }));
}
function Stats_Display(e) {
    displayDefault(e);
    stats_active = true;
    Stats_Ask();
    if (e) updateUrl(e);
}
function Stats_Row(cells, bold) {
    const tr = document.createElement("tr");
    cells.forEach((text, i) => {
        const td = document.createElement("td");
        td.textContent = text;
        if (i || cells.right) td.className = "text-end";
        tr.appendChild(td);
    });
    if (bold) tr.className = "fw-bold";
    return tr;
}
const Stats_Percent = (v) => v.toFixed(1) + " %", Stats_MB = (v) => v < 0 ? "-" : (v / 1048576).toFixed(1) + " MB";

function Stats_Graph(id, values, color) {    // percent, the newest on the right
    const canvas = document.getElementById(id), g = canvas.getContext("2d"), n = 120;
    if (canvas.width != canvas.clientWidth && canvas.clientWidth) canvas.width = canvas.clientWidth;
    const w = canvas.width, h = canvas.height, step = w / (n - 1);
    g.clearRect(0, 0, w, h);
    g.strokeStyle = "#444";
    g.lineWidth = 1;
    for (const y of [0.25, 0.5, 0.75]) { g.beginPath(); g.moveTo(0, h * y); g.lineTo(w, h * y); g.stroke(); }
    g.strokeStyle = color;
    g.lineWidth = 2;
    g.beginPath();
    values.forEach((v, i) => { const x = w - (values.length - 1 - i) * step, y = h - 1 - v / 100 * (h - 2); i ? g.lineTo(x, y) : g.moveTo(x, y); });
    g.stroke();
}
function Stats_Filter(programs) {             // "a,b": every program with a or b in its name
    const words = document.getElementById("statsFilter").value.toLowerCase().split(",").map((w) => w.trim()).filter((w) => w);
    return words.length ? programs.filter((p) => words.some((w) => p[1].toLowerCase().includes(w))) : programs;
}
function Stats_Show() {
    const d = stats_last;
    if (!d) return;
    document.getElementById("statsTotal").textContent = d.total < 0 ? "-" : Stats_Percent(d.total);
    document.getElementById("statsMemory").textContent = d.all ? Stats_MB(d.all - d.free) + " / " + Stats_MB(d.all) : "-";
    document.getElementById("statsGroups").replaceChildren(...d.groups.map((p) => Stats_Row([p.name, p.budget + " %", Stats_Percent(p.now), Stats_Percent(p.second), Stats_Percent(p.ten)])));
    const shown = Stats_Filter(d.programs), sum = document.getElementById("statsSum");
    const sorted = shown.slice().sort((a, b) => {
        const x = a[stats_sort], y = b[stats_sort], o = typeof x == "string" ? x.localeCompare(y) : x - y;
        return (stats_down ? -o : o) || b[2] - a[2] || a[0] - b[0];
    });
    document.getElementById("statsPrograms").replaceChildren(...sorted.map((p) => Stats_Row([p[1], p[0], Stats_Percent(p[2]), p[3], p[4], Stats_MB(p[5])], p[0] == d.own)));
    sum.classList.toggle("d-none", shown.length == d.programs.length);
    if (shown.length != d.programs.length) {
        const row = Stats_Row(["[[Together]]", shown.length, Stats_Percent(shown.reduce((v, p) => v + p[2], 0)), "", shown.reduce((v, p) => v + p[4], 0), Stats_MB(shown.reduce((v, p) => v + Math.max(p[5], 0), 0))]);
        sum.replaceChildren(...row.children);
    }
    const rows = d.pictures.map((p, i) => Stats_Row(Object.assign([i ? p[0] - d.pictures[i - 1][0] : "", p[1], p[2], p[3], p[4], p[5], p[6], p[7]], { right: true })));
    document.getElementById("statsPictures").replaceChildren(...rows.reverse());
    Stats_Graph("statsGraph", stats_history, "#4caf50");
    Stats_Graph("statsMemoryGraph", stats_memory, "#42a5f5");
}
for (const th of document.querySelectorAll("#statsHead th")) th.addEventListener("click", () => {
    const col = Number(th.dataset.col);
    stats_down = col == stats_sort ? !stats_down : col != 1 && col != 0;
    stats_sort = col;
    Stats_Show();
});
stats_input.value = [[_statsMs]] / 1000;
stats_input.addEventListener("change", Stats_Ask);
document.getElementById("statsFilter").addEventListener("input", Stats_Show);
document.addEventListener("visibilitychange", Stats_Ask);
cbDisplayDefault.push((e) => {
    if (!stats_active) return;
    stats_active = false;
    Stats_Surround(null);
    Stats_Ask();
});
cbSocketOnOpen.push((event) => { if (stats_active) Stats_Ask(); });
cbSocketOnMessage.push((event) => {
    if (typeof event.data != "string" || !event.data.startsWith('{"action":"stats"')) return;
    stats_last = JSON.parse(event.data).data;
    Stats_AudioSample(stats_last.surround);
    Stats_Surround(stats_last.surround);
    if (stats_last.total >= 0) stats_history.push(stats_last.total);
    if (stats_last.all) stats_memory.push(100 - 100 * stats_last.free / stats_last.all);
    for (const values of [stats_history, stats_memory]) if (values.length > 120) values.shift();
    if (stats_active) Stats_Show();
});

// The browser builds the test locally. No remote tone injection or volume changes.
function Stats_SurroundWave() {
    const rate = 48000, frames = 3 * rate, size = 6 * frames * 12;
    const wave = new ArrayBuffer(68 + size), data = new DataView(wave);
    const word = (i, n) => data.setUint16(i, n, true);
    const dword = (i, n) => data.setUint32(i, n, true);
    const text = (i, s) => Array.from(s).forEach((ch, j) => data.setUint8(i+j, ch.charCodeAt(0)));
    text(0, "RIFF"); dword(4, size+60); text(8, "WAVEfmt "); dword(16, 40);
    word(20, 0xfffe); word(22, 6); dword(24, rate); dword(28, rate*12);
    word(32, 12); word(34, 16); word(36, 22); word(38, 16);
    dword(40, 0x60f); // FL FR FC LFE SL SR
    dword(44, 1); word(50, 0x10); // KSDATAFORMAT_SUBTYPE_PCM
    new Uint8Array(wave, 52, 8).set([128,0,0,170,0,56,155,113]);
    text(60, "data"); dword(64, size);
    [440, 554, 660, 60, 392, 494].forEach((hz, channel) => {
        for (let i=0; i<frames; ++i) {
            const t = i / rate, pulse = t % 1;
            const envelope = Math.max(0, Math.min(1, pulse*40, (0.72-pulse)*40));
            const sample = 3276 * envelope * Math.sin(2*Math.PI*hz*t);
            data.setInt16(68 + 12*(channel*frames+i) + 2*channel, Math.round(sample), true);
        }
    });
    return wave;
}
function Stats_SaveFile(name, data, type) {
    const url = URL.createObjectURL(new Blob([data], {type}));
    const a = document.createElement("a");
    a.href = url;
    a.download = name;
    a.click();
    setTimeout(() => URL.revokeObjectURL(url), 60000);
}
document.getElementById("surroundWav").addEventListener("click", () => {
    Stats_SaveFile("NBT-5.1-L-R-C-LFE-Ls-Rs.wav", Stats_SurroundWave(), "audio/wav");
});
// Keep only numeric audio telemetry from received samples, never a full stats message.
const surroundHistory = [];
const surroundSave = document.getElementById("surroundSave");
function Stats_AudioTrim(now) {
    while (surroundHistory.length && (now - surroundHistory[0].at > 30000 || now < surroundHistory[0].at))
        surroundHistory.shift();
}
function Stats_AudioSample(d, now = Date.now()) {
    Stats_AudioTrim(now);
    const row = {at:now, source:null};
    if (d && ["00F3","00FC"].includes(d.source)) {
        row.source = d.source;
        const number = n => Number.isInteger(n) ? n : null;
        for (const key of ["format","blocks","partial","errors","playing","apac","nativeCC","queued","rejected","isolated",
                           "bmwKind","bmwSrc","bmwLayout","bmwAgeMs","txSrc","bmwToAmp",
                           "mediaPeak","navPeak","gainQ12","duckPct","speech"])
            row[key] = number(d[key]);
        for (const key of ["amp","player","hdd","oe"])
            row[key] = typeof d[key] === "string" && /^[0-9A-F]{4}$/.test(d[key]) ? d[key] : null;
        row.peak = Array.isArray(d.peak) ? d.peak.slice(0,6).map(number) : null;
        row.monitor = Array.isArray(d.monitor) ? d.monitor.slice(0,2).map(number) : null;
    }
    surroundHistory.push(row);
    if (surroundHistory.length > 150) surroundHistory.shift();
    surroundSave.disabled = !surroundHistory.some(s => s.source);
}
function Stats_AudioExport(now = Date.now()) {
    Stats_AudioTrim(now);
    return JSON.stringify({schema:1, channels:["L","R","C","LFE","Ls","Rs"], monitorSlots:[0,1],
        samples:surroundHistory.map(({at,...row}) => ({ageMs:now-at,...row}))});
}
surroundSave.addEventListener("click", () => {
    const json = Stats_AudioExport();
    if (!surroundHistory.some(s => s.source)) { surroundSave.disabled = true; return; }
    Stats_SaveFile("NBT-audio-" + Date.now() + ".json", json, "application/json");
});
const surroundMeters = ["Left", "Right", "Center", "LFE", "Left surround", "Right surround"].map((name) => {
    const cell = document.createElement("label"), bar = document.createElement("progress");
    cell.className = "col-6 col-md-4 small";
    bar.max = 60;
    bar.value = 0;
    bar.className = "w-100 d-block";
    cell.append(name, bar);
    document.getElementById("surroundPeaks").append(cell);
    return bar;
});
function Stats_Surround(d) {
    const fmt = {0:"No buffered PCM",1:"Interrupted",23:"AAC 2.0",65:"APAC 5.1",66:"APAC 5.1.2 folded to 5.1",100:"Realtime stereo"};
    const input = d && [23,65,66].includes(d.format) ? " · 48 kHz" : "";
    const output = d && d.blocks ? " → 44.1 kHz · 8 mixer slots" : "";
    document.getElementById("surroundSource").textContent = d
        ? d.source + " · " + (fmt[d.format] || "Unknown") + input + output
        : "Waiting for Music Collection (00FC)";
    if (d && d.source === "00FC" && d.gainQ12 > 0) {
        const peak = v => v > 0 ? Math.round(20 * Math.log10(v / 32768)) + " dBFS" : "—";
        document.getElementById("surroundSource").textContent +=
            " · Input peaks · Music " + peak(d.mediaPeak) + " · Nav " + peak(d.navPeak) +
            " · Set gain " + Math.round(20 * Math.log10(d.gainQ12 / 4096)) + " dB" +
            " · Music level " + d.duckPct + "%" + (d.speech ? " · speech" : "");
    }
    const address = value => !value || value === "0000" ? "—" : value;
    const monitor = d && d.blocks && d.monitor && d.format && d.format !== 1;
    document.getElementById("surroundMonitor").textContent = monitor
        ? "Slots 0–1 · " + (d.isolated && !d.monitor[0] && !d.monitor[1] ? "muted · " : "")
            + "PCM peaks " + d.monitor[0] + " / " + d.monitor[1]
        : "";
    let state = "Inactive";
    if (d && d.playing) {
        state = d.bmwKind === 1 ? "BMW reset" : d.bmwKind === 2
            ? "BMW SrcNr " + d.bmwSrc + " · " + (d.bmwLayout === 13 ? "5.1" : "stereo")
            : d.bmwKind === 3 ? "Unknown BMW format" : "No matched BMW reply";
        if (d.bmwKind) state += (d.bmwToAmp ? " → amp" : " → client") + " · " + d.bmwAgeMs + " ms ago";
        if (d.queued) state += (d.txSrc ? " · TX SrcNr " + d.txSrc : "") + " · 5.1 report queued";
    }
    document.getElementById("surroundEq").textContent = d
        ? "MOST · Amp " + address(d.amp) + " · 00FC (24/40) " + address(d.hdd) + " · F3 (24/50) " + address(d.oe)
            + " · C2A · " + state + " · Rejected sends " + d.rejected : "";
    document.getElementById("surroundCounters").textContent = d
        ? "A2I blocks " + d.blocks + " · Partial or empty " + d.partial + " · Write errors " + d.errors : "";
    surroundMeters.forEach((meter, i) => {
        const db = d && d.peak[i] ? Math.max(-60,20*Math.log10(d.peak[i]/32768)) : -60;
        meter.value = db + 60;
        meter.title = db.toFixed(1) + " dBFS";
    });
}
