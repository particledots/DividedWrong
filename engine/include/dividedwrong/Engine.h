// The Divided Wrong engine: the host's song position and incoming MIDI in; notes and CC out. Plain C++17, no JUCE, no memory
// allocation while it runs. The dividers, buses and register are in Logic.h. The handling of the song position, of cycles and
// jumps and of the notes is adapted from 8-Bit Cyfucked 0.4.0; the CC sender is Tetrad's.
//
// Rules (also in the README):
//   - Time is counted in ticks, 4800 to a quarter note, from bar 1. Without feedback every clock is on Logic's grid.
//   - Restart At Play: every start (and every jump of the playhead) begins afresh at the next grid line. A cycle that comes
//     round is no start: the pattern goes on. Restart every N bars: it begins afresh at those bars, and a start in between is
//     worked out from the last such bar, so the same place always plays the same.
//   - Feedback: the value after a clock decides how long that clock lasts, up to four times faster or slower. In Time rounds
//     that to doubles and halves, so every clock stays on a quarter of the step. Switched off, the next clock is back on the grid.
//   - A changed setting never sends or ends a note by itself, except: a note switched off ends at once. Clock, switch and
//     register settings act from the next clock, note settings from the next note.
//   - Every note-on is remembered with its channel and pitch and ended from that record. Stop, a jump, the cycle's end, a
//     restart, bypass and All Notes Off end them all.

#pragma once

#include "dividedwrong/CcStream.h"
#include "dividedwrong/Logic.h"

#include <array>
#include <cstdint>

namespace dw
{
    using Tick = std::int64_t;
    inline constexpr int kTicksPerQuarter = 4800;

    // ---- the menus -------------------------------------------------------------------------------------------------
    enum Step { step4Bars, step2Bars, stepBar, step2, step2T, step4, step4T, step8, step8T, step16, step16T, step32, kNumSteps };
    enum Restart { restartAtPlay, restart1, restart2, restart4, restart8, restart16, restart32, kNumRestarts };
    enum FeedbackFrom { feedbackOff, feedback3Bit, feedback8Bit, kNumFeedbacks };
    enum FeedbackTiming { feedbackFree, feedbackInTime };
    enum PlaysOn { playsOnChange, playsOnBus1, playsOnBus2, playsOn1Bit, kNumPlaysOn };
    enum Lasts { lastsPulse, lastsToNext };

    Tick stepTicks (int step, Tick barTicks);
    Tick restartTicks (int restart, Tick barTicks);          // 0 = At Play

    // ---- fixed MIDI numbers -----------------------------------------------------------------------------------------
    inline constexpr int kDefaultCcChannel = 4;              // no other particledots plugin sends 14-bit CC there
    enum Lane { lane3Bit, lane8Bit, laneClockSpeed, kNumLanes };
    inline constexpr int kCoarseCc[kNumLanes] = { 20, 21, 22 };
    inline constexpr int kFineCc[kNumLanes]   = { 52, 53, 54 };
    inline constexpr int kGateCc = 102;                      // the clock; /2 .. /8 103 .. 109; Bus 1, Bus 2, 1-Bit 110 .. 112

    // Clock speed as a value 0..1 that covers -13 to +6 octaves about 130.8 Hz: the range of Kayak Ummulator's UFG Time, so a
    // mapper lane from 0 to 100% makes one UFG cycle last exactly one clock.
    double clockSpeedValue (double hertz);

    inline constexpr int kNumGateNotes = 10;                 // /2 .. /8, Bus 1, Bus 2, 1-Bit: signal i + 1
    enum { voice3Bit, voice8Bit, kNumVoices };

    struct VoiceSettings
    {
        bool on = true;
        int playsOn = playsOnBus1, lasts = lastsPulse, lowest = 3, range = 2, velocity = 96, channel = 1;       // octaves
    };

    struct Settings
    {
        Settings()
        {
            rules.sentTo[1] = rules.sentTo[2] = bus1;        // /2, /3
            rules.sentTo[4] = rules.sentTo[6] = bus2;        // /5, /7
        }
        int step = step16, width = 50, restart = restartAtPlay;
        Rules rules;
        int feedbackFrom = feedbackOff, feedbackAmount = 50, feedbackTiming = feedbackFree;
        bool noteOn[kNumGateNotes] = {};
        int note[kNumGateNotes] = { 42, 37, 36, 39, 45, 56, 38, 51, 46, 54 };
        int velocity = 96, channel = 1;
        VoiceSettings voice[kNumVoices] { { true, playsOnBus2, lastsToNext, 2, 1, 96, 3 }, { true, playsOnBus1, lastsPulse, 3, 2, 96, 2 } };
        int scale = 17, key = 0;                             // Minor Pentatonic
        bool ccOn[2] = { false, false }, gateCc = false;     // 3-Bit, 8-Bit; the gates and the clock's speed
        int ccChannel = kDefaultCcChannel;
        // the buttons as they are now
        bool reset = false;
        int write = writeOff;
    };

    // The note a value (num of den) picks: 0 is the Key in the lowest octave, the most is Range octaves above it, and the notes
    // of the scale lie evenly between.
    int voicePitch (int num, int den, const VoiceSettings&, int scale, int key);

    // What the host says at the start of an audio block.
    struct Block
    {
        bool playing = false, havePosition = false, looping = false;
        double ppq = 0.0;                                    // quarter notes; bar 1 beat 1 = 0
        double bpm = 120.0, sampleRate = 48000.0;
        double loopStart = 0.0, loopEnd = 0.0;
        int beats = 4, beatUnit = 4;                         // the time signature
        int numSamples = 0;
    };

    // One incoming MIDI message, in time order. Everything that is not a note is "other".
    struct InputEvent
    {
        enum Type : std::uint8_t { noteOn, noteOff, allNotesOff, other };
        int offset = 0;
        Type type = other;
        std::uint8_t channel = 0;                            // 0..15
        std::uint8_t note = 0;
    };

    // Everything that goes out.
    struct Sink
    {
        virtual ~Sink() = default;
        virtual void cc (int sampleOffset, int channel /*1..16*/, int number, int value) = 0;
        virtual void note (int sampleOffset, int channel, int number, int velocity /*0 = off*/) = 0;
        virtual void pass (int eventIndex) = 0;              // the incoming message goes on unchanged
    };

    inline constexpr double kJumpTolerance  = 0.02;          // quarter notes: a bigger surprise in the position is a jump
    inline constexpr double kStartTicks     = 9.6;           // a clock this far behind the start position still plays
    inline constexpr Tick   kChaseRoom      = 48;            // starting this close before a clock: wait for it

    class Engine
    {
    public:
        Engine();
        void prepare (double sampleRate);                    // the next block ends every note and starts afresh

        void process (const Settings&, const Block&, const InputEvent* events, int numEvents, Sink&);
        // Bypassed: ends every note; messages pass untouched. Afterwards it starts afresh.
        void bypass (const InputEvent* events, int numEvents, Sink&);
        void requestReset() { resetPending = true; }

        // For the panel and the tests.
        bool running() const { return isRunning; }
        const Machine& machine() const { return now.m; }
        unsigned sounding() const;                           // bit i: note i is on; bits 10, 11: the 3-Bit and 8-Bit voices
        int voiceNote (int voice) const { const auto& v = voices[(std::size_t) (kNumGateNotes + voice)]; return v.on ? v.pitch : -1; }
        // The last clocks: the signals that pulsed (bits 0..10), the register (bits 16..23), and whether it runs in reverse (24).
        static constexpr int kHistory = 32;
        unsigned clocksPlayed() const { return clocks; }
        std::uint32_t clockAt (unsigned k) const { return history[k % kHistory]; }
        Tick lastClockTick() const { return now.last; }

    private:
        struct Clock { Tick step = 1200, restart = 0, bar = 19200; };
        // Everything that makes the next clock: the logic, where the last clock was, and what the melodies last played.
        struct State
        {
            Machine m;
            Tick last = 0;                                   // the last clock; or just before the first one may come
            Tick forced = kNone;                             // the cycle came round: the next clock is here
            bool fresh = true;                               // nothing played since the start
            int struck[kNumVoices] = { -1, -1 };             // the values the melodies last played
        };
        static constexpr Tick kNone = INT64_MIN;
        struct Voice { bool on = false, timed = false; int channel = 1, pitch = 0; double off = 0.0; };   // off in ticks, if timed
        struct Segment { double from, to, qps; int offset, last; };

        static Tick lengthOf (const Settings&, const Clock&, const Machine&);                      // 0: no feedback, on the grid
        static Tick nextClock (const Settings&, const Clock&, const State&, Tick notBefore = kNone);
        static bool strikes (const Settings&, const State&, unsigned signals, int voice);
        static int valueOf (const Machine& m, int voice) { return voice == voice3Bit ? m.threeBit() : m.eightBit(); }
        static constexpr int kMost[kNumVoices] = { 7, 255 };
        unsigned move (const Settings&, State&, Tick at, bool resetNow, Write, bool& wrote) const;   // plays one clock, silently

        static int offsetOf (double q, const Segment&);
        void startVoice (int voice, int pitch, int channel, int velocity, int offset, bool timed, double off, Sink&);
        void endNote (int voice, int offset, Sink&);
        void endAll (int offset, Sink&);
        void dropGates (int offset, Sink&);
        void sendValues (const Settings&, int offset, Sink&);
        void playClock (const Settings&, Tick at, int offset, double bpm, Sink&);
        void jumpTo (const Settings&, double q, const Segment&, Sink&);
        void comeRound (const Settings&, double loopStart, double loopEnd, const Segment&, Sink&);
        void render (const Settings&, const Segment&, double bpm, const InputEvent*, int numEvents, int upTo, Sink&);
        void takeEvent (const InputEvent&, int index, Sink&);
        void forgetButtons() { resetWanted = false; writeWanted = writeOff; }

        CcStream stream;
        double clockSpeed = 0.0;
        unsigned gatesHigh = 0;                              // as sent
        double gatesFall = 0.0;                              // ticks

        State now;
        Clock grid;
        unsigned clocks = 0;
        std::array<std::uint32_t, kHistory> history {};

        std::array<Voice, kNumGateNotes + kNumVoices> voices {};
        std::uint8_t voiceCount[17][128] {};                 // our notes on, per channel (1..16) and pitch
        bool passedOn[16][128] {};                           // notes passed on and still down

        bool resetWas = false, resetWanted = false;
        Write writeWanted = writeOff;

        bool isRunning = false, resetPending = true, haveValues = false;
        double expected = 0.0, overshoot = -1.0, previousQps = 0.0;
        int previousSamples = 0, eventIndex = 0;
        long long absSample = 0, lastValues = 0;
        double rate = 48000.0;
        int ccChannel = kDefaultCcChannel;
    };
}
