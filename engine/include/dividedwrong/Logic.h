// The logic of Divided Wrong: dividers, two buses and the shift register, one clock at a time. Plain C++17, no plugin code,
// whole numbers only: every platform gets exactly the same bits.
//
// Written from the module's published manual (behaviour only). What the manual leaves open is decided here:
//   - Clock 0 (a start or a restart): every counter is 0, so every division pulses, and the register shows the start
//     pattern as it is. From clock 1 on, every Bus 1 pulse moves it.
//   - A reset (button, count or 1-Bit) falls on a clock: that clock is count 0, as in the manual's Fig. 3.1.
//   - Reset By 1-Bit and Flip By 1-Bit act on the clock after the 1-Bit pulse (1-Bit is only known once the register moved).
//   - Direction: the loop point mirrors to the other end (bit L forward, bit 9 - L in reverse), so a locked pattern plays
//     backwards.
//   - Length 16: the 8 bits come back inverted, the pattern and then its opposite.
//   - Chance: at each Bus 1 pulse the data gets in with probability (100 - Chance) %. What gets in is XORed with the loop.
//   - Data "Mod": a sine that runs Ratio cycles per clock, high above 1 V of its 5 (a stand-in for the K-ACCUMULATOR's Mod).
//   - Several bits on: 3-Bit = bits 6, 7, 8 worth 1, 2, 4 of 7; 8-Bit = bits 1 to 8 worth 128 down to 1 of 255.

#pragma once

#include <cstdint>

namespace dw
{
    enum Bus { busOff, bus1, bus2 };
    enum ResetBy { resetOff = 0, resetEvery2 = 1, /* .. every 16 = 15 */ resetEvery16 = 15, resetBy1Bit = 16, kNumResetBy };
    enum FlipBy { flipOff = 0, flipBy2 = 1, /* .. /8 = 7 */ flipBy8 = 7, flipByBus2 = 8, flipBy1Bit = 9, kNumFlipBy };
    enum Data { dataNoise = 0, dataBy2 = 1, /* .. /8 = 7 */ dataBy8 = 7, dataMod = 8, kNumData };
    enum Write { writeOff, writeHigh, writeLow };
    inline constexpr int kNumLengths = 8;
    inline constexpr int kLengths[kNumLengths] = { 2, 3, 4, 5, 6, 7, 8, 16 };

    // One bit per signal.
    enum Signal { sigClock = 0, sigDiv2 = 1, /* .. /8 = 7 */ sigDiv8 = 7, sigBus1 = 8, sigBus2 = 9, sig1Bit = 10, kNumSignals };

    struct Rules
    {
        std::uint8_t sentTo[8] = {};                         // the clock, /2 .. /8: a Bus
        int resetBy = resetOff, length = 8, flipBy = flipOff, chance = 0, data = dataNoise;
        int modRatio = 162;                                  // hundredths of a cycle per clock
        bool reverse = false;
        std::uint8_t start = 0x01;                           // bit 0 = register bit 1
        std::uint32_t seed = 1;
    };

    // A number that depends only on the seed, the clock and which draw it is.
    inline std::uint32_t draw (std::uint32_t seed, std::uint64_t n, std::uint32_t which)
    {
        std::uint64_t z = (n + 1) * (std::uint64_t) 0x9E3779B97F4A7C15u + (std::uint64_t) (which + 1) * (std::uint64_t) 0xD1B54A32D192ED03u
                          + (std::uint64_t) seed * (std::uint64_t) 0x94D049BB133111EBu;
        z = (z ^ (z >> 30)) * (std::uint64_t) 0xBF58476D1CE4E5B9u;
        z = (z ^ (z >> 27)) * (std::uint64_t) 0x94D049BB133111EBu;
        return (std::uint32_t) ((z ^ (z >> 31)) >> 32);
    }

    // The Mod at clock n: sin (2 pi x) > 0.2 between 3.205% and 46.795% of its cycle. Counted in hundred-thousandths.
    inline bool modHigh (int ratioHundredths, std::uint64_t n)
    {
        const std::uint64_t place = ((n % 100u) * (std::uint64_t) (ratioHundredths > 0 ? ratioHundredths : 0) % 100u) * 1000u;
        return place > 3205u && place < 46795u;
    }

    struct Machine
    {
        std::uint8_t bits = 0x01;                            // bit 0 = register bit 1 .. bit 7 = register bit 8
        std::uint64_t n = 0;                                 // the next clock's number since the start
        int count = 0;                                       // the dividers' common count at the last clock
        bool flipped = false, was1Bit = false;

        void begin (std::uint8_t start) { bits = start; n = 0; count = 0; flipped = was1Bit = false; }

        bool bit (int i) const { return ((bits >> (i - 1)) & 1) != 0; }                       // 1 .. 8
        int threeBit() const { return (bit (6) ? 1 : 0) + (bit (7) ? 2 : 0) + (bit (8) ? 4 : 0); }                 // 0 .. 7
        int eightBit() const { int v = 0; for (int i = 1; i <= 8; ++i) v = 2 * v + (bit (i) ? 1 : 0); return v; }     // 0 .. 255
        bool goesReverse (const Rules& r) const { return r.reverse != flipped; }

        // The bit at the loop point (inverted for Length 16).
        bool loopBit (const Rules& r) const
        {
            const bool sixteen = r.length == 16;
            const int l = sixteen ? 8 : (r.length < 2 ? 2 : (r.length > 8 ? 8 : r.length));
            return bit (goesReverse (r) ? 9 - l : l) != sixteen;
        }

        void shift (const Rules& r, bool in)
        {
            bits = goesReverse (r) ? (std::uint8_t) ((bits >> 1) | (in ? 0x80 : 0))
                                   : (std::uint8_t) ((bits << 1) | (in ? 0x01 : 0));
        }

        // One clock. Returns the signals that pulse. `wrote` tells whether a write (or the held switch) was used up.
        unsigned clock (const Rules& r, bool resetNow, Write write, bool& wrote)
        {
            wrote = false;
            if (n == 0) count = 0;
            else
            {
                ++count;
                if (resetNow || (r.resetBy == resetBy1Bit && was1Bit) || (r.resetBy >= resetEvery2 && r.resetBy <= resetEvery16 && count > r.resetBy))
                    count = 0;
            }
            unsigned out = 1u << sigClock;
            for (int d = 2; d <= 8; ++d) if (count % d == 0) out |= 1u << (d - 1);
            for (int i = 0; i < 8; ++i)
                if (((out >> i) & 1u) != 0 && r.sentTo[i] != busOff) out |= 1u << (r.sentTo[i] == bus1 ? sigBus1 : sigBus2);

            if (n > 0)
            {
                const bool flip = r.flipBy == flipBy1Bit ? was1Bit
                                : r.flipBy == flipByBus2 ? ((out >> sigBus2) & 1u) != 0
                                : r.flipBy >= flipBy2 && r.flipBy <= flipBy8 && ((out >> r.flipBy) & 1u) != 0;
                if (flip) flipped = ! flipped;
                if (((out >> sigBus1) & 1u) != 0)
                {
                    bool in = loopBit (r);
                    const bool data = r.data == dataMod ? modHigh (r.modRatio, n)
                                    : r.data >= dataBy2 && r.data <= dataBy8 ? ((out >> r.data) & 1u) != 0
                                    : (draw (r.seed, n, 0) >> 31) != 0;
                    const bool letIn = (int) (((std::uint64_t) draw (r.seed, n, 1) * 100u) >> 32) >= r.chance;
                    if (data && letIn) in = ! in;
                    if (write != writeOff) { in = write == writeHigh; wrote = true; }
                    shift (r, in);
                }
            }
            was1Bit = ((out >> sigBus1) & 1u) != 0 && bit (1);
            if (was1Bit) out |= 1u << sig1Bit;
            ++n;
            return out;
        }
    };
}
