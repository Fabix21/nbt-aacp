// Exercise the actual embedded script, including offline WAV export, without a car.
const fs = require("node:fs"), vm = require("node:vm"), assert = require("node:assert/strict");
const file = __dirname + "/../src/remote/wwwroot/static/stats_8A2F51C07E64.js";
const elements = {}, document = {
    addEventListener(){}, querySelectorAll(){return [];},
    createElement(){return {append(){},addEventListener(){}};},
    getElementById(id){return elements[id] ||= this.createElement();}
};
const ctx = vm.createContext({document, cbSocketOnOpen:[],cbSocketOnMessage:[],cbDisplayDefault:[]});
vm.runInContext(fs.readFileSync(file,"utf8").replaceAll("[[_statsMs]]","500"), ctx);
ctx.Stats_Surround({format:65,source:"00FC",blocks:123,peak:[32768,0,0,0,0,0],playing:1,queued:1});
assert.match(elements.surroundSource.textContent,/APAC 5\.1/);
assert.match(elements.surroundEq.textContent,/queued/);
assert.equal(vm.runInContext("surroundMeters[0].value",ctx),60);
ctx.Stats_Surround({format:1,source:"00FC",blocks:123,peak:[],mediaPeak:16384,navPeak:8192,gainQ12:4096,duckPct:25,speech:1});
assert.match(elements.surroundSource.textContent,/Music -6.*Nav -12.*gain 0 dB.*25%.*speech/);
ctx.Stats_AudioSample({source:"00FC",navPeak:13000,mediaPeak:8200,duckPct:25},0);
assert.equal(JSON.parse(ctx.Stats_AudioExport(0)).samples[0].navPeak,13000);
ctx.Stats_Surround({format:65,source:"00F3",blocks:124,peak:[0,0,0,0,1000,0],
    monitor:[0,0],isolated:1,playing:1,queued:1,rejected:0});
assert.match(elements.surroundSource.textContent,/mixer/i);
assert.match(elements.surroundMonitor.textContent,/0.*1.*muted/i);
ctx.Stats_Surround({format:65,source:"00F3",blocks:125,peak:[0,0,0,0,1000,0],
    monitor:[280,0],isolated:0,playing:1,queued:1,rejected:0});
assert.match(elements.surroundMonitor.textContent,/280/);
assert.doesNotMatch(elements.surroundMonitor.textContent,/muted/i);
ctx.Stats_Surround({peak:[],playing:1,source:"00F3",bmwKind:1,bmwAgeMs:1203,bmwSrc:0,bmwLayout:2,queued:1,txSrc:1});
assert.match(elements.surroundEq.textContent,/BMW reset.*TX SrcNr 1/);
assert.doesNotMatch(elements.surroundEq.textContent,/BMW stereo/);
ctx.Stats_Surround({peak:[],playing:1,source:"00F3",bmwKind:2,bmwAgeMs:750,bmwSrc:1,bmwLayout:2,queued:1,txSrc:1,bmwToAmp:1});
assert.match(elements.surroundEq.textContent,/→ amp/);
assert.match(elements.surroundEq.textContent,/BMW SrcNr 1.*stereo.*750 ms.*TX SrcNr 1/);
ctx.Stats_Surround({peak:[],playing:1,source:"00F3",nativeCC:13,queued:0});
assert.doesNotMatch(elements.surroundEq.textContent,/5\.1/);
ctx.Stats_Surround(null);
assert.equal(elements.surroundMonitor.textContent,"");
assert.equal(vm.runInContext("surroundMeters[0].value",ctx),0);
const audio = {source:"00F3",format:65,blocks:401,isolated:1,monitor:[0,0],peak:[0,0,0,0,822,0],
    queued:1,bmwKind:2,bmwAgeMs:600,bmwSrc:1,bmwLayout:2,txSrc:1,amp:"0102",title:"private",nested:{secret:1}};
ctx.Stats_AudioSample(audio,1000);
ctx.Stats_AudioSample(null,2000);
ctx.Stats_AudioSample({...audio,blocks:403,peak:[0,0,0,0,812,0,"private"]},3000);
const history = ctx.Stats_AudioExport(31001);
assert.doesNotMatch(history,/private|secret|title/);
const capture = JSON.parse(history);
assert.equal(capture.samples.length,2);
assert.equal(capture.samples[0].source,null);
assert.equal(capture.samples[1].ageMs,28001);
assert.equal(capture.samples[1].blocks,403);
assert.deepEqual(capture.samples[1].monitor,[0,0]);
assert.deepEqual(capture.samples[1].peak,[0,0,0,0,812,0]);
assert.equal(capture.samples[1].isolated,1);
assert.deepEqual(["bmwKind","bmwAgeMs","bmwSrc","bmwLayout","txSrc"].map(k=>capture.samples[1][k]),[2,600,1,2,1]);
assert.equal(JSON.parse(ctx.Stats_AudioExport(34000)).samples.length,0);
ctx.cbSocketOnMessage[0]({data:JSON.stringify({action:"stats",data:{surround:audio}})});
assert.equal(JSON.parse(ctx.Stats_AudioExport()).samples.at(-1).blocks,401);
const b = Buffer.from(ctx.Stats_SurroundWave());
assert.equal(b.readUInt32LE(4),b.length-8);
assert.equal(b.readUInt32LE(64),b.length-68);
assert.equal(b.readUInt16LE(22),6);
assert.equal(b.readUInt32LE(24),48000);
assert.equal(b.readUInt32LE(40),0x60f);
assert.equal(b.subarray(44,60).toString("hex"),"0100000000001000800000aa00389b71");
for (let c=0;c<6;c++) {
    let peak=0;
    for(let i=0;i<144000;i++) for(let j=0;j<6;j++) {
        const sample=b.readInt16LE(68+(c*144000+i)*12+2*j);
        if(c!==j) assert.equal(sample,0);
        peak=Math.max(peak,Math.abs(sample));
    }
    assert.equal(peak,3276);
}
if(process.argv[2]) fs.writeFileSync(process.argv[2],b);
console.log("Web meter, stale reset, WAV header, -20 dBFS and 6/6 isolated channels OK");
