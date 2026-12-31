// The knob moves the real mapper makes from the engine's real stream, for the Kayak Ummulator link test. Prints
// "<sample> <lane> <value>" for every move, "<sample> note <number> <velocity>" for the 8-Bit melody, "<sample> clock".
// Usage: DW_CCDUMP=<path> node link_moves.js <DividedWrong-Mapper.js> <seconds> <feedback> <step>
"use strict";
const fs = require("fs");
const { execFileSync } = require("child_process");
const { make } = require("./scripter.js");
const [script, seconds, feedback, step] = process.argv.slice(2);
const out = []; let at = 0;
const s = make(fs.readFileSync(script, "utf8"), { "Lane 5 source": 13, "Lane 6 source": 14 }, true, null, (target, value) => out.push(at + " " + target.split(" ")[1] + " " + value));
for (const line of execFileSync(process.env.DW_CCDUMP, [seconds, "10", feedback, step], { maxBuffer: 1 << 28 }).toString().trim().split("\n")) {
    const p = line.split(" "); at = +p[0];
    if (p[2] === "cc") { if (+p[3] === 102 && +p[4] === 127) out.push(at + " clock"); s.sandbox.HandleMIDI(new s.sandbox.ControlChange({ channel: +p[1], number: +p[3], value: +p[4] })); }
    if (p[2] === "note") out.push(at + " note " + p[3] + " " + p[4]);
}
fs.writeSync(1, out.join("\n") + "\n");
