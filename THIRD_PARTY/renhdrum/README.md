# RenHDrum (upstream reference)

Upstream DualSense haptics synthesis and Bluetooth report packing from
[RenHDrum](https://github.com/trzz1214/RenHDrum), commit `546460844ae0c29d702849a2982ef76ad7a3afb0`
(v0.8.1 plus 3 commits, 2026-12-26), by Three-Dola.

License: MIT OR Apache-2.0. CraftedRecomp uses the MIT option; see `LICENSE-MIT` and `LICENSE-APACHE` in this
directory and the RenHDrum row in `THIRD_PARTY_NOTICES.md`.

## Use in this repository

- `runtime/hd_rumble.h` and `runtime/hd_rumble.c` are a pure C port of the DualSense 48 kHz dual band haptics
  synthesizer, the crisp notes envelope, the 0x32 Bluetooth report packer and the 0xA2 seeded report CRC.
  No Rust or Cargo is needed to build the game.
- `runtime/hd_rumble.c` adds the host transport that upstream leaves to the application: SDL3 4 channel 48 kHz
  audio stream discovery for wired DualSense pads (never the game's primary output device), SDL3 HID report
  0x32 writes on a rate limited worker thread for Bluetooth pads, and a safe fallback to standard rumble.
- `tests/hd_rumble_test.py` compiles a small C harness against `runtime/hd_rumble.c` with
  `-DHD_RUMBLE_TEST_HARNESS` and checks the upstream golden waveforms in `tests/golden/` plus report layouts,
  CRC values, endpoint matching and fallback behavior.

See `UPSTREAM.txt` for the exact commit, files copied and port notes.
