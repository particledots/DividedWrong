// Divided Wrong Mapper, for Logic's Scripter (MIDI FX). Version 0.1.0. Based on the Tetrad Mapper.
//
// Divided Wrong sends its values and gates as MIDI CC on MIDI channel 4 (unless you changed it):
//   3-Bit        CC 20 (coarse) + 52 (fine)      switched on with "Sends CC" in its 3-Bit section
//   8-Bit        CC 21 + 53                      switched on with "Sends CC" in its 8-Bit section
//   Clock speed  CC 22 + 54                      these and the gates: "Gates + clock as CC"
//   Gates        CC 102 the clock, 103 to 109 the divisions /2 to /8, 110 Bus 1, 111 Bus 2, 112 1-Bit
//                (127 while high, 0 while low)
// This script turns them into movements of knobs on any plugin BELOW it on the same channel strip (the instrument, or
// an audio effect).
//
// Setup, once per Mac (and again after each new version of this script):
//   Add Scripter in a MIDI FX slot below Divided Wrong, click "Open Script in Editor", delete everything, paste this whole
//   file, click "Run Script", close the editor, and in Scripter's preset menu choose "Save As..." and call it
//   "Divided Wrong Mapper". From then on it is in Scripter's preset menu.
// Per track:
//   Divided Wrong in a MIDI FX slot, Scripter with the "Divided Wrong Mapper" preset in a slot below it.
//   For each lane you want: pick a Source, open its Target menu, choose "Learn plug-in parameter" and move the knob
//   you want to modulate. Min and Max set the range the knob will sweep (Max below Min turns it upside down).
//   A gate jumps the knob between Min (low) and Max (high). Need more than 8 lanes? Add a second Scripter with the same
//   preset below the first.
//
// Clock speed is made for Kayak Ummulator's UFG Time: with Min 0 and Max 100 one UFG cycle lasts exactly one clock.
//
// Divided Wrong's CC messages stop here, so they never reach the instrument. Everything else passes through unchanged.

var PluginParameters = [
    { name: "Divided Wrong MIDI channel", type: "lin", minValue: 1, maxValue: 16, numberOfSteps: 15, defaultValue: 4 }
];

var LANES = 8;
// This order is fixed: saved lanes keep their source.
var SOURCES = ["Off", "3-Bit", "8-Bit", "Clock speed", "Clock",
               "/2", "/3", "/4", "/5", "/6", "/7", "/8", "Bus 1", "Bus 2", "1-Bit"];
// What the first four lanes are set to at first: with Kayak Ummulator only the targets have to be learned.
var FIRST = [1, 2, 4, 3];

for (var lane = 1; lane <= LANES; lane++) {
    PluginParameters.push({ name: "Lane " + lane + " source", type: "menu", valueStrings: SOURCES, defaultValue: lane <= FIRST.length ? FIRST[lane - 1] : 0 });
    PluginParameters.push({ name: "Lane " + lane + " target", type: "target" });
    PluginParameters.push({ name: "Lane " + lane + " min %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 1000, defaultValue: 0 });
    PluginParameters.push({ name: "Lane " + lane + " max %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 1000, defaultValue: 100 });
}

// For every CC number Divided Wrong uses: the Source it belongs to (index into SOURCES), and how it is sent.
var COARSE_OF = [], FINE_OF = [], GATE_OF = [];
(function () {
    for (var v = 0; v < 3; v++) { COARSE_OF[20 + v] = 1 + v; FINE_OF[52 + v] = 1 + v; }
    for (var g = 0; g < 11; g++) GATE_OF[102 + g] = 4 + g;
})();

var channel = 4;
var laneSource = [], laneMin = [], laneMax = [], laneTarget = [], laneLast = [];
var coarse = [];
var ready = false;

for (var i = 0; i < LANES; i++) {
    laneSource.push(0); laneMin.push(0); laneMax.push(1); laneLast.push(-1);
    laneTarget.push("Lane " + (i + 1) + " target");
}
for (var j = 0; j < SOURCES.length; j++) coarse.push(64);

function readAll() {
    channel = Math.round(GetParameter("Divided Wrong MIDI channel"));
    for (var i = 0; i < LANES; i++) {
        laneSource[i] = Math.round(GetParameter("Lane " + (i + 1) + " source"));
        laneMin[i] = GetParameter("Lane " + (i + 1) + " min %") / 100;
        laneMax[i] = GetParameter("Lane " + (i + 1) + " max %") / 100;
        laneLast[i] = -1;
    }
    ready = true;
}

function ParameterChanged(index, value) {
    if (index == 0) { channel = Math.round(value); return; }
    var lane = Math.floor((index - 1) / 4), which = (index - 1) % 4;
    if (lane < 0 || lane >= LANES) return;
    if (which == 0) laneSource[lane] = Math.round(value);
    else if (which == 2) laneMin[lane] = value / 100;
    else if (which == 3) laneMax[lane] = value / 100;
    laneLast[lane] = -1;
}

function moveLanes(source, v) {
    for (var lane = 0; lane < LANES; lane++) {
        if (laneSource[lane] != source) continue;
        var x = laneMin[lane] + (laneMax[lane] - laneMin[lane]) * v;
        if (x == laneLast[lane]) continue;
        laneLast[lane] = x;
        var t = new TargetEvent();
        t.target = laneTarget[lane];
        t.value = x;
        t.send();
    }
}

function HandleMIDI(event) {
    if (!ready) readAll();
    if (event instanceof ControlChange && event.channel == channel) {
        var n = event.number, src = COARSE_OF[n];
        if (src !== undefined) {
            coarse[src] = event.value;              // wait for the fine part
            return;
        }
        src = FINE_OF[n];
        if (src !== undefined) {
            moveLanes(src, (coarse[src] * 128 + event.value) / 16383);
            return;
        }
        src = GATE_OF[n];
        if (src !== undefined) {
            moveLanes(src, event.value >= 64 ? 1 : 0);
            return;
        }
    }
    event.send();
}
