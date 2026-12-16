# Memory Writes - Tropic Loop

Persistent project memory. Update at every milestone.

## 2026-12-12 - Design session (owner co-design, questions one at a time)

- New Warrior module **Tropic Loop** (slug `TropicLoop`): a NOTE-EVENT
  recorder/looper/transformer (explicitly not audio). Motivated by
  Seaside Modular Proteus (researched: generative sequencer, Length
  2–32 steps = 2-bar ceiling at 16ths, Pitch/Gate out, clock in) —
  Tropic Loop captures such outputs and MIDI controller playing into
  an 8-bar step buffer and evolves them with transformations.
- Full doc set at build standard in this folder:
  `TropicLoop_Design_Spec.md`, `TropicLoop_Implementation_Plan.md`,
  `TropicLoop_Acceptance_Checklist.md`, `AGENTS.md`.
- Key owner decisions: capture Length 1–8 bars (default 2);
  notes+velocities+CCs captured (all CCs, pitch bend excluded v1);
  CC playback via **two assignable CC CV outputs** (selectors +
  attenuverters) **and** a MIDI output stream (menu device, channel
  default 1); Modes Live (dry pass-through **and** live processing:
  Dry/Wet, Scale Quantize with Quant8 scales incl. Custom Scala,
  Transpose cluster, Probability, live Arpeggiate) / Capture
  (replace, counts down, auto-switches to Loop) / Loop; **Overdub**
  switch layers live playing into the buffer while looping;
  playback transforms = DSQ/MSQ set (Recombine/Chop/Connect/Span/
  Time Warp/Quantize/Glissando/Arpeggio) Apply-triggered with
  Amount, Auto-Apply per cycle, one-level undo; internal clock
  30–300 + external Clock input precedence, Run/Reset; step-snapshot
  capture model (16th grid, max 4 notes/step, builder specification).
- NOT built yet. Next: build on owner go-ahead per implementation
  plan phases 0–8, sweeps, packaging, hash-verified install.
- ON ICE 2026-12-12 at owner instruction: Tropic Loop build paused before scaffolding (documentation complete to build standard). Resume on owner go-ahead; Comp8 is also on ice.
- BUILD COMPLETE 2026-12-12 (owner go-ahead, Tropic Loop built before Comp8 at owner choice; user testing at end of build cycle): single-file src/TropicLoop.cpp + frozen Quant8 ScaleData/ScalaParser copies, Warrior Audio Labs, slug TropicLoop. Implemented per spec/plan: step-snapshot capture (128 steps, max 4 notes/step, sparse CC lanes, all CCs, pitch bend ignored), Modes Live/Capture/Loop with countdown capture auto-switch, Overdub per-step overwrite, internal clock 30-300 + Tempo CV with external Clock-input precedence, Run level OR, Reset input+button, Live processing (Dry/Wet per-note blend, Quant8 scale quantize incl Custom Scala .scl loader, Transpose cluster with unit+buttons, Probability, live Arpeggiate sub-steps), playback transforms (full DSQ/MSQ set adapted to CapStep: Recombine incl CC-lane-following Rhythm, Chop bursts, Connect fills, Span, Time Warp delays, Quantize pull, Glissando slew, Arpeggio expansions), Apply button+trigger, Auto-Apply per cycle, one-level undo (menu), focused secondaries with per-transform memory, outputs Pitch/Gate/Velocity/CC A/B assignable (selectors+attenuverters)/EOC/Clock + MIDI output stream (menu device/channel default 1, diff-based note emission), tabbable status field w/ capture countdown, 4 factory presets. Panel 420x380, creation=panel order, SVG from final coords, scripted bounds/duplicate audit clean (44 widgets). Bugs found in self-review and fixed pre-packaging: garbled reset wiring replaced with clean edges + added Reset button param pre-release, duplicate customScale member removed, setupSubsteps seconds type fix, live pitch flicker (per-block rng reprocessing) fixed by using last fired live set. Compiles clean no warnings. Packaged plain-named TropicLoop-mac-arm64.vcvplugin to test builds/Tropic Loop, clean-installed HASH-OK SHA-256 (installed plugin.dylib SHA-256 d2fed61d06141e0ea98917250abf73c6cc00d112934b76c1e1b3b2046a016384). RESTART RACK. Owner ear tests pending per acceptance checklist.
