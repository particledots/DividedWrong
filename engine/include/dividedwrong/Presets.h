// The presets: Init and ten more. A preset sets everything except Scale, Key and the four MIDI channels. The three CC
// switches are left alone too, except by Kayak Link, which needs them on. The list is fixed: projects save the number.

#pragma once

#include "dividedwrong/Engine.h"

#include <initializer_list>

namespace dw
{
namespace presets
{
    enum { init, twoAgainstThree, kickTheLadder, lockedEight, sixteenMirror, palindrome, sevenCount, burst, strangeLoop, slowRungs, kayakLink, kNum };
    inline constexpr const char* kNames[kNum] = { "Init", "Two Against Three", "Kick The Ladder", "Locked Eight", "Sixteen Mirror", "Palindrome",
                                                  "Seven Count", "Burst", "Strange Loop", "Slow Rungs", "Kayak Link" };

    inline void send (Settings& s, std::initializer_list<int> toBus1, std::initializer_list<int> toBus2)       // 1 = the clock
    {
        for (auto& b : s.rules.sentTo) b = busOff;
        for (int d : toBus1) s.rules.sentTo[d - 1] = bus1;
        for (int d : toBus2) s.rules.sentTo[d - 1] = bus2;
    }
    enum { note2, note3, note4, note5, note6, note7, note8, noteBus1, noteBus2, note1Bit };

    inline Settings make (int which)
    {
        Settings s;
        auto& three = s.voice[voice3Bit];
        auto& eight = s.voice[voice8Bit];
        switch (which)
        {
            case twoAgainstThree:                                  // both buses play their own line; the pattern changes slowly
                s.step = step8T; s.width = 70;
                send (s, { 2 }, { 3 });
                s.rules.chance = 80; s.rules.start = 0x2D;
                eight.range = 1; three.lasts = lastsPulse; three.lowest = 2;
                break;
            case kickTheLadder:                                    // for a drum kit: the gates only
                send (s, { 3, 4 }, { 5, 7 });
                three.on = eight.on = false;
                s.rules.chance = 70; s.rules.start = 0x93;
                s.noteOn[note2] = s.noteOn[note4] = s.noteOn[note8] = s.noteOn[noteBus2] = s.noteOn[note1Bit] = true;
                s.note[note2] = 42; s.note[note4] = 36; s.note[note8] = 38; s.note[noteBus2] = 37; s.note[note1Bit] = 46;
                break;
            case lockedEight:                                      // one locked bar of eighths
                s.step = step8;
                send (s, { 1 }, { 2 });
                s.rules.chance = 100; s.rules.start = 0x65;
                three.lowest = 1;
                break;
            case sixteenMirror:                                    // sixteen steps: a pattern and its opposite
                send (s, { 1 }, { 4 });
                s.rules.length = 16; s.rules.chance = 100; s.rules.start = 0x16;
                s.width = 80;
                break;
            case palindrome:                                       // a locked loop of six that turns round every eighth clock
                send (s, { 1 }, { 3 });
                s.rules.length = 6; s.rules.chance = 100; s.rules.start = 0x0B; s.rules.flipBy = flipBy8;
                break;
            case sevenCount:                                       // everything begins again every seven clocks
                send (s, { 2, 3 }, { 4, 5 });
                s.rules.resetBy = 6; s.rules.chance = 85; s.rules.start = 0x35;
                s.noteOn[note6] = true; s.note[note6] = 72;
                break;
            case burst:                                            // 3-Bit drives the clock: slow, then sudden runs
                s.step = step8;
                send (s, { 1 }, { 4 });
                s.feedbackFrom = feedback3Bit; s.feedbackAmount = 90; s.feedbackTiming = feedbackFree;
                s.rules.chance = 60;
                three.playsOn = playsOnChange; three.lowest = 1;
                break;
            case strangeLoop:                                      // 8-Bit drives the clock in doubles and halves
                send (s, { 1 }, { 3 });
                s.feedbackFrom = feedback8Bit; s.feedbackAmount = 75; s.feedbackTiming = feedbackInTime;
                s.rules.chance = 75; s.rules.start = 0x47;
                break;
            case slowRungs:                                        // long notes for pads
                s.step = step4; s.width = 95;
                send (s, { 2, 3 }, { 5 });
                eight.lasts = lastsToNext; three.lowest = 1;
                s.rules.chance = 50;
                break;
            case kayakLink:                                        // the clock on Bus 1, data from the Mod, CC on
                s.step = step8;
                send (s, { 1 }, { 3 });
                s.rules.data = dataMod; s.rules.modRatio = 162; s.rules.chance = 0;
                three.on = false; eight.playsOn = playsOnBus1; eight.lasts = lastsToNext;
                s.ccOn[0] = s.ccOn[1] = s.gateCc = true;
                break;
            default: break;
        }
        return s;
    }

    // The preset's settings with what it leaves alone taken from `mine`.
    inline Settings apply (int which, const Settings& mine)
    {
        Settings s = make (which);
        s.scale = mine.scale; s.key = mine.key;
        s.channel = mine.channel; s.ccChannel = mine.ccChannel;
        for (int v = 0; v < kNumVoices; ++v) s.voice[v].channel = mine.voice[v].channel;
        if (which != kayakLink) { s.ccOn[0] = mine.ccOn[0]; s.ccOn[1] = mine.ccOn[1]; s.gateCc = mine.gateCc; }
        s.reset = mine.reset; s.write = mine.write;
        return s;
    }
}
}
