// A second copy of the module's logic, written separately from Logic.h (lists of true / false instead of packed bits, one
// counter per divider, the loop point looked up by walking the way the data came). The engine test runs both side by side.
#pragma once

#include <cstdint>
#include <deque>
#include <vector>

namespace reference
{
    struct Setup
    {
        std::vector<int> busOf;               // 8 entries: the clock, /2 .. /8: 0 off, 1, 2
        int resetEvery = 0;                   // clocks; 0 = no; -1 = by 1-Bit
        int length = 8;                       // 2..8, 16
        bool reverse = false;
        int flip = 0;                         // 0 no; 2..8 a division; -2 Bus 2; -1 1-Bit
        int chance = 0;
        int data = 0;                         // 0 noise; 2..8 a division; -1 the Mod
        double ratio = 1.62;
    };
    struct Pulses { std::vector<bool> div; bool b1 = false, b2 = false, oneBit = false; };

    struct Module
    {
        std::deque<bool> cells;               // cells[0] = bit 1
        std::vector<int> since;               // clocks since each divider last pulsed (index = division)
        int sinceReset = 0;
        bool turned = false, lastOneBit = false, first = true;

        explicit Module (unsigned start) : since (9, 0) { for (int i = 0; i < 8; ++i) cells.push_back (((start >> i) & 1u) != 0); }

        Pulses clock (const Setup& s, bool noiseHigh, bool lucky, long clockNumber, bool resetButton, int write)
        {
            Pulses p;
            p.div.assign (9, false);
            bool reset = first;
            if (! first)
            {
                ++sinceReset;
                for (int d = 2; d <= 8; ++d) ++since[(size_t) d];
                reset = resetButton || (s.resetEvery > 0 && sinceReset >= s.resetEvery) || (s.resetEvery == -1 && lastOneBit);
            }
            if (reset) sinceReset = 0;
            p.div[1] = true;
            for (int d = 2; d <= 8; ++d)
                if (reset || since[(size_t) d] >= d) { p.div[(size_t) d] = true; since[(size_t) d] = 0; }
            for (int i = 0; i < 8; ++i)
            {
                if (s.busOf[(size_t) i] == 1 && p.div[(size_t) i + 1]) p.b1 = true;
                if (s.busOf[(size_t) i] == 2 && p.div[(size_t) i + 1]) p.b2 = true;
            }
            if (! first)
            {
                if ((s.flip >= 2 && p.div[(size_t) s.flip]) || (s.flip == -2 && p.b2) || (s.flip == -1 && lastOneBit)) turned = ! turned;
                if (p.b1)
                {
                    const bool back = s.reverse ? ! turned : turned;
                    // The bit that would come round: `steps` places from where data goes in, counted along the way it travels.
                    const int steps = s.length == 16 ? 8 : s.length;
                    bool round = back ? cells[(size_t) (8 - steps)] : cells[(size_t) (steps - 1)];
                    if (s.length == 16) round = ! round;
                    double whole = 0.0;
                    const double turn = std::modf ((double) clockNumber * s.ratio + 1.0e-7, &whole);
                    const bool data = s.data == 0 ? noiseHigh : s.data == -1 ? std::sin (6.283185307179586 * turn) > 0.2 : (bool) p.div[(size_t) s.data];
                    bool in = (data && lucky) != round;
                    if (write == 1) in = true;
                    if (write == 2) in = false;
                    if (back) { cells.pop_front(); cells.push_back (in); }
                    else      { cells.pop_back(); cells.push_front (in); }
                }
            }
            p.oneBit = p.b1 && cells[0];
            lastOneBit = p.oneBit;
            first = false;
            return p;
        }
        double volts3() const { return (cells[5] ? 1.0 : 0.0) + (cells[6] ? 2.0 : 0.0) + (cells[7] ? 4.0 : 0.0); }
        double volts8() const { double v = 0.0, w = 128.0; for (bool c : cells) { v += c ? w : 0.0; w *= 0.5; } return v; }
    };
}
