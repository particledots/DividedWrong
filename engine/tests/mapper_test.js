// Runs the real Divided Wrong Mapper with a stand-in for Logic's Scripter, fed by the engine's real MIDI stream (dw_ccdump), alone
// and on one track with the 8-Bit Cyfucked and Tetrad mappers in every order. Adapted from 8-Bit Cyfucked's mapper test.
// Usage: DW_CCDUMP=<path> node mapper_test.js <DividedWrong-Mapper.js> <Cyfucked-Mapper.js> <Tetrad-Mapper.js>
"use strict";
const fs = require("fs");
const { execFileSync } = require("child_process");
const { make } = require("./scripter.js");
let checks = 0, failures = 0;
function expect(ok, what) { checks++; if (!ok) { failures++; console.log("FAIL: " + what); } }
const [text, cyfText, tetradText] = process.argv.slice(2, 5).map(f => fs.readFileSync(f, "utf8"));

const CH = 4, COARSE = { 20: 1, 21: 2, 22: 3 }, FINE = { 52: 1, 53: 2, 54: 3 };
const SOURCES = ["Off", "3-Bit", "8-Bit", "Clock speed", "Clock", "/2", "/3", "/4", "/5", "/6", "/7", "/8", "Bus 1", "Bus 2", "1-Bit"];
const events = [], finals = [], pulses = SOURCES.map(() => 0);
for (const line of execFileSync(process.env.DW_CCDUMP, ["60", "10", "2", "9"], { maxBuffer: 1 << 28 }).toString().trim().split("\n")) {
    const p = line.split(" ");
    if (p[2] === "cc") events.push({ sample: +p[0], channel: +p[1], number: +p[3], value: +p[4] });
    else if (p[2] === "final") finals[1 + +p[3]] = +p[4];
    else if (p[2] === "clock") for (let i = 0; i < 11; i++) if ((+p[3] >> i) & 1) pulses[4 + i]++;
}
expect(events.length > 1000 && events.every(e => e.channel === CH), "a real stream on channel 4 (" + events.length + ")");
const truth = SOURCES.map(() => []), coarse = [0, 0, 0, 0];
for (const e of events) {
    if (e.number in COARSE) coarse[COARSE[e.number]] = e.value;
    else if (e.number in FINE) truth[FINE[e.number]].push((coarse[FINE[e.number]] * 128 + e.value) / 16383);
    else truth[e.number - 102 + 4].push(e.value >= 64 ? 1 : 0);
}
for (const k of [1, 2]) expect(Math.round(truth[k][truth[k].length - 1] * 16383) === finals[k], SOURCES[k] + ": the last value sent is the register's");
for (let k = 4; k < 15; k++) expect(truth[k].filter(v => v === 1).length === pulses[k], SOURCES[k] + ": one gate for each of its " + pulses[k] + " pulses (" + truth[k].filter(v => v === 1).length + ")");

const near = (a, b) => Math.abs(a - b) < 1e-9, dedupe = a => a.filter((v, i) => i === 0 || v !== a[i - 1]);
const eq = (a, b) => a.length === b.length && a.every((v, i) => near(v, b[i]));
const lane = (s, n) => s.out.targets.filter(t => t.target === "Lane " + n + " target").map(t => t.value);
{
    const { params } = make(text, {}, false), names = params.map(p => p.name);
    expect(params.length === 33 && new Set(names).size === 33, "33 settings, all with their own name");
    expect(params.filter(p => p.type === "target").length === 8 && params.every(p => ["lin", "menu", "target"].includes(p.type)), "8 Learn targets, only types Scripter knows");
    expect(params[0].name === "Divided Wrong MIDI channel" && params[0].defaultValue === 4, "channel setting, 4 by default");
    expect(params.find(p => p.name === "Lane 1 source").valueStrings.join() === SOURCES.join(), "Source menu in its fixed order");
    expect([1, 2, 3, 4, 5].map(i => SOURCES[params.find(p => p.name === "Lane " + i + " source").defaultValue]).join() === "3-Bit,8-Bit,Clock,Clock speed,Off", "the first four lanes come set up");
    expect(/^[\x09\x0a\x0d -~]*$/.test(text), "plain characters only (safe to paste)");
}
{   // everything else passes
    const s = make(text, {}, false), S = s.sandbox;
    for (const e of events) S.HandleMIDI(new S.ControlChange(e));
    expect(s.out.passed.length === 0, "its own stream stops at the mapper");
    const others = [new S.NoteOn({ pitch: 64 }), new S.NoteOff({ pitch: 64 }), new S.NoteOn({ channel: CH, pitch: 45 }), new S.PitchBend({ value: 1000 }), new S.ControlChange({ number: 1, value: 90 }),
                    new S.ControlChange({ channel: 8, number: 20, value: 90 }), new S.ControlChange({ channel: 1, number: 102, value: 90 }), new S.ControlChange({ channel: CH, number: 7, value: 100 })];
    others.forEach(e => S.HandleMIDI(e));
    expect(s.out.passed.length === others.length && s.out.passed.every((e, i) => e === others[i]), "notes, pitch bend and other CC pass unchanged");
}
for (const viaPanel of [true, false]) for (let first = 1; first < 15; first += 7) {
    const set = {}; for (let i = 0; i < 7; i++) set["Lane " + (i + 1) + " source"] = first + i;
    Object.assign(set, { "Lane 8 source": first, "Lane 8 min %": 100, "Lane 8 max %": 30 });
    const s = make(text, set, viaPanel); for (const e of events) s.sandbox.HandleMIDI(new s.sandbox.ControlChange(e));
    for (let i = 0; i < 7; i++) expect(eq(lane(s, i + 1), dedupe(truth[first + i])) && lane(s, i + 1).length > 5, "a lane follows " + SOURCES[first + i] + " value for value");
    expect(eq(lane(s, 8), dedupe(truth[first].map(v => 1 - 0.7 * v))), "Min above Max turns it upside down");
}
{   // three plugins on one track, in every order
    const mixed = []; let k = 0;
    for (const e of events) { mixed.push(e); const v = (k++ * 37) % 16384; mixed.push({ channel: 8, number: 20, value: v >> 7 }, { channel: 8, number: 52, value: v & 127 }, { channel: 12, number: 2, value: v >> 7 }, { channel: 12, number: 34, value: v & 127 }); }
    const kinds = { D: { text, settings: {} }, C: { text: cyfText, settings: { "Lane 1 source": 1 } }, T: { text: tetradText, settings: { "Lane 1 source": 1 } } };
    for (const order of ["DCT", "DTC", "CDT", "CTD", "TDC", "TCD"]) {
        const instrument = [], made = {}; let next = ev => instrument.push(ev);
        for (const letter of order.split("").reverse()) { const pass = next, m = make(kinds[letter].text, kinds[letter].settings, true, pass); made[letter] = m; next = ev => m.sandbox.HandleMIDI(new m.sandbox[ev.constructor.name](Object.assign({}, ev))); }
        const f = made[order[0]]; for (const m of mixed) f.sandbox.HandleMIDI(new f.sandbox.ControlChange(m)); f.sandbox.HandleMIDI(new f.sandbox.NoteOn({ pitch: 50 }));
        expect(eq(lane(made.D, 1), dedupe(truth[1])) && eq(lane(made.D, 3), dedupe(truth[4])) && lane(made.C, 1).length > 100 && lane(made.T, 1).length > 100, "each mapper follows its own plugin, order " + order);
        expect(instrument.length === 1 && instrument[0].pitch === 50, "only the note reaches the instrument, order " + order);
    }
}
console.log(failures === 0 ? "mapper tests: " + checks + " checks passed" : "mapper tests: " + failures + " of " + checks + " checks FAILED");
process.exit(failures === 0 ? 0 : 1);
