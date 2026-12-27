# Rival research notes: CraftedWorldRecomp (Phase 0)

Reference studied: `https://github.com/CitrineEchoes/CraftedWorldRecomp`, shallow clone at commit
`a988540a2faa0fdc2c4b2c4c8d3d01a50e4930b5` (2026-12-26), kept outside our repo at `C:\research\CraftedWorldRecomp`.
Read-only reference. No rival files, code or line-by-line translations were copied into this repository.

## License and research boundary

- The rival is MIT with an additional attribution condition covering the part inherited from CaptainRecomp
  (`https://github.com/CitrineEchoes/CaptainRecomp`): anyone who uses, adapts or ports that work, including with AI tools,
  must credit CaptainRecomp with a link in the README and release notes. We do not copy or adapt its runtime code.
- These notes describe techniques in our own words. Code snippets, tables and constants from the rival are deliberately
  omitted.
- Standalone permissive components it uses (SMAA under MIT, RenHDrum under MIT or Apache 2.0, and others listed in its
  README) can be taken from their original upstream repositories with credits in our README and `THIRD_PARTY_NOTICES.md`.
- All addresses, offsets and field locations seen in the rival belong to game version 1.0.0. They are not recorded here and
  must never be hardcoded: each phase locates its own 1.0.1 equivalents, and Phase 7 will keep separate tables per version.
- The rival is developed and tested mainly on Linux; its Windows build is explicitly experimental. Its feature list is
  still a useful map of the practical hooks and pitfalls.

## 1. Frame rate hook and clock correction

Technique observed:

- Presentation rate and simulation rate are treated separately. The game itself asks the engine for 30 fps in the title
  and map and 60 fps in levels through a game-side function that takes an "I want 30" flag.
- The rival hooks that game-side rate setter. It hides the 30 fps request from the engine arguments, calls the original,
  then restores the game's own flags so game code still sees what it originally asked for. When the chosen rate is above
  60, it writes the selected rate into the engine's fixed-frame-rate and maximum-rate fields. When the player changes the
  menu rate, it calls the game's setter again so the engine is re-programmed.
- To keep 1.0x game speed, the engine runs a fixed step of 1/rate while the PC keeps up. A clock-debt tracker watches real
  elapsed time versus simulated step: small lateness (about a frame or two) is tolerated and decayed; sustained lateness
  extends the step in proportion to the excess, so a PC that cannot hold 120/144/240 fps does not run in slow motion.
  The extended step is capped at 1/30 s, and long stalls (for example loading) reset the debt so nothing fast-forwards.
- It also has a separate bounded update-debt helper inherited from its interpolation lineage. We do not need interpolation;
  for 0.3.0 our target is a fixed engine step plus real clock correction.
- A once-per-frame game callback is the central pump for resolution requests, rate re-application, HUD/widget refresh,
  console variables and player extensions.

What we must find ourselves in 1.0.1:

- The game function that selects 30/60 engine mode for title, map and levels, its `this` object and its flag bytes.
- The address of `GEngine` in 1.0.1 and the UE 4.18.3 fixed-frame-rate fields used by the fixed-step path. Our existing
  `runtime/frame_rate.c` already knows the reported fields, but the fixed-step path must be verified independently.
- A clean once-per-frame game-thread callback for applying rate/settings changes.
- Every frame-counted gameplay timer that could change real duration at 60, 144 and 240 fps: jump, flutter, cutscenes,
  physics, animation and audio sync. The Phase 1 gate measures these on 1.0.1 at 60, 144 and 240.
- Our precise limiter (waitable timer plus short spin) stays; the clock-correction step must be layered above it without
  changing default 60 fps behavior.

## 2. Ultrawide camera and widget handling

Technique observed:

- Aspect is represented as a multiplier over 16:9. The requested multiplier and the active multiplier are atomic and swap
  between frames, so every part of one frame agrees on the same shape. Render targets are allocated in that shape.
- Camera hook: after the engine's camera-view calculation runs, if the field of view is valid and the original aspect is
  effectively 16:9, the aspect is multiplied by the wide ratio. For wider shapes the horizontal field of view is widened
  with the tangent formula (keep the vertical field of view, scale tangent by the ratio), and orthographic width is scaled
  the same way. A separate "wider camera" setting applies an extra tangent multiplier around 1.24 (about 64 degrees in
  levels versus the game's 53.3), independent of the aspect ratio.
- UI scale hook: the engine's DPI scale function follows height alone with steps, so the rival instead asks the game for
  the 1920x1080 scale and multiplies by `min(width/1920, height/1080)`. It derives a logical UI canvas from the aspect
  (at least 1280x720, extended on the wide or tall axis) and exposes that canvas to touch coordinates and widgets.
- Widget transforms: hook the engine widget transform update. Widgets are identified by their instance name plus the
  owning user-widget class, matched case-insensitively. Each known widget gets a rule: cover the full picture around the
  centre, cover the bottom edge, stretch a strip or tape to the full width, anchor a panel to the left or bottom corner,
  span a paper panel, reposition loading text, resize the results board, or move HUD counters. For a handled widget the
  rival writes its own transform, calls the original, then restores the widget's own transform so later animation code
  keeps writing its values. Seen widgets are stored and re-updated when the picture shape or HUD setting changes.
- HUD position: a 0..100 slider blends between a centred 16:9 HUD box and the real picture edges, accounting for widgets
  that slide out to hide. Later renderer-level code also measures screen-anchored UI layouts and shifts their vertices or
  uniforms. The HUD can be drawn in a separate layer at window resolution so upscalers do not smear text and icons.
- Known categories covered by the rival's rules include loading backgrounds and logos, cardboard curtains and tape,
  collection screens, results board, pause/menu panels, HUD counters and challenge/notices. The exact list is theirs, not
  ours; we build our own table for 1.0.1.

What we must find ourselves in 1.0.1:

- Camera view function and output struct fields for horizontal FOV, aspect and orthographic width in 1.0.1.
- The DPI scale function and the widget transform function in 1.0.1, plus the name/class lookup path.
- Our own widget inventory for 1.0.1 at 16:9, logged across loading screens, cardboard curtains, collection, results,
  pause, map, cutscene and HUD. Classify each into cover/stretch/anchor-centred-box rules and record any leftovers.
- `gfx_game_aspect()` and our present/scene scaling path so the camera and UI follow the output aspect without breaking
  16:9 defaults or FSR 3.1 and DLSS.
- Gate screenshots at 2560x1080, 3440x1440 and 5120x1440 in level, map, pause, results and cutscene, with a written list of
  any widget still wrong.

## 3. Pak shader extraction and pairing

Technique observed:

- The rival reads the Unreal Engine 4 pak directly: footer and index (its Yoshi pak is pak version 4, unencrypted, zlib
  blocks), then walks cooked material packages and the global shader cache. Shader payloads are small zlib streams holding
  a header, attribute names, Maxwell code and control data. Identical shaders repeat across many files, so they are
  deduplicated while per-file shader lists are kept.
- The archive exposes stages, not programs. Enumerating every fragment/vertex combination is impractical (hundreds of
  thousands in the rival's world). Key insight: a fragment translation only depends on which attributes it reads versus
  the attributes a vertex stage writes. Pair each fragment shader with a vertex shader from its own file or material
  whose written varyings cover the fragment's reads, preferring a vertex shader not used yet. Unmatched fragments fall back
  to any vertex shader with a superset of their varyings, or a compatible global one. Compute shaders stand alone. The
  rival reports roughly 17,000 programs from this pairing instead of hundreds of thousands. Our own count must be measured.
- Preparation runs in separate child processes. A first pass translates and pairs shaders (with progress shared through a
  small progress file), a second pass compiles recorded pipelines. Workers are batched; when driver memory use reaches a
  budget, the round exits cleanly and the parent starts the next round from the saved position. If the driver crashes on
  a shader, the offending shader is recorded and left out while the next round continues.
- Cache design: an append-oriented compressed SPIR-V pack, periodic and exit-time saves of the Vulkan pipeline cache,
  and an identity stamp combining GPU identity, driver version, translator/preparation revision and prepared-list hashes.
  Any change invalidates the stamp and forces a rebuild. The game restarts in a new process after preparation so it loads
  the prepared caches instead of overwriting them.

What we must find ourselves in 1.0.1:

- Our own UE4 pak reader against the 1.0.1 `romfs` pak: verify footer/version, index layout, compression and cooked
  package layout from our data, without importing rival code.
- Where 1.0.1 stores shader stages and attribute/varying masks, and how to map them into `CraftedRecomp_xlate.exe` inputs.
- Our own pairing implementation based on varying coverage and per-material/per-file grouping, then report the resulting
  program count and timing.
- Worker process protocol (batch size, stop/restart, progress/ETA), resume state, crash quarantine, compressed SPIR-V pack
  and Vulkan pipeline cache save/load, plus the stamp tying cache validity to GPU, driver and translator hash.
- Install flow integration so a fresh install prepares shaders and the first Rail-Yard Run has no compile hitches above
  33 ms; compare before versus after and report install time added.

## 4. SMAA placement and console variable toggles

Technique observed:

- SMAA 1x comes from the upstream MIT reference, compiled in GLSL mode at High preset. It is split into three fullscreen
  passes (edge detection, blending weights, neighbourhood blending) with two lookup textures uploaded once.
- Placement: SMAA runs on the game image at its own resolution before FSR 1 upscaling. FSR 1 EASU and RCAS then upscale
  the anti-aliased image to the window size. FXAA is a single-pass alternative; when the game's own FXAA is disabled the
  route uses a console variable. The HUD can live on its own window-resolution layer so it is not smeared by upscaling.
  HDR output switches the anti-aliased and upscaled intermediates to half float.
- Console variables: the rival locates the engine's console-manager object, finds variables by name, reads their current
  float and flags, and sets them at console priority. When an option is switched off it restores both the original value
  and the original flags, so later game-side changes are not blocked. It re-applies variables as options change.
- Variables touched by its graphics page include depth of field quality, bloom quality, tonemapper quality (vignette),
  tonemapper sharpen, dynamic resolution quality, screen percentage, shadow quality, shadow max resolution, shadow CSM max
  resolution, texels-per-pixel for directional/spot/point shadows, and post-process anti-aliasing quality.
- Anisotropic filtering and texture detail: instead of changing game code, sampler creation is overridden for surface
  textures (linear magnify/minify, mipmapped, repeat or mirrored addressing, no depth compare) to request at least N x
  anisotropy up to 16 when the device supports it. Shadow, data, clamp and UI samplers keep the game setting. A generation
  counter recreates cached samplers when the setting changes.
- Texture LOD bias reuses the same surface-texture filter, adding a negative mip bias (-0.5 for High, -1.0 for Ultra,
  clamped at -4) so surface textures pick sharper mip levels.

What we must find ourselves in 1.0.1:

- The console-manager pointer and find/set/read/flags virtual calls in 1.0.1; verify every named variable exists and
  record its original value and flags at runtime.
- Our own save/restore policy for Bloom, background blur/DoF, vignette, shadow quality, game FXAA and sharpening, exposed
  in F1 overlay and launcher, persisted in config and defaulting to today's behavior.
- SMAA integration in our Vulkan present path: on the final scene image before FSR 1/FSR 3.1/DLSS, with lookup textures,
  gamma/format handling, HDR/intermediate formats, and a clean off switch. Decide how HUD interacts and verify it stays
  crisp. Register SMAA from the upstream MIT source with credits in README and `THIRD_PARTY_NOTICES.md`.
- Sampler override in our texture cache: detect surface samplers, apply anisotropy up to 16 and LOD bias, invalidate
  cached samplers on change, and verify no effect on shadow maps, UI or compare samplers.
- Gate before/after screenshots and GPU cost of each option on the GTX 1650.

## 5. Multiplayer assumptions

Technique observed:

- The game natively supports two players. The rival's two-player path assigns player 1 to its primary input and player 2
  to a separate controller or to keyboard/mouse. Selection is configurable: auto (a controller that is not player 1's;
  with one controller, player 1 keeps last-used device and player 2 gets the other), keyboard (keyboard/mouse is player 2
  and player 1 uses the controller), or a specific controller. SDL events stay on the event thread; game-thread reads use
  atomic snapshots, so player 2 cannot steal player 1's pad. Controllers are re-identified after unplug by GUID, path or
  serial.
- The game's "connect a controller" system applet is implemented in HLE. The hook respects the requested minimum and
  maximum player count and the single-player flag: only when two or more players are requested does it assign player 2
  or open the players screen; it returns the joined count and controller IDs to the game. Single-player prompts must not
  silently enable co-op. Per-player controller style, prompt family, rumble, motion and touch state follow the assigned
  device.
- Three and four players are a large rival extension, not native behavior. The game hardcodes two in many places:
  player ID assignment, life lists, controller watch list, camera target records, saved Yoshi choices, vibration list,
  life gauges and balloons, warping/carrying and nearest-other-player logic, game-over checks, cutscene actor copies and
  player-count text. The rival hooks each of these, grows the lists, spawns extra local players after mode setup and
  admits its three/four-player mode is less tested. This matters for our Phase 5 feasibility report: two players should
  be native; three and four are possible only with broad game-specific patching and carry high regression risk.
- The two-player gate is one full level with keyboard plus controller and with two controllers, checking both players'
  movement, prompts, pause and completion.

What we must find ourselves in 1.0.1:

- HID applet entry points (`ShowControllerSupport`) and the result/argument structures in 1.0.1, plus how our current
  `runtime/ov_hid.c`/`input.c` responds. Return two-player results only when the game requests two or more.
- `nn::hid` Npad IDs, styles and point/controller ID mapping for two controllers; our controller-index mapping for HID
  reads and vibration handles.
- Game-side per-player structures: EPlayerID handling, player input sync/controller objects, per-player prompt widgets,
  HUD elements and vibration manager. For Phase 5 only the two-player native paths are needed.
- Prompt/device family rules: which device is player 1's, which is player 2's, and how to switch prompts per player
  (keyboard keycaps for one, controller buttons for the other).

## 6. Controller features

Technique observed:

- Button prompts: the game draws button icons using its own icon font. The rival replaces the font in memory with a
  generated font that redraws Nintendo-style glyphs as keyboard keycaps, Xbox buttons or PlayStation buttons, matching
  outline and fill behavior; it also patches uploaded prompt textures where needed. Controller family is derived from
  SDL gamepad type or the south button label. The active prompt style follows the last used device, updates on rebind or
  device switch, and can differ per player. Help blocks speak with the prompt style of the player who opened them.
- HD rumble: RenHDrum is integrated from its original repository (MIT or Apache 2.0) and loaded at runtime as a shared
  library. Switch vibration frames carry low/high band amplitude and frequency per side; RenHDrum translates those into
  DualSense voice-coil actuator waveforms. USB uses the DualSense's own 4-channel 48 kHz audio device (channels 2 and 3
  are the actuators) with a small retry loop until the audio device appears. Bluetooth starts a dedicated thread that
  writes HID output report 0x32 roughly every 10.67 ms while vibrating and for about two seconds after the last active
  value. SDL rumble is suppressed while RenHDrum drives the pad, and SDL rumble remains the fallback if the library or
  controller is unavailable.
- Multiple DualSenses: under USB the rival limits HD rumble to the first DualSense because their audio devices share the
  same name and SDL cannot tell which is whose; other USB pads fall back to SDL rumble. Under Bluetooth each DualSense
  has its own path and gets HD rumble independently. Xbox controllers get RenHDrum's Xbox translation instead of plain
  SDL rumble.
- Gyro/motion: SDL sensor events feed a 200 Hz motion history, with rest calibration, orientation handed to the game in
  the controller's own axes, and a motion gate so drift does not trigger shakes when the controller is still. The rival
  treats motion as optional on top of core controls.
- Other controller behavior: full keyboard/mouse and controller remapping, automatic prompt family, controller-specific
  styles (PlayStation, Xbox, Nintendo), virtual controller test fixtures for two/four players, disconnect/reconnect tests.

What we must find ourselves in 1.0.1:

- How our current overlay/controls render prompts (font or texture) and which path can show Xbox/PlayStation/keyboard
  icon variants without breaking 1.0.1 or our 14-language UI.
- Our HID vibration path: where Switch HD rumble values enter, how per-player handles map to controllers, and where SDL
  rumble is currently called, so RenHDrum can sit in front with SDL fallback.
- Integration of RenHDrum from its original upstream repo with versioned ABI checks, licenses and credits in README and
  `THIRD_PARTY_NOTICES.md`; test DualSense by USB and Bluetooth on Windows and document multi-pad limitations honestly.
- Motion: evaluate whether SDL gyro/accelerometer data is useful for our target feature set; implement only where it
  adds value without destabilizing input.

## Main takeaways for our v0.3.0 plan

- The rival's wins come from hooking a small number of engine choke points (game rate setter, camera view, widget
  transform, console manager, sampler creation, input applet) rather than rewriting systems. Our implementations can
  follow the same conceptual points but must be found and written independently for 1.0.1.
- Two-player co-op is native to the game and should be tractable through HID/applet and per-player input routing. Three
  and four players are a separate, much larger patch surface and should only be reported as feasibility.
- Shader preparation is the heaviest phase: pak parsing, varying-coverage pairing, crash-safe batched worker processes,
  resumable progress, compressed SPIR-V pack and identity stamp all need independent design in our codebase.
- Every option must remain off or at today's behavior by default and be wired through F1 overlay, launcher and config.
- No rival code enters our repo. If any implementation later looks substantially similar, stop and report before
  proceeding so attribution or a rewrite can be decided explicitly.
