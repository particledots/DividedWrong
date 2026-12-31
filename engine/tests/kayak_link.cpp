// The Kayak Ummulator link, proved on Kayak Ummulator's own engine (cloned from particledots/Kayak-Ummulator at a fixed commit, not
// changed): Divided Wrong's real MIDI, through the real mapper script, moves Kayak's real knobs, as Logic would do it: a moved knob
// is seen at the start of the next audio buffer, a note at its own sample.
// Reads link_moves.js's output from stdin. Usage: kayak_link <buffer size>
//
// Kayak is set up as INSTALL.txt says: UFG Mode One-shot, UFG Keys Trigger off, Drone on; lane 3 (Clock) on UFG Trigger, lane 4
// (Clock speed) on UFG Time, lane 1 (3-Bit) on Shape, lane 2 (8-Bit) on Freq, lane 5 (Bus 2) on New Step.
#include "kayak/Engine.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

int main (int argc, char** argv)
{
    const int size = argc > 1 ? std::atoi (argv[1]) : 256, small = 16;
    struct Move { long long at; std::string what; double a = 0.0, b = 0.0; };
    std::vector<Move> moves; std::string text;
    while (std::getline (std::cin, text)) { std::istringstream in (text); Move m; in >> m.at >> m.what; in >> m.a >> m.b; moves.push_back (m); }

    kayak::Engine e; e.prepare (48000.0, size); kayak::Params p;
    p.ufgMode = kayak::UfgOneShot; p.keysTrig = false; p.drone = true; p.ufgLevel = 0.5f; p.length = 7;
    p.follows = kayak::FollowUfg; p.order = 0.0f; p.harmonic = 0.19f;                        // a Mod that follows the UFG
    p.time = -13.0f; e.setParams (p); e.startPlayback();

    std::vector<long long> clocks, starts; std::vector<double> speeds;
    std::vector<float> l ((size_t) size), r ((size_t) size); size_t next = 0; float before = -1.0f; int steps = 0, stepWas = -1, shapeMoves = 0, freqMoves = 0; double peak = 0.0;
    const long long end = moves.empty() ? 0 : moves.back().at;
    for (long long at = 0; at < end; at += size)
    {
        // Logic hands a buffer's knob moves over at the buffer's start; of several to one knob the last counts.
        std::vector<Move> notes;
        for (; next < moves.size() && moves[next].at < at + size; ++next)
        {
            const auto& m = moves[next];
            if (m.what == "clock") clocks.push_back (m.at);
            else if (m.what == "note") notes.push_back (m);
            else if (m.what == "1") { p.shape = (float) m.a; ++shapeMoves; }
            else if (m.what == "2") { p.freq = (float) (-48.0 + 96.0 * m.a); ++freqMoves; }
            else if (m.what == "3") p.trigger = m.a >= 0.5;
            else if (m.what == "4") p.time = (float) (-13.0 + 19.0 * m.a);
            else if (m.what == "5") p.newStep = m.a >= 0.5;
        }
        e.setParams (p); size_t n = 0;
        for (int from = 0; from < size; from += small)
        {
            for (; n < notes.size() && notes[n].at < at + from + small; ++n) { if (notes[n].b > 0) e.noteOn ((int) notes[n].a, (float) notes[n].b / 127.0f); else e.noteOff ((int) notes[n].a); }
            float* out[2] = { l.data() + from, r.data() + from }; e.process (out, 2, small);
            const float phase = e.ufgPhase();
            if (phase >= 0.0f && (before < 0.0f || phase < before - 0.02f)) { starts.push_back (at + from); speeds.push_back (0.0); }
            if (phase >= 0.0f && ! speeds.empty()) speeds.back() = e.ufgHz();
            before = phase;
            const int step = e.patternView().now; if (stepWas >= 0 && step != stepWas) ++steps; stepWas = step;
        }
        for (float x : l) peak = std::max (peak, (double) std::fabs (x));
    }

    // Every clock starts exactly one UFG cycle, within a buffer, and the UFG runs at the clock's speed.
    int bad = 0, fast = 0; double worst = 0.0, late = 0.0; size_t k = 0;
    for (size_t i = 0; i + 2 < clocks.size(); ++i)
    {
        while (k < starts.size() && starts[k] < clocks[i] - size - small) { ++k; ++bad; }
        if (k >= starts.size() || starts[k] > clocks[i] + size + small) { ++bad; continue; }
        late = std::max (late, std::fabs ((double) (starts[k] - clocks[i])) / 48.0);
        const double want = 48000.0 / (double) (clocks[i + 1] - clocks[i]), off = std::fabs (speeds[k] / want - 1.0); worst = std::max (worst, off); fast += off > 0.02 ? 1 : 0;
        ++k;
    }
    const bool ok = clocks.size() > 100 && bad == 0 && fast == 0 && std::abs (steps - (int) clocks.size()) <= 2 && shapeMoves > 20 && freqMoves > 20 && peak > 0.05;
    std::printf ("kayak link: %s, buffer %d: %d clocks, %d UFG cycles, %d without a match, within %.1f ms; UFG speed within %.2f%% of the clock's; %d pattern steps; 3-Bit moved Shape %d times, 8-Bit moved Freq %d times\n",
                 ok ? "ok" : "FAILED", size, (int) clocks.size(), (int) starts.size(), bad, late, worst * 100.0, steps, shapeMoves, freqMoves);
    return ok ? 0 : 1;
}
