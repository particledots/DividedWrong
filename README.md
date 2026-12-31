# Divided Wrong

An original AU MIDI effect for Logic Pro: seven clock dividers mixed onto two buses, driving an 8-bit shift register that plays
gates, melodies and CC, from locked loops to chaos. Inspired by the Fancyyyyy Rung Divisions. It is not a copy, contains no
Fancyyyyy artwork, and is not affiliated with Fancyyyyy. The module is discrete logic with no firmware; its published manual was
used only to understand how it behaves.

In Logic: a MIDI FX slot of a Software Instrument track, **Audio Units > particledots > Divided Wrong**.

Status: **version 0.1.0, finished (milestone 1 of 1).** Tested in Logic by Bryn on 2026-12-31 on both Macs (M4 Mac mini and Intel):
everything works. The link with Kayak Ummulator was tested in Logic on the Intel Mac: works, and Scripter learns Kayak's Trigger button.

## What it does

Put it above an instrument and press Play. Every clock moves the dividers; the switches send their pulses to Bus 1 or Bus 2. Each
Bus 1 pulse moves the register one place and puts a new bit in. The register's bits are the results: 1-Bit, 3-Bit and 8-Bit. It
runs only while Logic plays.

## The controls

| Control | What it does |
|---|---|
| Step | How long a clock is: 4 bars to 1/32, triplets included. |
| Width | How much of a clock a pulse lasts. All outputs share it. |
| Restart | *At Play*: every start begins afresh at the next step; a cycle that comes round does not. *1 to 32 bars*: it begins afresh at those bars. |
| Reset, Reset by | All dividers begin again at 0, on the next clock (the button), every 2 to 16 clocks, or after every 1-Bit. |
| Seed | Another row of random numbers. The same seed always gives the same. |
| Sent to bus | The clock and each division: 1, off or 2. A bus pulses when anything sent to it does. |
| Plays note | The ten gates as notes: a lamp and a note each. A note lasts as long as the pulse. |
| Data, Ratio | What new data is: noise, a division (high when it pulses), or *Mod* (see the link below), a sine of Ratio cycles per clock. |
| Chance | Left: all data gets in. Right: locked, the pattern goes round. Between: each Bus 1 pulse is a toss whether data gets in. |
| Length | Where the loop turns: 2 to 8, or 16 (the 8 bits come back upside down: the pattern, then its opposite). |
| Reverse, Flip by | The way the bits move. Flip by turns it round at a division, Bus 2 or 1-Bit; the arrows show the way it goes now. |
| Write: High, Low | The next bit in is a 1 or a 0. Held: all of them. |
| Start, Keep | The register at every start and restart. Keep takes the pattern as it is now. |
| Feedback | 3-Bit or 8-Bit changes the clock's speed, up to 4 times faster or slower at 100%. *Free*: anything between. *In time*: doubles and halves only, so every clock stays on a quarter of the step. |
| 8-Bit, 3-Bit | Each value as a melody (Plays on, Lasts, Lowest, Range, velocity, channel) and as 14-bit CC. |
| Scale, Key | For the two melodies. 0% is the Key in the lowest octave, 100% is Range octaves above it, the notes of the scale lie evenly between. The gate notes are not changed. |
| Gates + clock as CC | The eleven gates and the clock's speed as CC, for the mapper. |
| Preset, Zoom | Zoom is saved with the project. |

## The presets

They set everything except Scale, Key and the channels. Only Kayak Link touches the three CC switches. Opening a project never loads one.

| Preset | What it is |
|---|---|
| Init | Every default (except what presets leave alone). |
| Two Against Three | The two buses play a line each, in eighth triplets; the pattern changes slowly. |
| Kick The Ladder | For a drum kit: the gates only. |
| Locked Eight | One locked bar of eighths over a low line. |
| Sixteen Mirror | Sixteen steps: a pattern and its opposite. |
| Palindrome | A locked loop of six that turns round every eighth clock. |
| Seven Count | Everything begins again every seven clocks. |
| Burst | 3-Bit drives the clock: slow, then sudden runs. |
| Strange Loop | 8-Bit drives the clock in doubles and halves. |
| Slow Rungs | Long notes for pads. |
| Kayak Link | For Kayak Ummulator (below). |

## With Kayak Ummulator

On the hardware a cable at the back carries the K-ACCUMULATOR's UFG pulse to the Rung Divisions' clock and its Mod oscillator to the
data; the other way you patch by hand. In Logic a MIDI effect runs before the instrument, so nothing the instrument makes can reach
it, by any script. Here the back cable is turned round: **Divided Wrong leads.**

| Hardware | Here |
|---|---|
| UFG pulse to clock | The clock gate starts one UFG cycle (mapper lane on *UFG Trigger*, UFG on One-shot, Keys Trigger off), and *Clock speed* on *UFG Time* makes the cycle last exactly one clock, feedback included. |
| Mod to data | *Data: Mod*, a sine read once per clock. A stand-in, not Kayak's Mod itself: the same kind of pattern at the same ratio, not the same bits. |
| 3-Bit, 8-Bit to CV inputs | Mapper lanes to any Kayak knob. |
| Gates to trigger inputs | Mapper lanes to Trigger, New Step or any other button. |

Turning Kayak's UFG Time by hand therefore does not change Divided Wrong's clock: use Step and Feedback. A knob moved by Scripter
follows within one audio buffer. Every build proves the link on Kayak Ummulator's own engine at buffers of 128, 512 and 1024: one UFG
cycle and one Delta-Sigma step for every clock. `INSTALL.txt` has the steps.

## The same start plays the same notes

- **At Play**: the same settings, started at the same place, play the same notes. Another starting place begins the pattern there. A
  cycle goes on evolving. Changes made while playing act from the next clock and are part of what you hear next.
- **Every N bars**: a start in between is worked out from the last such bar, so the same bar always plays the same notes, unless you
  moved a control or pressed a button on the way.
- Any buffer size gives the same notes. Linux, Intel and Apple Silicon arrive at the same numbers (checked on every build).

## Notes, settings and other MIDI

- A changed setting never sends or ends a note, with one exception: a note or melody switched off ends at once. Clock, switch and
  register settings act from the next clock; note settings from the next note; a sounding note ends on the pitch and channel it began with.
- Stop, a jump, the end of a cycle, a restart, bypass, a reset of the plugin and All Notes Off end every note the plugin has on.
- Two of its notes on one pitch: the second strikes it again; it ends when both are over. A note you hold yourself is never ended by it.
- Everything that comes in passes through unchanged, at its own sample. No latency.

## The CC

| | 3-Bit | 8-Bit | Clock speed | Clock | /2 to /8 | Bus 1 | Bus 2 | 1-Bit |
|---|---|---|---|---|---|---|---|---|
| CC | 20 + 52 | 21 + 53 | 22 + 54 | 102 | 103 to 109 | 110 | 111 | 112 |

On MIDI channel 4, all off at first load. No channel was completely free: 5 to 16 carry other particledots plugins' CC, and 1 is the
usual one for notes. On 4 a few of them (Vates IV, Quids Axonanon, Freaks Beat, Partimento, Baroque Consort) can play notes, and
Baroque Consort can send CC 1, 2 or 11; none sends these numbers. Values are sent as in Tetrad: when they moved by 0.2% or after 100 ms, at most every 6 ms. They stay where
they are on Stop; gates go to 0. Clock speed covers -13 to +6 octaves about 130.8 Hz, the range of Kayak's UFG Time.

The **Divided Wrong Mapper** (a Scripter script, in the download as `Divided Wrong Mapper (paste into Scripter).txt`, source in
`tools/mapper/`) sits in a MIDI FX slot below: 8 lanes with a Source, a Target (*Learn plug-in parameter*), Min % and Max %.

## My version's choices

The manual (2026 edition) describes the module; these points it leaves open or states in two ways:

1. **Chance in the middle** ("a noisy interference"): at each Bus 1 pulse the data gets in with probability 100% minus Chance. What gets in is XORed with the loop, as in the manual's signal flow.
2. **Loop point when the direction changes**: it mirrors to the other end (bit L, or bit 9 - L in reverse), so a locked pattern plays exactly backwards.
3. **Length 16 on 8 bits**: the 8 bits come back inverted.
4. **Several bits on at once** (Fig. 6.1 shows one at a time): binary sums, 8 even levels for 3-Bit (bits 6, 7, 8 worth 1, 2, 4) and 256 for 8-Bit (bit 1 worth most). Single bits therefore keep the drawing's order, not its exact heights.
5. **/8 into Reset**: the text says this gives a count of 7, the timing diagram suggests 8. Reset by counts clocks instead; 7 is the text's.
6. **1-Bit**: bit 1 while Bus 1 pulses. Reset by 1-Bit and Flip by 1-Bit act on the clock after it.
7. **Bits for 3-Bit**: 6 to 8, as the manual's text and Fig. 6.1 say (the older quick-start draws 1 to 3).
8. **Clock 0**: every division pulses and the register shows the start pattern; the first move is on the next Bus 1 pulse.
9. **Feedback depth**: two octaves each way at 100%.

Mine, not the module's: Seed, Restart, the start pattern and Keep, In time, the melodies and scales, the presets, the CC, Data: Mod.

## Left out

Everything at audio speed (the noise oscillator, sub-harmonics, pulse-width sounds) and the noise output: a MIDI effect makes no sound.

## Later (ideas, not built unless asked)

- An audio-rate version: noise oscillator and sub-harmonics.
- MIDI keys as Reset, Direction, Write or Data.
- Glide on the two CCs. Swing.

## The panel

The "gold sections" look of Anamnesis 0.3.1 (`Style.h` copied; only the panel's size and the title's text and place differ), 1040 x 746
units. Blue lamps are the only colour and mean "on", "chosen" or "now". Gold flow lines show how it works: the clock into the
dividers, Bus 1 clocking the register, the loop from the loop point through the XOR, bit 1 to 1-Bit, bits 6 to 8 to 3-Bit, all bits to
8-Bit, and the feedback back to the clock (dotted while it is off). The fixed artwork is drawn once into a stored picture; 30 times a
second each live part looks at the plugin and redraws itself only if it changed.

## Folders

| Folder | What it is |
|---|---|
| `engine/` | The engine, plain C++: `Logic.h` (dividers, buses, register: new), `Engine` (clock, feedback, notes, CC: new, with the song position, cycles and note records from 8-Bit Cyfucked), `CcStream` (from Tetrad, unchanged except the namespace), `Scales.h` (from COMPLICATOR), `Presets.h`. |
| `plugin/` | What Logic sees, the control list (`Parameters`) and the panel (fonts with their licences). |
| `check/` | `DividedWrongCheck`: tests the plugin layer without a host; `golden/` holds the control list and a saved project of each version. |
| `tools/` | The mapper (from Tetrad's), the shared installer (unchanged), `INSTALL.txt`. |
| `docs/` | The approved plan and draft picture. |

## Checks run on every push (each one can turn the build red)

- **Engine test** (Linux, Intel, Apple Silicon): Figs 3.1, 4.1 and 6.1 and the manual's worked examples; 4,096 locked patterns loop and play
  backwards; 900,000 clocks against a second, separately written copy of the logic; the clock's grid, feedback and restarts; the same
  start gives the same notes at five block sizes and three sample rates; cycles; buttons; every CC value; pass-through; a stuck-note fuzz; the presets; CPU.
- **Mapper test**: the real script on the engine's real stream, alone and with the 8-Bit Cyfucked and Tetrad mappers in every order.
- **Kayak Ummulator link**: engine, real mapper and Kayak Ummulator's real engine together (its repo at a fixed commit, not changed).
- **Plugin-layer check**: control list, saved projects, MIDI path byte for byte, every control heard, presets, every control automated at
  once, the panel at five zooms (title in the drawn pixels, texts, overlaps, menus, dimming, buttons), the live parts against what the plugin does, drawing cost.
- **macOS build**: universal, macOS 11 or newer, ad-hoc signed; `auval -v aumi Dvwr Pdot` and pluginval (strictness 5) on Intel and on Apple Silicon; the name macOS reads; the package.

## Fixed names

Plugin code `Dvwr`, manufacturer `Pdot`, bundle id `com.particledots.dividedwrong`, AU type `aumi`, bundle `DividedWrong`. The 68 controls
(ids, order, ranges, menu lists) are in `check/golden/` and never change; new ones are only added at the end.
