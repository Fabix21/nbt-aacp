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
ctx.Stats_Surround(null);
assert.equal(vm.runInContext("surroundMeters[0].value",ctx),0);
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
