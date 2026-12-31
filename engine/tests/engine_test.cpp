// The engine's self-test. No framework: every CHECK counts, any failure makes the program return 1.

#include "dividedwrong/Engine.h"
#include "dividedwrong/Presets.h"
#include "dividedwrong/Scales.h"
#include <cmath>
#include "reference.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <functional>
#include <map>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace dw;

static long checks = 0; static int failures = 0;
#define CHECK(cond, ...)                                                   \
    do {                                                                   \
        ++checks;                                                          \
        if (! (cond)) {                                                    \
            if (++failures <= 40) {                                        \
                std::printf ("FAIL line %d: %s   ", __LINE__, #cond);      \
                std::printf (__VA_ARGS__);                                 \
                std::printf ("\n");                                        \
            }                                                              \
        }                                                                  \
    } while (0)

struct Ev { long long at; char kind; int ch, num, val; bool operator== (const Ev& o) const { return at == o.at && kind == o.kind && ch == o.ch && num == o.num && val == o.val; } };   // kind: n, c, p

struct Recorder final : Sink
{
    std::vector<Ev> all; long long base = 0; int lastOffset = 0, blockSize = 0, badOffsets = 0;
    void add (int o, char k, int c, int n, int v) { if (o < 0 || o >= std::max (1, blockSize)) ++badOffsets; all.push_back ({ base + o, k, c, n, v }); }
    void cc (int o, int c, int n, int v) override { add (o, 'c', c, n, v); }
    void note (int o, int c, int n, int v) override { add (o, 'n', c, n, v); }
    void pass (int i) override { all.push_back ({ base, 'p', 0, i, 0 }); }
};

// A host that plays: position, tempo, cycle, any block size.
struct Host
{
    Engine e; Recorder r; Settings s; Block b; long long sample = 0;
    explicit Host (double sr = 48000.0) { b.sampleRate = sr; b.havePosition = true; e.prepare (sr); }
    void block (int n, const std::vector<InputEvent>& in = {})
    {
        b.numSamples = n; r.base = sample; r.blockSize = n;
        e.process (s, b, in.data(), (int) in.size(), r);
        sample += n;
        if (b.playing)
        {
            b.ppq += n * b.bpm / 60.0 / b.sampleRate;
            if (b.looping && b.ppq >= b.loopEnd) b.ppq -= b.loopEnd - b.loopStart;
        }
    }
    void play (double quarters, const std::function<int()>& size) { b.playing = true; const double end = quarters * 60.0 / b.bpm * b.sampleRate; const long long from = sample; while ((double) (sample - from) < end) block (size()); }
    void stop() { b.playing = false; block (64); }
    std::vector<Ev> notes (int channel = 0) const { std::vector<Ev> v; for (auto& x : r.all) if (x.kind == 'n' && (channel == 0 || x.ch == channel)) v.push_back (x); return v; }
    std::vector<Ev> ons (int channel = 0) const { std::vector<Ev> v; for (auto& x : notes (channel)) if (x.val > 0) v.push_back (x); return v; }
};
static std::function<int()> fixed (int n) { return [n] { return n; }; }
static int left (const std::vector<Ev>& all)
{
    std::map<std::pair<int, int>, int> on;
    for (auto& x : all) if (x.kind == 'n') on[{ x.ch, x.num }] = x.val > 0 ? 1 : 0;
    int n = 0; for (auto& k : on) n += k.second; return n;
}

static Settings randomSettings (std::mt19937& g)
{
    Settings s;
    auto pick = [&] (int n) { return (int) (g() % (unsigned) n); };
    s.step = pick (4) == 0 ? pick (kNumSteps) : step4 + pick (6);
    s.width = 5 + pick (91); s.restart = pick (kNumRestarts);
    for (auto& x : s.rules.sentTo) x = (std::uint8_t) pick (3);
    s.rules.resetBy = pick (3) ? 0 : pick (kNumResetBy); s.rules.length = kLengths[pick (kNumLengths)]; s.rules.flipBy = pick (2) ? 0 : pick (kNumFlipBy);
    s.rules.chance = pick (3) ? pick (101) : 100 * pick (2); s.rules.data = pick (kNumData); s.rules.modRatio = 1 + pick (1600); s.rules.reverse = pick (2) != 0;
    s.rules.start = (std::uint8_t) pick (256); s.rules.seed = 1u + (unsigned) pick (999);
    s.feedbackFrom = pick (kNumFeedbacks); s.feedbackAmount = pick (201) - 100; s.feedbackTiming = pick (2);
    for (int i = 0; i < kNumGateNotes; ++i) { s.noteOn[i] = pick (2) != 0; s.note[i] = pick (128); }
    s.velocity = 1 + pick (127); s.channel = 1 + pick (16);
    for (auto& v : s.voice) { v.on = pick (4) != 0; v.playsOn = pick (kNumPlaysOn); v.lasts = pick (2); v.lowest = pick (7); v.range = 1 + pick (4); v.velocity = 1 + pick (127); v.channel = 1 + pick (16); }
    s.scale = pick (scales::kNumScales); s.key = pick (12);
    s.ccOn[0] = pick (2) != 0; s.ccOn[1] = pick (2) != 0; s.gateCc = pick (2) != 0; s.ccChannel = 1 + pick (16);
    return s;
}

// ------------------------------------------------------------------------------------------------ the logic

static void testManual()
{
    // Fig. 3.1: the divisions over 24 clocks, a reset at the 13th.
    Rules r; Machine m; m.begin (1); bool w;
    std::vector<unsigned> got; for (int i = 0; i < 24; ++i) got.push_back (m.clock (r, i == 13, writeOff, w));
    for (int d = 2; d <= 8; ++d) for (int i = 0; i < 24; ++i) { const int c = i < 13 ? i : i - 13; CHECK ((((got[(size_t) i] >> (d - 1)) & 1u) != 0) == (c % d == 0), "Fig 3.1: /%d at clock %d", d, i); }

    // Fig. 4.1: the five bus examples, as drawn, played as notes by the whole engine.
    const std::map<std::vector<int>, std::vector<int>> rows {
        { { 2, 3 }, { 0, 2, 3, 4, 6, 8, 9, 10, 12, 14, 15, 16, 18, 20, 21, 22 } }, { { 4, 5 }, { 0, 4, 5, 8, 10, 12, 15, 16, 20 } },
        { { 2, 7 }, { 0, 2, 4, 6, 7, 8, 10, 12, 14, 16, 18, 20, 21, 22 } }, { { 3, 4, 5 }, { 0, 3, 4, 5, 6, 8, 9, 10, 12, 15, 16, 18, 20, 21 } },
        { { 6, 7, 8 }, { 0, 6, 7, 8, 12, 14, 16, 18, 21 } } };
    for (auto& row : rows) for (int bus = 1; bus <= 2; ++bus)
    {
        Host h; for (auto& x : h.s.rules.sentTo) x = busOff;
        for (int d : row.first) h.s.rules.sentTo[d - 1] = (std::uint8_t) bus;
        for (auto& v : h.s.voice) v.on = false;
        h.s.noteOn[bus == 1 ? 7 : 8] = true; h.s.note[bus == 1 ? 7 : 8] = 60;
        h.play (5.99, fixed (256));
        std::vector<int> at; for (auto& x : h.ons()) at.push_back ((int) std::lround ((double) x.at / 6000.0));
        CHECK (at == row.second, "Fig 4.1, bus %d: %d pulses, drawn %d", bus, (int) at.size(), (int) row.second.size());
        const auto n = h.notes(); for (size_t i = 1; i < n.size(); i += 2) CHECK (n[i].val == 0 && std::abs (n[i].at - n[i - 1].at - 3000) <= 1, "a pulse is half a clock long at Width 50");
    }

    // Fig. 6.1: one bit moving along. 3-Bit nothing until bit 6 and then up; 8-Bit from the top down.
    int three[9] = {}, eight[9] = {};
    for (int i = 1; i <= 8; ++i) { Machine x; x.bits = (std::uint8_t) (1 << (i - 1)); three[i] = x.threeBit(); eight[i] = x.eightBit(); }
    for (int i = 1; i <= 5; ++i) CHECK (three[i] == 0, "3-Bit ignores bit %d", i);
    CHECK (three[6] == 1 && three[7] == 2 && three[8] == 4, "3-Bit doubles from bit 6 to 8");
    for (int i = 1; i < 8; ++i) CHECK (eight[i] == 2 * eight[i + 1], "8-Bit halves from bit %d", i);
    std::set<int> a, c; for (int v = 0; v < 256; ++v) { Machine x; x.bits = (std::uint8_t) v; a.insert (x.threeBit()); c.insert (x.eightBit()); }
    CHECK (a.size() == 8 && c.size() == 256 && *a.rbegin() == 7 && *c.rbegin() == 255, "every pattern of bits has its own level");

    // The manual's own example: Length 8, looping, one bit written high: the lamp walks and comes back after 8.
    Rules one; one.sentTo[0] = bus1; one.chance = 100; Machine k; k.begin (0);
    k.clock (one, false, writeOff, w); k.clock (one, false, writeHigh, w); CHECK (w && k.bits == 1, "the write switch puts a 1 into bit 1");
    for (int i = 1; i <= 16; ++i) { k.clock (one, false, writeOff, w); CHECK (k.bits == 1 << (i % 8), "it walks (%d)", i); }
    k.clock (one, false, writeLow, w); for (int i = 0; i < 8; ++i) k.clock (one, false, writeLow, w); CHECK (k.bits == 0, "and Low empties the register");

    // "Data that has passed the loop point is lost": Length 6 with only bits 7 and 8 high.
    Rules six = one; six.length = 6; Machine l; l.begin (0xC0); for (int i = 0; i < 4; ++i) l.clock (six, false, writeOff, w); CHECK (l.bits == 0, "bits past the loop point are lost");
    std::printf ("manual: figs 3.1, 4.1 and 6.1 and its two worked examples agree\n");
}

static void testLoops()
{
    bool w; long n = 0;
    for (int v = 0; v < 256; ++v) for (int L : kLengths) for (int rev = 0; rev < 2; ++rev)
    {
        Rules r; r.sentTo[0] = bus1; r.chance = 100; r.length = L; r.reverse = rev != 0;
        Machine m; m.begin ((std::uint8_t) v); for (int i = 0; i < 20; ++i) m.clock (r, false, writeOff, w);
        std::vector<int> seen { m.bits }; for (int i = 0; i < 40; ++i) { m.clock (r, false, writeOff, w); seen.push_back (m.bits); }
        bool loops = true, back = true; for (size_t i = 0; i + (size_t) L < seen.size(); ++i) loops = loops && seen[i] == seen[i + (size_t) L];
        r.reverse = ! r.reverse; for (int i = 39; i >= 0; --i) { m.clock (r, false, writeOff, w); back = back && m.bits == seen[(size_t) i]; }
        CHECK (loops, "pattern %d, length %d repeats", v, L); CHECK (back, "pattern %d, length %d plays backwards", v, L); ++n;
    }
    std::printf ("loops: %ld locked patterns repeat at their Length and play exactly backwards\n", n);
}

static void testAgainstReference()
{
    std::mt19937 g (5); long clocks = 0; int wrong = 0;
    for (int round = 0; round < 3000; ++round)
    {
        const Settings s = randomSettings (g); Rules r = s.rules;
        reference::Setup u; for (auto x : r.sentTo) u.busOf.push_back (x);
        auto same = [&]
        {
            u.resetEvery = r.resetBy == 0 ? 0 : (r.resetBy == resetBy1Bit ? -1 : r.resetBy + 1); u.length = r.length; u.reverse = r.reverse;
            u.flip = r.flipBy == 0 ? 0 : (r.flipBy == flipByBus2 ? -2 : (r.flipBy == flipBy1Bit ? -1 : r.flipBy + 1));
            u.chance = r.chance; u.data = r.data == dataNoise ? 0 : (r.data == dataMod ? -1 : r.data + 1); u.ratio = r.modRatio / 100.0;
        };
        same();
        Machine m; m.begin (r.start); reference::Module k (r.start);
        for (long n = 0; n < 300; ++n, ++clocks)
        {
            if (g() % 90 == 0) { r.length = kLengths[g() % 8]; r.reverse = (g() & 1) != 0; r.chance = (int) (g() % 101); same(); }
            const bool button = g() % 40 == 0; const int write = g() % 25 == 0 ? 1 + (int) (g() % 2) : 0; bool w;
            const bool noise = (draw (r.seed, (std::uint64_t) n, 0) >> 31) != 0, lucky = (int) ((double) draw (r.seed, (std::uint64_t) n, 1) / 4294967296.0 * 100.0) >= r.chance;
            const unsigned got = m.clock (r, button, (Write) write, w);
            const auto want = k.clock (u, noise, lucky, n, button, write);
            unsigned p = 0; for (int d = 1; d <= 8; ++d) p |= want.div[(size_t) d] ? 1u << (d - 1) : 0u;
            p |= (want.b1 ? 1u << sigBus1 : 0u) | (want.b2 ? 1u << sigBus2 : 0u) | (want.oneBit ? 1u << sig1Bit : 0u);
            const bool ok = got == p && m.threeBit() == (int) k.volts3() && m.eightBit() == (int) k.volts8();
            if (! ok && ++wrong < 5) std::printf ("   round %d clock %ld: %x, want %x\n", round, n, got, p);
        }
    }
    CHECK (wrong == 0, "%d clocks differ", wrong); checks += clocks;
    std::printf ("second copy: %ld clocks with random settings, both copies of the logic agree\n", clocks);
}

static void testChance()
{
    for (int chance : { 0, 10, 50, 90, 100 })
    {
        Rules r; r.sentTo[0] = bus1; r.chance = chance; r.length = 8; Machine m; m.begin (0x35); bool w; int changed = 0; const int n = 40000;
        m.clock (r, false, writeOff, w);
        for (int i = 0; i < n; ++i) { const bool loop = m.loopBit (r); m.clock (r, false, writeOff, w); changed += m.bit (1) != loop ? 1 : 0; }
        const double want = 0.5 * (100 - chance) / 100.0, got = (double) changed / n;
        CHECK (chance == 100 ? changed == 0 : std::fabs (got - want) < 0.012, "Chance %d: %.3f of the bits are changed by noise, expected %.3f", chance, got, want);
    }
    std::set<int> seen; for (unsigned seed = 1; seed <= 20; ++seed) { Rules r; r.sentTo[0] = bus1; r.seed = seed; Machine m; m.begin (1); bool w; unsigned h = 0; for (int i = 0; i < 60; ++i) { m.clock (r, false, writeOff, w); h = h * 31u + m.bits; } seen.insert ((int) (h >> 1)); }
    CHECK (seen.size() == 20, "every seed is its own pattern");
}

// ------------------------------------------------------------------------------------------------ time

static void testClock()
{
    for (int step = 0; step < kNumSteps; ++step) for (double at : { 0.0, 3.0, 5.3 })
    {
        Host h; h.s.step = step; h.b.ppq = at; for (auto& x : h.s.rules.sentTo) x = busOff; h.s.rules.sentTo[0] = bus1; for (auto& v : h.s.voice) v.on = false; h.s.noteOn[7] = true;
        h.play (40.0, fixed (333));
        const double len = (double) stepTicks (step, 19200) / 4800.0; double next = std::ceil (at / len - 1.0e-9) * len; int wrong = 0, n = 0;
        for (auto& x : h.ons()) { const double q = at + (double) x.at / 24000.0; wrong += std::fabs (q - next) > 1.5 / 24000.0 ? 1 : 0; next += len; ++n; }
        CHECK (wrong == 0 && n >= (int) (40.0 / len) - 1, "Step %d from %.1f: %d clocks, %d off the grid", step, at, n, wrong);
    }
    // Feedback: every clock lasts as the value says.
    for (int from : { feedback3Bit, feedback8Bit }) for (int amount : { -100, -37, 25, 50, 100 }) for (int timing = 0; timing < 2; ++timing)
    {
        Host h; h.s.step = step8; for (auto& x : h.s.rules.sentTo) x = busOff; h.s.rules.sentTo[0] = bus1; h.s.feedbackFrom = from; h.s.feedbackAmount = amount; h.s.feedbackTiming = timing;
        for (auto& v : h.s.voice) v.on = false;
        h.s.noteOn[7] = true;
        Rules r = h.s.rules; Machine m; m.begin (r.start); bool w;
        h.play (200.0, fixed (512)); double tick = 0.0; int wrong = 0, offGrid = 0; std::set<int> lengths;
        for (auto& x : h.ons())
        {
            wrong += std::fabs ((double) x.at - tick * 5.0) > 1.01 ? 1 : 0;
            if (timing == feedbackInTime) offGrid += std::fmod (tick, 600.0) > 1.0e-6 ? 1 : 0;
            m.clock (r, false, writeOff, w);
            const double v = from == feedback3Bit ? m.threeBit() / 7.0 : m.eightBit() / 255.0; double oct = amount / 100.0 * 2.0 * (2.0 * v - 1.0);
            if (timing == feedbackInTime) oct = std::floor (oct + 0.5 + 1.0e-9);
            const double len = (double) std::llround (2400.0 * std::pow (2.0, -oct)); tick += len; lengths.insert ((int) len);
        }
        CHECK (wrong == 0 && offGrid == 0, "feedback %d, %d%%, timing %d: %d clocks misplaced, %d off the quarter grid", from, amount, timing, wrong, offGrid);
        CHECK ((lengths.size() >= 2 || std::abs (amount) < 50) && *lengths.begin() >= 600 && *lengths.rbegin() <= 9600, "between four times faster and slower (%d..%d)", *lengths.begin(), *lengths.rbegin());
    }
    {   // switched off, the clock is back on the grid
        Host h; h.s.feedbackFrom = feedback8Bit; for (auto& x : h.s.rules.sentTo) x = bus1; h.play (17.0, fixed (256)); h.s.feedbackFrom = feedbackOff; h.block (256); h.r.all.clear(); const long long from = h.sample; h.play (8.0, fixed (256));
        int off = 0, n = 0; for (auto& x : h.ons (2)) if (x.at > from + 6000) { ++n; const double r = std::fmod ((double) x.at, 6000.0); off += r > 1.5 && r < 5998.5 ? 1 : 0; } CHECK (n > 20 && off == 0, "after feedback the clock is on the grid again (%d of %d off)", off, n);
    }
    {   // a shorter Step while waiting for a long one: the next line of the new grid, not a stray clock
        Host h; h.s.step = step4Bars; for (auto& x : h.s.rules.sentTo) x = bus1; h.play (5.3, fixed (200)); h.s.step = step16; h.r.all.clear(); h.play (4.0, fixed (200)); int off = 0; for (auto& x : h.ons (2)) { const double r = std::fmod ((double) x.at, 6000.0); off += r > 1.5 && r < 5998.5 ? 1 : 0; } CHECK (off == 0 && h.ons (2).size() >= 15, "a new Step starts on its own grid (%d off)", off);
    }
    std::printf ("clock: 12 steps on Logic's grid; feedback lengths as the formula says; In Time stays on quarters of the step\n");
}

static std::uint64_t hashOf (std::uint64_t h, std::uint64_t v) { h ^= v; h *= 1099511628211ull; return h; }

static void testSameEveryTime()
{
    std::mt19937 g (99); int compared = 0, differ = 0; long events = 0;
    for (int round = 0; round < 260; ++round)
    {
        const Settings s = randomSettings (g); const double sr = round % 3 == 0 ? 44100.0 : (round % 3 == 1 ? 48000.0 : 96000.0), bpm = 60.0 + (double) (g() % 1200) / 10.0, start = (double) (g() % 160) / 4.0;
        std::vector<Ev> first;
        for (int size : { 512, 64, 37, 1024, 0 })
        {
            Host h (sr); h.s = s; h.b.bpm = bpm; h.b.ppq = start; std::mt19937 sizes (3); auto rnd = [&] { return 1 + (int) (sizes() % 900); };
            // exactly the same stretch of time at every block size
            h.b.playing = true; const long long total = 400000; while (h.sample < total) h.block ((int) std::min ((long long) (size > 0 ? size : rnd()), total - h.sample));
            CHECK (h.r.badOffsets == 0, "every event is inside its block");
            auto v = h.notes(); if (size == 512) { first = v; events += (long) v.size(); continue; }
            bool same = v.size() == first.size(); for (size_t i = 0; same && i < v.size(); ++i) same = std::llabs (v[i].at - first[i].at) <= 1 && v[i].ch == first[i].ch && v[i].num == first[i].num && v[i].val == first[i].val;
            ++compared; differ += same ? 0 : 1;
        }
    }
    CHECK (differ == 0, "the same start plays the same notes at any block size: %d of %d differ", differ, compared); checks += compared;

    // Restart every N bars: from any place the same as when played through from bar 1.
    int places = 0, wrong = 0;
    for (int round = 0; round < 200; ++round)
    {
        Settings s = randomSettings (g); s.restart = restart1 + (int) (g() % 4); for (auto& v : s.voice) v.lasts = lastsPulse;
        Host a; a.s = s; a.play (72.0, fixed (512));
        const double from = 4.0 + (double) (g() % 480) / 8.0 + (g() % 2 ? 0.0 : 0.013); Host b; b.s = s; b.b.ppq = from; b.play (72.0 - from, fixed (256));
        std::vector<std::array<long long, 3>> x, y; const double q = 24000.0;
        for (auto& e : a.ons()) if ((double) e.at > from * q + 60.0 && (double) e.at < 70.0 * q) x.push_back ({ e.at, e.ch, e.num });
        for (auto& e : b.ons()) { const double at = (double) e.at + from * q; if (at > from * q + 60.0 && at < 70.0 * q) y.push_back ({ (long long) std::llround (at), e.ch, e.num }); }
        // (two voices can meet on one note: only what is struck where is compared)
        bool same = x.size() == y.size(); for (size_t i = 0; same && i < x.size(); ++i) same = std::llabs (x[i][0] - y[i][0]) <= 2 && x[i][1] == y[i][1] && x[i][2] == y[i][2];
        ++places; wrong += same ? 0 : 1;
    }
    CHECK (wrong == 0, "Restart every N bars: %d of %d random starts differ from playing through", wrong, places);

    // The same numbers on every kind of computer: a fingerprint of a long run, feedback included.
    std::uint64_t h = 1469598103934665603ull; std::mt19937 f (2026);
    for (int round = 0; round < 60; ++round)
    {
        Host x; x.s = randomSettings (f); x.s.feedbackFrom = 1 + round % 2; x.s.feedbackTiming = round % 3 == 0 ? 1 : 0; x.play (64.0, fixed (512));
        for (unsigned k = 0; k < std::min (x.e.clocksPlayed(), 32u); ++k) h = hashOf (h, x.e.clockAt (k));
        h = hashOf (h, x.e.clocksPlayed()); h = hashOf (h, (std::uint64_t) x.e.lastClockTick());
    }
    constexpr std::uint64_t kFingerprint = 2805897249210380699ull;
    CHECK (h == kFingerprint, "fingerprint %llu", (unsigned long long) h);
    std::printf ("same every time: %d runs at five block sizes, %d starts in between, %ld notes; fingerprint %llu\n", compared, places, events, (unsigned long long) h);
}

static void testCycle()
{
    // At Play: a cycle of whole steps goes on as if the song were straight. With feedback too, when the host cuts its blocks at
    // the cycle's end and when it does not.
    for (int feedback = 0; feedback < 3; ++feedback) for (int cut = 0; cut < 2; ++cut)
    {
        Host a, b; for (auto* h : { &a, &b }) { h->s.feedbackFrom = feedback; h->s.rules.chance = 40; h->s.rules.sentTo[0] = bus1; h->s.voice[0].on = false; }
        a.play (32.0, fixed (480)); b.b.looping = true; b.b.loopStart = 0.0; b.b.loopEnd = 4.0;
        if (cut) b.play (32.0, fixed (480)); else b.play (32.0, fixed (512));
        std::vector<Ev> x = a.ons(), y = b.ons(); const size_t n = std::min (x.size(), y.size()); int wrong = 0;
        for (size_t i = 0; i < n; ++i) wrong += std::llabs (x[i].at - y[i].at) > 12 || x[i].num != y[i].num ? 1 : 0;
        CHECK (n > 60 && std::llabs ((long long) x.size() - (long long) y.size()) <= 2 && wrong == 0, "feedback %d, cut %d: the pattern goes on through the cycle (%d of %d differ)", feedback, cut, wrong, (int) n);
    }
    // Restart every bar: each pass is the same.
    Host c; c.s.restart = restart1; c.b.looping = true; c.b.loopStart = 8.0; c.b.loopEnd = 12.0; c.b.ppq = 8.0; c.play (16.0, fixed (480));
    const auto v = c.ons (2); const size_t per = v.size() / 4; bool same = per > 5 && v.size() == 4 * per; for (size_t i = per; same && i < v.size(); ++i) same = v[i].num == v[i - per].num && std::llabs (v[i].at - v[i - per].at - 96000) <= 2; CHECK (same, "with Restart 1 bar each pass of the cycle is the same");
    c.stop(); CHECK (left (c.r.all) == 0, "and Stop ends everything");
    std::printf ("cycle: At Play goes on through it, Restart repeats in it\n");
}

// ------------------------------------------------------------------------------------------------ notes, buttons, CC

static void testNotes()
{
    // pitches: ends, scale membership, range, order
    long n = 0;
    for (int sc = 0; sc < scales::kNumScales; ++sc) for (int key = 0; key < 12; ++key) for (int low = 0; low <= 6; ++low) for (int range = 1; range <= 4; ++range) for (int which = 0; which < 2; ++which)
    {
        VoiceSettings v; v.lowest = low; v.range = range; const int most = which == 0 ? 7 : 255; int before = -1; bool ok = true;
        for (int x = 0; x <= most; x += which == 0 ? 1 : 5)
        {
            const int p = voicePitch (x, most, v, sc, key), root = 24 + 12 * low + key; bool in = false; const auto& k = scales::kScales[sc];
            for (int i = 0; i < k.count; ++i) in = in || (p - key + 120) % 12 == k.notes[(size_t) i];
            ok = ok && in && p >= 0 && p <= 127 && (x > 0 || p == root) && (x < most || p == root + 12 * range || root + 12 * range > 127) && (p >= before || root + 12 * range > 127); before = p; ++n;
        }
        CHECK (ok, "scale %d key %d octave %d range %d", sc, key, low, range);
    }
    {   // each gate note plays its own signal, 1-Bit included, and a switched-off one ends at once
        for (int i = 0; i < kNumGateNotes; ++i)
        {
            Host h; for (auto& v : h.s.voice) v.on = false; h.s.noteOn[i] = true; h.s.note[i] = 50 + i; h.s.velocity = 77; h.s.channel = 5; h.s.rules.sentTo[0] = i == 8 ? bus2 : bus1; h.play (16.0, fixed (300));
            int want = 0; Machine m; m.begin (1); bool w; for (int c = 0; c < 64; ++c) want += (m.clock (h.s.rules, false, writeOff, w) >> (i + 1)) & 1u;
            const auto o = h.ons(); bool right = std::abs ((int) o.size() - want) <= 1; for (auto& x : o) right = right && x.num == 50 + i && x.val == 77 && x.ch == 5; CHECK (right, "gate note %d: %d notes, expected %d", i, (int) o.size(), want);
        }
        Host h; h.s.step = stepBar; h.s.width = 95; h.s.rules.sentTo[0] = bus1; h.s.voice[1].on = false; h.s.voice[0].on = false; h.s.noteOn[7] = true; h.play (1.0, fixed (256)); CHECK (left (h.r.all) == 1, "a long pulse is on");
        h.s.note[7] = 90; h.s.velocity = 5; h.s.channel = 9; h.s.width = 5; h.r.all.clear(); h.block (256); CHECK (h.r.all.empty(), "changing its note, channel, velocity or Width sends nothing"); h.s.noteOn[7] = false; h.block (256);
        CHECK (h.r.all.size() == 1 && h.r.all[0].val == 0 && h.r.all[0].num == 51 && h.r.all[0].ch == 1, "switching it off ends it at once, on the note and channel it began with");
    }
    {   // the melodies: To Next leaves no gap, Pulse lasts the pulse, When It Changes never repeats a note
        Host h; h.s.voice[1].lasts = lastsToNext; h.s.voice[0].on = false; h.play (32.0, fixed (300)); const auto v = h.notes (2); bool tight = v.size() > 100; for (size_t i = 1; i + 1 < v.size(); i += 2) tight = tight && v[i].val == 0 && v[i + 1].val > 0 && v[i].at == v[i + 1].at && v[i].num == v[i - 1].num; CHECK (tight, "To Next: each note ends exactly where the next begins");
        Host c; c.s.voice[1].playsOn = playsOnChange; c.s.voice[0].on = false; c.play (64.0, fixed (300)); const auto o = c.ons (2); bool moves = o.size() > 60; for (size_t i = 1; i < o.size(); ++i) moves = moves && o[i].num != o[i - 1].num; CHECK (moves, "When It Changes: always a new note (%d)", (int) o.size());
        for (int p : { playsOnBus1, playsOnBus2, playsOn1Bit }) { Host x; x.s.voice[1].playsOn = p; x.s.voice[0].on = false; const int i = p == playsOnBus1 ? 7 : (p == playsOnBus2 ? 8 : 9); x.s.noteOn[i] = true; x.s.note[i] = 1; x.s.channel = 8; x.play (32.0, fixed (300)); const auto a = x.ons (2), b = x.ons (8); bool same = a.size() == b.size() && a.size() > 10; for (size_t k = 0; same && k < a.size(); ++k) same = a[k].at == b[k].at; CHECK (same, "Plays On %d strikes with that signal", p); }
    }
    {   // two of ours on one note, and one of yours: counted
        Host h; h.s.noteOn[0] = h.s.noteOn[2] = true; h.s.note[0] = h.s.note[2] = 60; for (auto& v : h.s.voice) v.on = false; h.play (8.0, fixed (300)); h.stop(); CHECK (left (h.r.all) == 0, "two gates on one note end together");
        Host y; y.s.noteOn[0] = true; y.s.note[0] = 60; for (auto& v : y.s.voice) v.on = false; InputEvent on; on.type = InputEvent::noteOn; on.note = 60; y.b.playing = true; y.block (300, { on }); y.r.all.clear(); y.play (4.0, fixed (300)); int offs = 0; for (auto& x : y.notes()) offs += x.val == 0 ? 1 : 0; CHECK (offs == 0, "a note you hold is not ended by a gate on the same key (%d)", offs);
    }
    std::printf ("notes: %ld melody pitches in their scale and range\n", n);
}

static void testButtons()
{
    {   // Reset: pressed for one block between two clocks, it falls on the next clock
        Host h; for (auto& v : h.s.voice) v.on = false; h.s.noteOn[6] = true; h.play (0.8, fixed (100)); h.s.reset = true; h.block (100); h.s.reset = false; h.play (4.0, fixed (100));
        std::vector<int> at; for (auto& x : h.ons()) at.push_back ((int) std::lround ((double) x.at / 6000.0)); CHECK (at.size() >= 3 && at[0] == 0 && at[1] == 4 && at[2] == 12, "Reset: /8 at clocks 0, 4 and 12 (%d %d %d)", at[0], at.size() > 1 ? at[1] : -1, at.size() > 2 ? at[2] : -1);
        Host held; for (auto& v : held.s.voice) v.on = false; held.s.noteOn[6] = true; held.play (0.8, fixed (100)); held.s.reset = true; held.play (4.0, fixed (100)); CHECK (held.ons().size() == 3, "held down it resets once (%d)", (int) held.ons().size());
    }
    for (int write : { writeHigh, writeLow })
    {   // Write: a short press changes exactly one bit; held, eight
        Host h; h.s.rules.sentTo[0] = bus1; h.s.rules.chance = 100; h.s.rules.start = 0x3C; h.play (0.8, fixed (100)); const int bits = h.e.machine().bits; h.s.write = write; h.block (100); h.s.write = writeOff; h.play (0.3, fixed (100));
        CHECK (h.e.clocksPlayed() == 5 && h.e.machine().bits == (((bits << 1) & 0xFF) | (write == writeHigh ? 1 : 0)), "a short press writes one bit (%x to %x)", bits, h.e.machine().bits);
        h.s.write = write; h.play (2.6, fixed (100)); CHECK (h.e.machine().bits == (write == writeHigh ? 255 : 0), "held it fills the register (%x)", h.e.machine().bits);
    }
    { Host h; h.s.write = writeHigh; h.s.reset = true; h.block (100); h.s.write = writeOff; h.s.reset = false; h.s.rules.chance = 100; h.s.rules.start = 0; h.play (8.0, fixed (100)); CHECK (h.e.machine().bits == 0, "a press while Logic stands still is forgotten"); }
}

static void testCc()
{
    std::set<int> forbidden { 0, 6, 7, 10, 11, 32, 38, 64, 98, 99, 100, 101 }; for (int i = 120; i < 128; ++i) forbidden.insert (i);
    Host h; h.s.ccOn[0] = h.s.ccOn[1] = h.s.gateCc = true; h.s.rules.sentTo[0] = bus1; h.s.feedbackFrom = feedback8Bit; h.play (120.0, fixed (512));
    int coarse[3] = { -1, -1, -1 }, bad = 0, wrongChannel = 0, cc = 0; std::set<int> used; std::map<int, int> gate; double lastSpeed = -1.0; std::vector<Ev> last;
    std::map<long long, int> clockAt; for (auto& x : h.r.all) if (x.kind == 'c')
    {
        ++cc; used.insert (x.num); bad += forbidden.count (x.num) ? 1 : 0; wrongChannel += x.ch != 4 ? 1 : 0;
        for (int l = 0; l < 3; ++l) { if (x.num == kCoarseCc[l]) coarse[l] = x.val; if (x.num == kFineCc[l] && l == 2) lastSpeed = (coarse[l] * 128 + x.val) / 16383.0; }
        if (x.num >= kGateCc) { CHECK ((x.val == 127) == (gate[x.num] == 0) && (x.val == 0 || x.val == 127), "gate CC %d goes up and down in turn", x.num); gate[x.num] = x.val; if (x.num == kGateCc && x.val == 127) clockAt[x.at] = 1; }
    }
    CHECK (bad == 0 && wrongChannel == 0 && used.size() == 17, "CC: %d on a forbidden number, %d on another channel, %d numbers used", bad, wrongChannel, (int) used.size());
    CHECK (clockAt.size() == h.e.clocksPlayed(), "one clock gate per clock (%d of %d)", (int) clockAt.size(), h.e.clocksPlayed());
    const double perSecond = cc / 60.0; CHECK (perSecond < 250.0, "%.0f CC a second with everything on", perSecond);
    h.stop(); for (int i = 0; i < kNumSignals; ++i) { int v = 0; for (auto& x : h.r.all) if (x.kind == 'c' && x.num == kGateCc + i) v = x.val; CHECK (v == 0, "Stop ends gate CC %d", kGateCc + i); }
    (void) lastSpeed;

    // The values: exactly the register's at every clock.
    Host v; v.s.ccOn[0] = v.s.ccOn[1] = v.s.gateCc = true; v.s.rules.sentTo[0] = bus1; int c[3] = {}, val[3] = {}, wrong = 0; size_t read = 0;
    v.b.playing = true; for (int i = 0; i < 4000; ++i)
    {
        v.block (256); for (; read < v.r.all.size(); ++read) { const auto& x = v.r.all[read]; if (x.kind != 'c') continue; for (int l = 0; l < 3; ++l) { if (x.num == kCoarseCc[l]) c[l] = x.val; if (x.num == kFineCc[l]) val[l] = c[l] * 128 + x.val; } }
        wrong += std::abs (val[0] - (int) std::lround (v.e.machine().threeBit() * 16383.0 / 7.0)) > 1 || std::abs (val[1] - (int) std::lround (v.e.machine().eightBit() * 16383.0 / 255.0)) > 1 ? 1 : 0;
        wrong += std::abs (std::exp2 (val[2] / 16383.0 * 19.0 - 13.0) * 130.8127826502993 / 8.0 - 1.0) > 0.001 ? 1 : 0;      // 1/16 at 120 bpm: 8 clocks a second
    }
    CHECK (wrong == 0, "the CCs are the register's values and the clock's speed (%d blocks wrong)", wrong);
    // off: nothing; the channel moves
    Host o; o.play (16.0, fixed (256)); int any = 0; for (auto& x : o.r.all) any += x.kind == 'c' ? 1 : 0; CHECK (any == 0, "no CC at first load (%d)", any);
    v.s.ccChannel = 13; v.r.all.clear(); v.play (4.0, fixed (256)); int moved = 0, rest = 0; for (auto& x : v.r.all) if (x.kind == 'c') { if (x.ch == 13) ++moved; else if (x.ch != 4 || x.val != 0) ++rest; } CHECK (moved > 20 && rest == 0, "another CC channel takes over (%d, %d)", moved, rest);
    std::printf ("CC: %.0f messages a second with everything on at 1/16 and feedback; none on a forbidden number\n", perSecond);
}

static void testPassThrough()
{
    std::mt19937 g (8); int wrong = 0;
    for (int round = 0; round < 300; ++round)
    {
        Host h; h.s = randomSettings (g); h.b.playing = round % 2 != 0; h.b.bpm = 140.0; h.r.all.clear();
        for (int k = 0; k < 30; ++k)
        {
            std::vector<InputEvent> in; int at = 0; const int n = (int) (g() % 12); for (int i = 0; i < n; ++i) { InputEvent e; at = std::min (255, at + (int) (g() % 40)); e.offset = at; e.type = (InputEvent::Type) (g() % 4); e.channel = (std::uint8_t) (g() % 16); e.note = (std::uint8_t) (g() % 128); in.push_back (e); }
            const size_t was = h.r.all.size(); if (g() % 5 == 0) { h.r.base = h.sample; h.r.blockSize = 256; h.e.bypass (in.data(), n, h.r); } else h.block (256, in);
            std::vector<int> passed; for (size_t i = was; i < h.r.all.size(); ++i) if (h.r.all[i].kind == 'p') passed.push_back (h.r.all[i].num);
            bool ok = (int) passed.size() == n; for (int i = 0; ok && i < n; ++i) ok = passed[(size_t) i] == i; wrong += ok ? 0 : 1;
        }
    }
    CHECK (wrong == 0, "every incoming message goes on once and in order (%d blocks wrong)", wrong);
}

static void testStuck()
{
    std::mt19937 g (31337); long events = 0; int stuck = 0, gates = 0, doubles = 0; long blocks = 0;
    for (int round = 0; round < 500; ++round)
    {
        Host h; h.s = randomSettings (g); h.b.playing = true; h.b.bpm = 40.0 + (double) (g() % 260);
        std::map<std::pair<int, int>, bool> on; std::map<int, int> ccs; size_t read = 0;
        auto look = [&] { for (; read < h.r.all.size(); ++read) { const auto& x = h.r.all[read]; ++events; if (x.kind == 'n') { auto& k = on[{ x.ch, x.num }]; doubles += x.val > 0 && k ? 1 : 0; k = x.val > 0; } if (x.kind == 'c' && x.num >= kGateCc) ccs[x.ch * 256 + x.num] = x.val; } };
        for (int i = 0; i < 700; ++i, ++blocks)
        {
            if (g() % 12 == 0) { const auto was = h.s; h.s = randomSettings (g); if (g() % 2) { const auto fresh = h.s; h.s = was; h.s.step = fresh.step; h.s.width = fresh.width; h.s.restart = fresh.restart; } }
            h.s.reset = g() % 30 == 0; h.s.write = g() % 20 == 0 ? 1 + (int) (g() % 2) : 0;
            if (g() % 60 == 0) h.b.playing = ! h.b.playing;
            if (g() % 50 == 0) h.b.ppq = (double) (g() % 4000) / 16.0 - 8.0;
            if (g() % 40 == 0) { h.b.looping = ! h.b.looping; h.b.loopStart = std::floor (std::max (0.0, h.b.ppq)); h.b.loopEnd = h.b.loopStart + (double) (1 + g() % 40) / 8.0; }
            if (g() % 90 == 0) h.e.requestReset();
            if (g() % 70 == 0) h.b.bpm = 40.0 + (double) (g() % 260);
            if (g() % 100 == 0) { h.b.beats = 1 + (int) (g() % 13); h.b.beatUnit = 1 << (g() % 5); }
            std::vector<InputEvent> in; if (g() % 150 == 0) { InputEvent e; e.type = InputEvent::allNotesOff; e.channel = (std::uint8_t) (g() % 16); in.push_back (e); }
            if (g() % 45 == 0) { h.r.base = h.sample; h.r.blockSize = 64; h.e.bypass (in.data(), (int) in.size(), h.r); look(); int n = 0; for (auto& k : on) n += k.second ? 1 : 0; stuck += n; }
            else h.block (g() % 10 == 0 ? 1 + (int) (g() % 3) : 1 + (int) (g() % 1500), in);
            look();
        }
        h.stop(); look(); for (auto& k : on) stuck += k.second ? 1 : 0; for (auto& k : ccs) gates += k.second != 0 ? 1 : 0; CHECK (h.e.sounding() == 0, "nothing sounds after Stop");
        CHECK (h.r.badOffsets == 0, "every event is inside its block (%d)", h.r.badOffsets);
    }
    CHECK (stuck == 0 && gates == 0 && doubles == 0, "stuck-note fuzz: %d notes and %d gates left on, %d struck without an end", stuck, gates, doubles);
    std::printf ("stuck-note fuzz: %ld events in %ld blocks, %d notes left on, %d struck twice\n", events, blocks, stuck, doubles);
}

static void testPresets()
{
    std::set<std::string> names;
    for (int p = 0; p < presets::kNum; ++p)
    {
        names.insert (presets::kNames[p]); Settings mine; mine.scale = 3; mine.key = 5; mine.ccChannel = 11; mine.channel = 6; mine.voice[0].channel = 7; mine.voice[1].channel = 8;
        const auto s = presets::apply (p, mine); CHECK (s.scale == 3 && s.key == 5 && s.ccChannel == 11 && s.channel == 6 && s.voice[0].channel == 7 && s.voice[1].channel == 8, "%s leaves Scale, Key and channels alone", presets::kNames[p]);
        CHECK (p == presets::kayakLink ? s.gateCc && s.ccOn[0] && s.ccOn[1] : ! s.gateCc && ! s.ccOn[0] && ! s.ccOn[1], "%s and the CC switches", presets::kNames[p]);
        Host h; h.s = presets::make (p); h.play (256.0, fixed (512)); std::set<int> pitches; int quiet = 0; std::vector<int> perBar (64, 0); for (auto& x : h.ons()) { pitches.insert (x.num); perBar[(size_t) std::min (63LL, x.at / 96000)]++; } for (int n : perBar) quiet += n == 0 ? 1 : 0;
        CHECK (quiet == 0 && pitches.size() >= 3, "%s: %d of 64 bars silent, %d different notes", presets::kNames[p], quiet, (int) pitches.size());
        std::printf ("   %-18s %5d notes in 64 bars, %2d pitches\n", presets::kNames[p], (int) h.ons().size(), (int) pitches.size()); h.stop(); CHECK (left (h.r.all) == 0, "%s stops", presets::kNames[p]);
    }
    CHECK ((int) names.size() == presets::kNum, "eleven names"); std::printf ("presets: %d, every one plays in every bar\n", presets::kNum);
}

static void testSpeed()
{
    Host h; h.s.step = step32; for (auto& x : h.s.noteOn) x = true; h.s.ccOn[0] = h.s.ccOn[1] = h.s.gateCc = true; h.s.feedbackFrom = feedback8Bit; h.s.feedbackAmount = 100; h.b.bpm = 180.0; h.r.all.reserve (1 << 20);
    const auto t = std::chrono::steady_clock::now(); h.play (180.0 * 2.0, fixed (128)); const double took = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count();
    std::printf ("CPU: %.3f%% of one core with everything on\n", took / 120.0 * 100.0); CHECK (took / 120.0 < 0.005, "CPU %.3f%%", took / 1.2);
    // the longest look back there is: 32 bars of 1/32 with feedback
    Settings s; s.step = step32; s.restart = restart32; s.feedbackFrom = feedback3Bit; s.feedbackAmount = -100; double worst = 0.0; for (int i = 0; i < 50; ++i) { Host j; j.s = s; j.b.ppq = 127.9; j.b.playing = true; const auto a = std::chrono::steady_clock::now(); j.block (64); worst = std::max (worst, std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count()); }
    std::printf ("CPU: the longest look back on a start takes %.2f ms\n", worst * 1000.0);
}

int main()
{
    testManual(); testLoops(); testAgainstReference(); testChance(); testClock(); testSameEveryTime(); testCycle(); testNotes(); testButtons(); testCc(); testPassThrough(); testStuck(); testPresets(); testSpeed();
    std::printf ("engine tests: %ld checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
