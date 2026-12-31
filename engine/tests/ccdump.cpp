// Writes the engine's real MIDI stream as text, for the mapper test and the Kayak Ummulator link test:
//   "<sample> <channel> cc <number> <value>", "<sample> <channel> note <number> <velocity>", "<sample> 0 clock <signals> <bits>"
// Usage: dw_ccdump <seconds> <preset number> <feedback: 0 off, 1 3-Bit, 2 8-Bit> <step>
#include "dividedwrong/Engine.h"
#include "dividedwrong/Presets.h"
#include <cstdio>
#include <cstdlib>

struct Printer final : dw::Sink
{
    long long base = 0;
    void cc (int o, int c, int n, int v) override { std::printf ("%lld %d cc %d %d\n", base + o, c, n, v); }
    void note (int o, int c, int n, int v) override { std::printf ("%lld %d note %d %d\n", base + o, c, n, v); }
    void pass (int) override {}
};

int main (int argc, char** argv)
{
    const double seconds = argc > 1 ? std::atof (argv[1]) : 60.0;
    dw::Settings s = dw::presets::make (argc > 2 ? std::atoi (argv[2]) : dw::presets::kayakLink);
    if (argc > 3) s.feedbackFrom = std::atoi (argv[3]);
    if (argc > 4) s.step = std::atoi (argv[4]);
    s.ccOn[0] = s.ccOn[1] = s.gateCc = true;
    dw::Engine e; Printer out; dw::Block b;
    b.playing = b.havePosition = true; b.sampleRate = 48000.0; b.bpm = 120.0; b.numSamples = 256;
    e.prepare (48000.0);
    for (long long at = 0; at < (long long) (seconds * 48000.0); at += b.numSamples)
    {
        const unsigned was = e.clocksPlayed();
        out.base = at; e.process (s, b, nullptr, 0, out);
        for (unsigned k = was; k < e.clocksPlayed(); ++k) std::printf ("%lld 0 clock %u %u\n", at, e.clockAt (k) & 0x7FFu, (e.clockAt (k) >> 16) & 0xFFu);
        b.ppq += b.numSamples * 120.0 / 60.0 / 48000.0;
    }
    for (int v = 0; v < 2; ++v) std::printf ("0 0 final %d %d\n", v, dw::toFourteenBit (2.0 * (v == 0 ? e.machine().threeBit() / 7.0 : e.machine().eightBit() / 255.0) - 1.0));
    return 0;
}
