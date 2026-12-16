# Tropic Loop — Design Spec

Version 1 design, co-designed with the owner on 2026-12-12 (questions
one at a time). Build contract. Builder details explicitly marked are
tunable after ear testing.

## Identity

- Module name (spoken): **Tropic Loop**
- Plugin slug: `TropicLoop` (no spaces)
- Brand: **Warrior Audio Labs**
- Family: Tropic Step, Tropic Raine, Ultra Tropic. A note-event
  recorder/looper/transformer — **not an audio processor** (owner
  decision): it records pitch/gate/MIDI note and CC information,
  never audio.
- Companion modules it is designed to sit between: generative
  sequencers with short loops (e.g. Seaside Modular Proteus,
  2–32 steps = max 2 bars at sixteenths) feeding it, and Quant8 /
  Ultra Tropic / DSQ / MSQ downstream or upstream.
- Tags: Sequencer, Utility, MIDI

## Purpose in one paragraph

Tropic Loop captures note and CC performances — from sequencer CV/gate
outputs (such as Proteus’s 2-bar melodies) and from MIDI controllers —
into a step-quantised buffer of up to 8 bars, then plays the buffer
back with the DSQ/MSQ transform system applied live or auto-applied
each cycle, so a two-bar loop becomes an evolving four-to-eight-bar
performance that never simply repeats. It can also pass live playing
through with optional live processing (scale quantize, transpose,
probability, arpeggiation, dry/wet blend), and its output reaches the
patch as CV/gate/velocity plus two assignable CC CVs, and out of Rack
as a transformed MIDI stream.

## Capture model (builder specification)

Step-snapshot piano-roll at a fixed sixteenth-note grid
(16 steps per bar, buffer maximum 8 bars = 128 steps):

- At each transport step boundary the module snapshots the currently
  held notes (from CV pitch poly channels or held MIDI notes, lowest
  to highest, maximum 4 notes per step — builder cap) with their
  velocities, plus the current value of every CC received since the
  last step (sparse per-step lane).
- Capture thereby quantises everything to the nearest step; the loop
  always plays back tight in time. No free-running millisecond
  capture in v1 (owner decision).
- A captured loop saves in patch JSON (steps, note slots, CC lanes),
  so performances travel between machines with the patch.

## Modes (owner decisions)

Panel **Mode selector**:

- **Live** — input passes to outputs unaltered unless live processing
  is engaged (below). Nothing is recorded.
- **Capture** — pressing the Capture button (or Capture trigger)
  records for the selected **Length (1–8 bars, default 2)** with the
  status field speaking a bar countdown, then automatically switches
  to Loop. Capture **replaces** the buffer (with the previous buffer
  saved to the one-level undo snapshot first).
- **Loop** — plays the buffer repeatedly. Transforms (below) apply
  live or auto-applied per cycle. Input is ignored except for
  Overdub (below).

**Overdub** (owner decision: both replace and overdub): an **Overdub
switch** — when On and transport is running in Loop mode, each step’s
live snapshot (notes + CCs) overwrites that step’s buffer content
as the playhead passes, layering your playing into the loop pass by
pass until switched off. Capture button always performs a clean
replace capture regardless of the switch.

## Transport and clock (owner decisions)

- Internal clock 30–300 BPM (default 120) with Tempo CV input
  (additive, clamped, effective BPM spoken — suite convention),
  **Clock input** taking precedence when patched (one pulse = one
  step), **Run switch + Run input** (level; stopping holds position),
  **Reset input + Reset button** (position to step 1 bar 1).
- Length selector (1–8 bars) applies at bar boundaries for playback;
  shortening playback truncates the played span without deleting the
  buffer beyond it (builder detail, announced in status).
- No CV on Length/Tempo besides Tempo CV; no CV inputs for transform
  parameters in v1 except the Transform trigger (below).

## Live processing (owner decision: both dry and processed)

Active only in Live mode, as a focused group:

- **Dry/Wet knob** — per-note blend probability: each incoming note
  is sent dry, processed, or by blend decision, so the dry
  performance survives underneath processing.
- **Scale Quantize switch + Scale selector** — snaps incoming
  pitches to a scale from the frozen Quant8 scale engine copy
  (27 factory scales + Custom Scala slot with `.scl` loader menu;
  degrees persist in patch JSON).
- **Transpose knob** with **Semitones/Octaves unit switch** and
  **Up/Down step buttons** (suite pattern).
- **Probability knob** — chance a processed-path note is dropped.
- **Arpeggiate switch** — held live notes arpeggiated in real time
  using the Arpeggio transform’s Direction, Steps-per-note and Range
  secondaries (sub-step scheduler, steps subdivided within the step).
Capture records whatever Live outputs at the chosen Dry/Wet mix.

## Playback transforms (owner decisions)

The DSQ/MSQ Transform System adapted to the captured buffer,
Apply-triggered (option C architecture):

- **Transform selector**: Recombine, Chop, Connect, Span, Time Warp,
  Quantize, Glissando, Arpeggio (same definitions as the DSQ/MSQ
  specs; Recombine dimensions Pitch/Rhythm/Velocity/Gate Length;
  Glissando = committed per-step pitch glide; Arpeggio = direction
  walk subdivisions in scale degrees).
- **Amount knob** (default 100%) blends original and transformed.
- **Apply button + Transform trigger input** commit the transform.
- **Auto-Apply switch** (default Off) commits the selected transform
  at every pattern-cycle boundary — the anti-repetition engine:
  e.g. Recombine/Shuffle re-rolls pitches each cycle over a stable
  rhythm.
- **Focused secondaries ×3** with per-transform remembered settings
  in patch JSON (same tables as MSQ, the melody module).
- **One-level undo** snapshot of the whole buffer before every
  Apply, Auto-Apply, and replace Capture; “Undo last transformation”
  context-menu item restores it. (Live processing settings are not
  part of the snapshot.)
- CC lanes follow their steps under rhythm-moving transforms
  (Recombine Rhythm, Chop timing) — builder detail per transform.

## Outputs (owner decisions)

- **Pitch out (CV)** — monophonic: the highest note of each step’s
  snapshot (builder rule; trivially exact for mono sources like
  Proteus), transposed by Live/Loop processing as applicable.
- **Gate out** — pulse on steps carrying notes, width by Gate Length
  knob (1–100% of step); tied holds from Span/Connect honoured.
- **Velocity out** — maximum velocity among the step’s notes,
  0–10 V.
- **CC Out A / CC Out B** — two assignable CV outputs. Each has a
  focused **CC selector** (CC number 0–127 or a small named set —
  builder detail: full 0–127 selector plus learned-from-last-received
  convenience in menu) and an **attenuverter** knob. Output is the
  captured CC value for that step scaled 0–10 V (held last value
  across steps without events).
- **MIDI output stream** — transformed notes (diff-based note on/off
  from step snapshots) and CCs sent to a menu-selected output device
  on the menu-selected **output channel (default 1)** (owner
  decision). Also active in Live mode for processed pass-through.
- **End of pattern trigger** and **Clock out** (step pulses) as in
  Ultra Tropic.

## Inputs summary

CV pitch in (polyphonic, channels are the held notes), Gate in
(noted as step/note gate for snapshot onset detection — builder
detail: snapshot uses held pitch channels plus gate edges for
velocity-less sources), Clock in, Run in, Reset in, Tempo CV,
Capture trigger, Transform trigger, MIDI in (menu device + channel,
Omni default). **No audio inputs or outputs anywhere.**

## Presets (owner decisions)

Four factory presets: **Init** (Live, dry), **Proteus Extender**
(Loop/Recombine/Auto-Apply, Length 8 playback), **Performance
Variations** (Loop, Recombine Shuffle auto-applied), **Live Tight**
(Live, Scale Quantize on, Dry/Wet mostly wet). Presets carry
settings only — captured buffers live in patches, not presets.

## Persistence and compatibility

- Buffer (128-step snapshot array + CC lanes), transform settings,
  live-processing settings, custom scale degrees, routing and mode
  saved additively in patch JSON; older patches n/a (new module).
- MIDI devices stored by name + IDs for cross-machine rebind
  (ConFlyp pattern); absent device = silent input, no crash.
- Param/Input/Output enums frozen at scaffold in panel creation
  order; appends only thereafter.

## Panel and RackAccess requirements (non-negotiable)

- Standard Rack widgets/ports only; every control specifically named
  (“Capture length”, “CC Output A selector”, “Live Scale Quantize”…);
  groups contiguous in panel and tab order; creation order equals
  panel order band by band.
- Tabbable read-only **status field** speaking position and state,
  e.g. “Step 9 Bar 3 Loop 8 bars Recombine” during capture a bar
  countdown (“Capturing bar 2 of 2”).
- Proposed bands (final layout at build, audited): (1) Mode, Run,
  Capture button, Overdub switch; (2) Tempo, Length, Gate Length,
  status field; (3) Transform group (selector, Amount, Auto-Apply,
  Apply, focused secondaries ×3); (4) Live processing group
  (Dry/Wet, Quantize switch, Scale, Transpose cluster, Probability,
  Arpeggiate); (5) CC assign section (A/B selectors + attenuverters);
  (6) jack rows (clock/run/reset/gate, pitch in, capture/transform
  triggers, tempo CV; outputs pitch/gate/velocity/CC A/CC B/EOC/
  clock). Wide panel expected; standard height.
- Audit procedure (owner reminder): scripted bounds/duplicate/
  overlap check, SVG generated from final coordinates and verified
  label-by-label, no hidden widgets, no mouse-only interactions.

## Acceptance (by ear, RackAccess)

1. Proteus patch: capture 2 bars, set Length 8 — loop extends over
   8 bars with Auto-Apply Recombine; no literal 2-bar repeat.
2. Live dry pass-through identical to input; Scale Quantize +
   Dry/Wet blends processed notes under dry playing.
3. Overdub a second pass while looping commutes new notes/CCs in.
4. CC Out A/B follow assigned CCs from a controller performance
   through transforms; MIDI stream received on the chosen channel
   matches the CV outputs.
5. Undo after Apply and after replace-Capture restores prior buffer.
6. Full tab walk in band order with specific spoken names and a
   current status field throughout.
