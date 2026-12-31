# Changelog

## 0.1.0 (finished 2026-12-31, milestone 1 of 1)

- Tested in Logic on the M4 Mac mini and the Intel Mac: everything works. The test list covered install; both melodies on Play; Chance
  locking the pattern; Keep bringing it back after Stop; the preset Burst; Stop leaving nothing on; and a saved project reopening as it was.
- With Kayak Ummulator (Intel Mac): works. The mapper; Scripter learning Kayak's Trigger button and other controls; one opening of the
  tone for each note; the same with feedback on.
- Automatic checks (GitHub run 52915428551), all seven jobs green on the first run: engine test 934,918 checks (Linux, Intel Mac, Apple
  Silicon), mapper test 66, the Kayak Ummulator link, the plugin-layer check; auval passed on macOS 15 (Intel) and macOS 26 (Apple Silicon);
  pluginval passed at strictness 5 (AU and VST3 on Intel, AU on Apple Silicon); universal binary.

First build, the whole plugin: seven dividers, two buses, the 8-bit register with Length, Direction, Chance and Write, 1-Bit, 3-Bit
and 8-Bit as notes, two melodies and CC, feedback to the clock, eleven presets, the Scripter mapper, and the link with Kayak
Ummulator. All 68 controls are fixed from here on.
