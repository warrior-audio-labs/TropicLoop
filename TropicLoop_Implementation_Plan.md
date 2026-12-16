# Tropic Loop — Implementation Plan

Build plan for `TropicLoop_Design_Spec.md` (owner co-designed
2026-12-12). Brand Warrior Audio Labs, slug `TropicLoop`.
Build only on owner go-ahead; compile per phase; sweeps, packaging,
hash-verified install and owner ear tests (spec Acceptance) at the end.

## Frozen foundations (Phase 0)

- Project folder `Tropic Loop/` with `src/`, `res/`,
  `presets/TropicLoop/`, `plugin.json` (Warrior Audio Labs,
  "Tropic Loop", Sequencer/Utility/MIDI), suite Makefile,
  `plugin.hpp/cpp` (`modelTropicLoop`).
- Frozen-copy reuse: Quant8 `ScaleData.hpp` + `ScalaParser.hpp`
  copied into `src/` (scale tables, `.scl` parser/compiler) for the
  Live Scale Quantize selector and Custom Scala slot. Transform
  functions adapted from the DSQ/MSQ Transform System implementations
  (this suite's own code, adapted to the CapStep model below) —
  frozen per-package copies, no shared library.
- **Enum order frozen at scaffold in panel creation order:**

Params: MODE, RUN, CAPTURE_BUTTON, OVERDUB,
TEMPO, LENGTH, GATE_LENGTH,
TF_SELECTOR, TF_AMOUNT, TF_AUTO_APPLY, TF_APPLY, TF_SEC1..3,
LIVE_DRYWET, LIVE_QUANTIZE, LIVE_SCALE, LIVE_TRANSPOSE,
LIVE_TRANSPOSE_UNIT, LIVE_TRANSPOSE_UP, LIVE_TRANSPOSE_DOWN,
LIVE_PROBABILITY, LIVE_ARPEGGIATE,
CC_A_SELECT, CC_A_ATTEN, CC_B_SELECT, CC_B_ATTEN.

Inputs: CLOCK, RUN, RESET, GATE, PITCH, CAPTURE_TRIGGER,
TF_TRIGGER, TEMPO_CV. (MIDI in/out are menu devices, no jacks.)
Outputs: PITCH, GATE, VELOCITY, CC_A, CC_B, EOC, CLOCK.

## Phase 1 — Buffer model and transport

- `struct CapStep { int notes[4]; float vels[4]; int noteCount; float gateLenOverride; float warpOffset; uint8_t chopParts, chopGapMask; float chopVariation; float glideTime; uint8_t arpCount; int arpPitches[4]; }`
  (transform extensions mirror MSQ's Step fields, adapted to a
  note set). `std::array<CapStep,128> buffer;` Length in steps =
  LengthBars×16, clamped 16..128.
- Transport (Ultra Tropic scheduler pattern): internal tempo,
  external clock precedence (one pulse = one step), Run level,
  Reset pending-to-next-step, step position + bar counters.
- Snapshot source: held notes from poly Pitch in (channels sorted,
  velocities from Gate-in edge strength where available — builder
  detail: CV sources default velocity 0.8) merged with held MIDI
  notes; CC lane sampled per step into `std::array<std::vector<CcEvent>,128>`
  sparse (builder detail: fixed small array of {cc,val} pairs per step,
  cap 16).
- Capture state machine: idle/Live monitoring, capturing N bars
  (status countdown), loop playback, overdub pass overwrite per step.

## Phase 2 — Live processing and outputs (CV paths)

- Live pipeline per step: snapshot → (Arpeggiate subdivision if on)
  → Scale Quantize (Quant8 degrees, nearest degree pitch in the
  selected scale) → Transpose (unit-aware) → Probability roll →
  Dry/Wet select dry vs processed note set per note.
- Pitch/Gate/Velocity outputs from the highest note of the active
  note set; Gate Length % of step; EOC at loop wrap; Clock out per step.
- CC A/B outputs: last captured/live value of assigned CC scaled
  0–10 V × attenuverter, held across steps without events.

## Phase 3 — MIDI in/out streams

- Input: menu device + channel (Omni default); held-note tracking,
  CC capture into lanes, pitch bend ignored (owner decision).
- Output: menu device + channel (default 1); diff-based emission —
  at each step boundary compare previous active note set with the
  new set: note-offs for departed, note-ons (velocity from capture)
  for arrivals, CC events for the step. Active in Live (processed
  set) and Loop (buffer set). Device absent = silent, no crash.

## Phase 4 — Transform engine over CapStep

Adapt MSQ transform functions to CapStep arrays (length = playback
steps): Recombine (Pitch = permute note slots among steps'
primary notes builder detail: permute each slot index across steps
preserving counts; Rhythm = note-count/gate presence; Velocity;
Gate Length overrides), Chop (sub-step bursts retriggering gate,
pitch = step's notes), Connect (fill empty steps between notes with
interpolated snapshots), Span, Time Warp offsets, Quantize pull,
Glissando glide times, Arpeggio expansions (scale-degree walks from
each note using MSQ helpers). CC lanes follow steps under Rhythm
Recombine and Chop timing; builder detail documented in code.
Undo: `std::array<CapStep,128> undoBuffer` + CC lane copy, saved
before Apply/Auto-Apply/replace-Capture. Auto-Apply at cycle
boundary before the new cycle's first step plays.

## Phase 5 — Playback sub-steps

Sub-step scheduler (Ultra Tropic/MSQ pattern): Chop repeats and
Arpeggio subdivisions divide the step; gate retriggers per sounding
sub-step; Glissando slews pitch output across the step; Warp offsets
delay step starts (clamped ≥0 under external clock).

## Phase 6 — Panel, status, menus

- Bands per spec; creation order = panel order; status locked text
  field updated in widget step ("Step %d Bar %d %s ..." / capture
  countdown). SVG generated from final coordinates; scripted
  bounds/duplicate/overlap audit must pass before packaging.
- Context menu: MIDI input device + channel, MIDI output device +
  channel, Load custom Scala (.scl), Export/Import config JSON
  (settings + buffer, osdialog), Undo last transformation.
  Nothing live-critical menu-bound except device selection.

## Phase 7 — Presets and JSON

- JSON: buffer steps (notes/vels/extensions), CC lanes,
  transform settings+secondaries memory, live-processing settings,
  CC A/B assignments, mode/length, custom scale degrees, MIDI
  selections. All clamped/sanitised on load.
- Factory presets in `presets/TropicLoop/`: Init, Proteus Extender,
  Performance Variations, Live Tight (settings only, empty buffer).

## Phase 8 — Verification and packaging

- Compile clean; transform deterministic checks (Mirror/Rotate/
  Span/Quantize exact; Shuffle/Connect invariants) via standalone
  replica harness as with DSQ/MSQ.
- Completion sweeps per workspace AGENTS.md (bug/accessibility/
  reliability/stability/cleanup), panel audit, snapshot diff review.
- Package plain-named `TropicLoop-mac-arm64.vcvplugin`, clean-install,
  SHA-256 verified; owner ear tests per spec Acceptance.
