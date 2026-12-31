// See include/dividedwrong/Engine.h.

#include "dividedwrong/Engine.h"
#include "dividedwrong/Scales.h"

#include <algorithm>
#include <climits>
#include <cmath>

namespace dw
{
    namespace
    {
        constexpr double kTicks = (double) kTicksPerQuarter;

        Tick floorDiv (Tick a, Tick b)
        {
            const Tick q = a / b;
            return (a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
        }
        Tick ceilDiv (Tick a, Tick b) { return -floorDiv (-a, b); }
        int between (int lo, int v, int hi) { return std::max (lo, std::min (hi, v)); }

        // Tetrad's sender knows no channels.
        struct OnChannel final : CcSink
        {
            Sink& out; const int channel;
            OnChannel (Sink& o, int c) : out (o), channel (c) {}
            void cc (int offset, int number, int value) override { out.cc (offset, channel, number, value); }
        };
    }

    // ------------------------------------------------------------------------------------------------ the menus

    Tick stepTicks (int step, Tick bar)
    {
        constexpr Tick q = kTicksPerQuarter;
        switch (step)
        {
            case step4Bars: return bar * 4;
            case step2Bars: return bar * 2;
            case stepBar:   return bar;
            case step2:     return q * 2;
            case step2T:    return q * 4 / 3;
            case step4:     return q;
            case step4T:    return q * 2 / 3;
            case step8:     return q / 2;
            case step8T:    return q / 3;
            case step16:    return q / 4;
            case step16T:   return q / 6;
            case step32:    return q / 8;
            default:        return q / 4;
        }
    }
    Tick restartTicks (int restart, Tick bar)
    {
        return restart <= restartAtPlay || restart >= kNumRestarts ? 0 : bar * ((Tick) 1 << (restart - restart1));
    }
    double clockSpeedValue (double hertz)
    {
        if (! (hertz > 0.0)) return 0.0;
        return std::max (0.0, std::min (1.0, (std::log2 (hertz / 130.8127826502993) + 13.0) / 19.0));
    }

    int voicePitch (int num, int den, const VoiceSettings& v, int scaleIndex, int key)
    {
        const auto& scale = scales::kScales[between (0, scaleIndex, scales::kNumScales - 1)];
        const int most = scale.count * between (1, v.range, 4);
        const int d = (2 * num * most + den) / (2 * den);                 // rounded
        int p = 24 + 12 * between (0, v.lowest, 6) + key + 12 * (d / scale.count) + scale.notes[(std::size_t) (d % scale.count)];
        while (p > 127) p -= 12;
        return std::max (0, p);
    }

    // ------------------------------------------------------------------------------------------------ the clock

    // How long the clock just played lasts because of the feedback; 0 without feedback.
    Tick Engine::lengthOf (const Settings& s, const Clock& c, const Machine& m)
    {
        if (s.feedbackFrom == feedbackOff || s.feedbackAmount == 0) return 0;
        const int voice = s.feedbackFrom == feedback3Bit ? voice3Bit : voice8Bit;
        const int num = 2 * between (-100, s.feedbackAmount, 100) * (2 * valueOf (m, voice) - kMost[voice]), den = 100 * kMost[voice];   // octaves
        if (s.feedbackTiming == feedbackInTime)
        {
            const int k = (int) floorDiv (2 * (Tick) num + den, 2 * (Tick) den);       // the nearest whole octave
            return std::max ((Tick) 1, k >= 0 ? c.step >> k : c.step << -k);
        }
        return std::max ((Tick) 1, (Tick) std::llround ((double) c.step * std::exp2 (-(double) num / (double) den)));
    }

    // notBefore: where we are. A control moved a moment ago (a shorter Step, a nearer Restart) can put the next clock behind us;
    // on the grid it is then the next line, with feedback it is now.
    Tick Engine::nextClock (const Settings& s, const Clock& c, const State& st, Tick notBefore)
    {
        const Tick earliest = std::max (st.last + 1, notBefore);
        const Tick start = c.restart > 0 ? floorDiv (earliest - 1, c.restart) * c.restart : 0;
        Tick t;
        if (st.forced != kNone) t = std::max (st.forced, earliest);
        else
        {
            const Tick length = st.fresh ? 0 : lengthOf (s, c, st.m);
            t = length > 0 ? std::max (st.last + length, earliest) : start + ceilDiv (earliest - start, c.step) * c.step;
        }
        return c.restart > 0 ? std::min (t, start + c.restart) : t;
    }

    bool Engine::strikes (const Settings& s, const State& st, unsigned signals, int voice)
    {
        const auto& v = s.voice[voice];
        switch (v.playsOn)
        {
            case playsOnBus1: return ((signals >> sigBus1) & 1u) != 0;
            case playsOnBus2: return ((signals >> sigBus2) & 1u) != 0;
            case playsOn1Bit: return ((signals >> sig1Bit) & 1u) != 0;
            default:
                return st.struck[voice] < 0 || voicePitch (valueOf (st.m, voice), kMost[voice], v, s.scale, s.key)
                                                   != voicePitch (st.struck[voice], kMost[voice], v, s.scale, s.key);
        }
    }

    unsigned Engine::move (const Settings& s, State& st, Tick at, bool resetNow, Write write, bool& wrote) const
    {
        if (st.fresh || (grid.restart > 0 && floorDiv (at, grid.restart) * grid.restart == at))
        {
            st.m.begin (s.rules.start);
            st.struck[0] = st.struck[1] = -1;
        }
        st.fresh = false;
        st.forced = kNone;
        st.last = at;
        return st.m.clock (s.rules, resetNow, write, wrote);
    }

    // ------------------------------------------------------------------------------------------------ notes

    int Engine::offsetOf (double q, const Segment& g)
    {
        const double o = (double) g.offset + (q - g.from) / g.qps;
        if (! (o > (double) g.offset)) return std::min (g.offset, g.last);
        if (o >= (double) g.last) return g.last;
        return std::min (g.last, (int) std::lround (o));
    }

    void Engine::startVoice (int voice, int pitch, int wantChannel, int velocity, int offset, bool timed, double off, Sink& out)
    {
        endNote (voice, offset, out);
        pitch = between (0, pitch, 127);
        const int channel = between (1, wantChannel, 16);
        auto& count = voiceCount[channel][pitch];
        if (count > 0) out.note (offset, channel, pitch, 0);              // two of ours on one note: strike it again
        ++count;
        voices[(std::size_t) voice] = { true, timed, channel, pitch, off };
        out.note (offset, channel, pitch, between (1, velocity, 127));
    }

    void Engine::endNote (int voice, int offset, Sink& out)
    {
        auto& v = voices[(std::size_t) voice];
        if (! v.on) return;
        v.on = false;
        auto& count = voiceCount[v.channel][v.pitch];
        if (count > 0) --count;
        // Still wanted by another of ours, or by a note passed on and held: its own end will come.
        if (count == 0 && ! passedOn[v.channel - 1][v.pitch]) out.note (offset, v.channel, v.pitch, 0);
    }

    void Engine::dropGates (int offset, Sink& out)
    {
        for (int i = 0; i < kNumSignals; ++i)
            if (((gatesHigh >> i) & 1u) != 0) out.cc (offset, ccChannel, kGateCc + i, 0);
        gatesHigh = 0;
    }

    void Engine::endAll (int offset, Sink& out)
    {
        for (int i = 0; i < (int) voices.size(); ++i) endNote (i, offset, out);
        dropGates (offset, out);
    }

    unsigned Engine::sounding() const
    {
        unsigned m = 0;
        for (std::size_t i = 0; i < voices.size(); ++i) if (voices[i].on) m |= 1u << i;
        return m;
    }

    // ------------------------------------------------------------------------------------------------ a clock

    void Engine::sendValues (const Settings& s, int offset, Sink& out)
    {
        OnChannel to (out, ccChannel);
        const double dt = (double) (absSample + offset - lastValues) / rate;
        lastValues = absSample + offset;
        auto send = [&] (int lane, double v) { stream.update (lane, 2.0 * v - 1.0, dt, offset, to); };
        if (s.gateCc) send (laneClockSpeed, clockSpeed);
        for (int v = 0; v < kNumVoices; ++v) if (s.ccOn[v]) send (v, (double) valueOf (now.m, v) / (double) kMost[v]);
    }

    void Engine::playClock (const Settings& s, Tick at, int offset, double bpm, Sink& out)
    {
        bool wrote = false;
        const unsigned signals = move (s, now, at, resetWanted, writeWanted, wrote);
        resetWanted = false;
        if (wrote) writeWanted = between (writeOff, s.write, writeLow) == writeOff ? writeOff : (Write) s.write;     // held: goes on writing

        history[clocks % kHistory] = (std::uint32_t) signals | ((std::uint32_t) now.m.bits << 16) | (now.m.goesReverse (s.rules) ? 1u << 24 : 0u);
        ++clocks;

        const Tick length = std::max ((Tick) 1, nextClock (s, grid, now) - at);
        const double off = (double) at + (double) length * between (1, s.width, 99) / 100.0;

        // Everything that ends at this clock ends before anything starts.
        dropGates (offset, out);
        bool hit[kNumVoices];
        for (int v = 0; v < kNumVoices; ++v)
        {
            hit[v] = strikes (s, now, signals, v);
            if (hit[v]) { now.struck[v] = valueOf (now.m, v); endNote (kNumGateNotes + v, offset, out); }
        }
        for (int i = 0; i < kNumGateNotes; ++i) if (((signals >> (i + 1)) & 1u) != 0) endNote (i, offset, out);

        clockSpeed = clockSpeedValue (bpm / 60.0 * kTicks / (double) length);
        haveValues = true;
        sendValues (s, offset, out);
        if (s.gateCc)
        {
            for (int i = 0; i < kNumSignals; ++i) if (((signals >> i) & 1u) != 0) out.cc (offset, ccChannel, kGateCc + i, 127);
            gatesHigh = signals;
            gatesFall = off;
        }
        for (int i = 0; i < kNumGateNotes; ++i)
            if (((signals >> (i + 1)) & 1u) != 0 && s.noteOn[i]) startVoice (i, s.note[i], s.channel, s.velocity, offset, true, off, out);
        for (int v = 0; v < kNumVoices; ++v)
            if (hit[v] && s.voice[v].on)
                startVoice (kNumGateNotes + v, voicePitch (now.struck[v], kMost[v], s.voice[v], s.scale, s.key), s.voice[v].channel,
                            s.voice[v].velocity, offset, s.voice[v].lasts == lastsPulse, off, out);
    }

    // A start or a jump. At Play: afresh from the next grid line. Every N bars: worked out from the last such bar, and a melody
    // note that would be sounding here starts now, unless the next clock is about to arrive.
    void Engine::jumpTo (const Settings& s, double q, const Segment& g, Sink& out)
    {
        const double t = q * kTicks;
        const Tick from = (Tick) std::ceil (t - kStartTicks);             // clocks from here on are still to come
        forgetButtons();
        haveValues = false;
        now = State();
        now.m.begin (s.rules.start);
        now.last = from - 1;
        if (grid.restart <= 0) return;

        const Tick start = floorDiv (from, grid.restart) * grid.restart;
        now.last = start - 1;
        if (start == from) return;
        bool wrote = false;
        for (Tick at = start; at < from; at = nextClock (s, grid, now))
        {
            const unsigned signals = move (s, now, at, false, writeOff, wrote);
            for (int v = 0; v < kNumVoices; ++v) if (strikes (s, now, signals, v)) now.struck[v] = valueOf (now.m, v);
        }
        haveValues = true;
        const Tick next = nextClock (s, grid, now);
        const int offset = offsetOf (q, g);
        clockSpeed = clockSpeedValue (1.0 / (g.qps * (double) std::max ((Tick) 1, next - now.last) / kTicks) * rate);
        sendValues (s, offset, out);
        if ((double) next - t < (double) kChaseRoom) return;
        for (int v = 0; v < kNumVoices; ++v)
            if (s.voice[v].on && s.voice[v].lasts == lastsToNext && now.struck[v] >= 0)
                startVoice (kNumGateNotes + v, voicePitch (now.struck[v], kMost[v], s.voice[v], s.scale, s.key), s.voice[v].channel,
                            s.voice[v].velocity, offset, false, 0.0, out);
    }

    // The cycle comes round. At Play: the pattern goes on, on the grid or with what was left of the feedback's clock.
    void Engine::comeRound (const Settings& s, double loopStart, double loopEnd, const Segment& g, Sink& out)
    {
        if (grid.restart > 0) { jumpTo (s, loopStart, g, out); return; }
        const Tick first = (Tick) std::ceil (loopStart * kTicks - kStartTicks), end = (Tick) std::llround (loopEnd * kTicks);
        Tick carried = kNone;
        if (! now.fresh && lengthOf (s, grid, now.m) > 0) carried = (Tick) std::llround (loopStart * kTicks) + std::max ((Tick) 0, nextClock (s, grid, now) - end);
        now.last = first - 1;
        now.forced = carried;
        now.struck[0] = now.struck[1] = -1;                                // their notes have ended: the next clock may play them again
    }

    // ------------------------------------------------------------------------------------------------ incoming messages

    void Engine::takeEvent (const InputEvent& e, int index, Sink& out)
    {
        const int ch = e.channel & 15, note = e.note & 127;
        switch (e.type)
        {
            case InputEvent::noteOn:  passedOn[ch][note] = true; break;
            case InputEvent::noteOff: passedOn[ch][note] = false; break;
            case InputEvent::allNotesOff:
                endAll (e.offset, out);
                for (auto& p : passedOn[ch]) p = false;
                break;
            case InputEvent::other: break;
        }
        out.pass (index);
    }

    // ------------------------------------------------------------------------------------------------ a stretch of a block

    void Engine::render (const Settings& s, const Segment& g, double bpm, const InputEvent* events, int numEvents, int upTo, Sink& out)
    {
        constexpr double kNever = 1.0e300, kSame = 1.0e-9;
        const double to = (g.to - kSame) * kTicks;
        for (int guard = 0; guard < 100000; ++guard)
        {
            const Tick next = nextClock (s, grid, now, (Tick) std::ceil ((g.from - kJumpTolerance) * kTicks));
            const double clockAt = (double) next < to ? (double) next : kNever;
            int ending = -1;
            double endAt = kNever;
            for (int i = 0; i < (int) voices.size(); ++i)
            {
                const auto& v = voices[(std::size_t) i];
                if (v.on && v.timed && v.off < to && v.off < endAt) { ending = i; endAt = v.off; }
            }
            const double fallAt = gatesHigh != 0 && gatesFall < to ? gatesFall : kNever;
            const double first = std::min (clockAt, std::min (endAt, fallAt));
            const int firstOffset = first < kNever ? offsetOf (std::max (first / kTicks, g.from), g) : INT_MAX;

            if (eventIndex < numEvents && events[eventIndex].offset < upTo && events[eventIndex].offset <= firstOffset)
            {
                takeEvent (events[eventIndex], eventIndex, out);
                ++eventIndex;
            }
            else if (first >= kNever) break;
            else if (endAt <= first) endNote (ending, firstOffset, out);
            else if (fallAt <= first) dropGates (firstOffset, out);
            else playClock (s, next, firstOffset, bpm, out);
        }
    }

    // ------------------------------------------------------------------------------------------------ a block

    Engine::Engine()
    {
        for (int i = 0; i < kNumLanes; ++i) stream.setLane (i, kCoarseCc[i], kFineCc[i]);
    }

    void Engine::prepare (double sampleRate)
    {
        rate = sampleRate > 0.0 ? sampleRate : 48000.0;
        resetPending = true;
    }

    void Engine::bypass (const InputEvent* events, int numEvents, Sink& out)
    {
        endAll (0, out);
        forgetButtons();
        isRunning = false;
        resetPending = false;
        overshoot = -1.0;
        for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, out);
    }

    void Engine::process (const Settings& s, const Block& b, const InputEvent* events, int numEvents, Sink& out)
    {
        eventIndex = 0;
        // The buttons: a press counts even if it is over before the next clock.
        if (s.reset && ! resetWas) resetWanted = isRunning;
        resetWas = s.reset;
        if (s.write == writeHigh || s.write == writeLow) writeWanted = isRunning ? (Write) s.write : writeOff;

        if (b.numSamples <= 0)                                 // no room for a clock; messages still go through
        {
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, out);
            return;
        }

        // Switches that act at once
        for (int i = 0; i < kNumGateNotes; ++i) if (! s.noteOn[i]) endNote (i, 0, out);
        for (int v = 0; v < kNumVoices; ++v)
            if (! s.voice[v].on) endNote (kNumGateNotes + v, 0, out);
        const int wantChannel = between (1, s.ccChannel, 16);
        if (wantChannel != ccChannel)
        {
            dropGates (0, out);
            ccChannel = wantChannel;
            stream.reset();
        }
        if (! s.gateCc) { dropGates (0, out); stream.resetLane (laneClockSpeed); }
        for (int v = 0; v < kNumVoices; ++v) if (! s.ccOn[v]) stream.resetLane (v);

        const bool run = b.playing && b.havePosition && b.sampleRate > 0.0 && std::isfinite (b.ppq) && std::fabs (b.ppq) < 1.0e6;
        if (resetPending || (! run && isRunning))
        {
            endAll (0, out);
            forgetButtons();
            isRunning = false;
            resetPending = false;
        }
        if (! run)
        {
            overshoot = -1.0;
            for (int i = 0; i < numEvents; ++i) takeEvent (events[i], i, out);
            absSample += b.numSamples;
            return;
        }

        const int unit = between (1, b.beatUnit, 64), beats = between (1, b.beats, 99);
        const Tick bar = std::max ((Tick) 300, (Tick) kTicksPerQuarter * 4 * beats / unit);
        grid = { std::max ((Tick) 4, stepTicks (s.step, bar)), restartTicks (s.restart, bar), bar };

        const double bpm = std::isfinite (b.bpm) && b.bpm > 0.0 ? std::min (b.bpm, 2000.0) : 120.0;
        const double qps = bpm / 60.0 / b.sampleRate;
        const int last = b.numSamples - 1;
        const bool loop = b.looping && std::isfinite (b.loopStart) && std::isfinite (b.loopEnd) && b.loopEnd > b.loopStart + kJumpTolerance;
        // A block that starts on the cycle's end (rounding can leave it a hair before) starts at its beginning.
        double ppq = b.ppq;
        if (loop && isRunning && std::fabs (ppq - b.loopEnd) <= 1.0e-6) ppq = b.loopStart;
        Segment g { ppq, ppq + b.numSamples * qps, qps, 0, last };

        if (! isRunning)
        {
            isRunning = true;
            haveValues = false;
            stream.reset();                                    // every value is sent afresh
            const bool resetHeld = resetWanted;
            jumpTo (s, ppq, g, out);
            resetWanted = resetHeld;
        }
        else if (std::fabs (ppq - expected) > kJumpTolerance + std::fabs (qps - previousQps) * previousSamples)
        {
            const bool cameRound = loop && std::fabs (ppq - b.loopStart) <= kJumpTolerance && expected >= b.loopEnd - kJumpTolerance;
            const bool alreadyRound = loop && overshoot >= 0.0 && ppq >= b.loopStart - kJumpTolerance
                                      && ppq <= b.loopStart + overshoot + kJumpTolerance;
            if (! alreadyRound)                                // else: the last block already played past the cycle end
            {
                endAll (0, out);
                if (cameRound) comeRound (s, b.loopStart, b.loopEnd, g, out);
                else jumpTo (s, ppq, g, out);
            }
        }
        previousQps = qps;
        previousSamples = b.numSamples;
        if (haveValues) sendValues (s, 0, out);                // whatever could not be sent yet; not before the first clock

        // A block that runs over the cycle end continues from the cycle start (several times for a tiny cycle).
        bool wrapped = false;
        for (int turns = 0; loop && turns < 64 && g.from < b.loopEnd - 1.0e-9 && g.to > b.loopEnd + 1.0e-9; ++turns)
        {
            const double over = g.to - b.loopEnd;
            const int at = offsetOf (b.loopEnd, g);
            Segment before = g;
            before.to = b.loopEnd;
            render (s, before, bpm, events, numEvents, at, out);
            endAll (at, out);
            g = { b.loopStart, b.loopStart + over, qps, at, last };
            comeRound (s, b.loopStart, b.loopEnd, g, out);
            wrapped = true;
        }
        render (s, g, bpm, events, numEvents, INT_MAX, out);
        expected = g.to;
        overshoot = wrapped ? g.to - b.loopStart : -1.0;
        absSample += b.numSamples;
    }
}
