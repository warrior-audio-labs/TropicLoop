# Tropic Loop — Acceptance Checklist (owner ear tests)

Run after install and Rack restart. Report mismatches with the exact
phrase heard and the control used.

## Startup and Live mode

- [ ] Defaults: Live mode, dry, Length 2 bars, Tempo 120.
- [ ] Notes from a controller/CV source pass through unchanged in
      Live with processing off; status field shows Live position.

## Live processing

- [ ] Scale Quantize on: out-of-scale pitches snap into the scale;
      Scale selector speaks scale names; Custom Scala loads via menu.
- [ ] Dry/Wet at 0%: fully dry. At 100%: fully processed only.
      Mid values: mix of dry and processed notes while playing.
- [ ] Transpose unit Octaves + Up/Down buttons step by octave;
      Semitones steps by semitone; spoken values match.
- [ ] Probability below 100% drops processed-path notes only.
- [ ] Arpeggiate on: held chord rolls within each step using the
      Arpeggio transform’s Direction/Steps/Range settings.

## Capture and Loop

- [ ] Capture a 2-bar Proteus loop: status counts bars, then Loop
      switches on automatically and repeats the capture tight.
- [ ] Set Length 8 with Auto-Apply Recombine on: loop evolves over
      8 bars, never a literal 2-bar repeat, character preserved.
- [ ] Replace-capture again: new performance replaces buffer;
      Undo (menu) restores the previous capture once.
- [ ] Overdub on: play new notes/CCs over the loop — they merge at
      their steps and persist next cycle; switch off stops merging.

## Transforms (apply each at 100% and low Amount)

- [ ] Recombine Pitch: melody changes, rhythm stable. Rhythm:
      rhythm changes, pitches stable. Mirror/Rotate exact reversal/rotation.
- [ ] Chop: note bursts retrigger within steps with gap pattern gaps.
- [ ] Connect: empty bars between notes gain interpolated notes.
- [ ] Span Legato/Tenuto/Staccato gate lengths as named.
- [ ] Time Warp curves bunch/spread steps audibly within the bar.
- [ ] Quantize pulls warp/swing deviations toward the chosen grid.
- [ ] Glissando ramps pitch between notes over the step portion set.
- [ ] Arpeggio subdivides steps into in-scale figures per settings.

## Outputs

- [ ] Pitch out carries the highest note of each captured step
      (exact for mono Proteus/melody sources).
- [ ] CC Out A/B follow their assigned CCs from a controller
      performance, scaled by their attenuverters, held across steps.
- [ ] MIDI output stream received on the chosen device/channel
      matches the CV outputs, CCs included; channel selector works.
- [ ] Gate Length 100% fills steps; low values shorten pulses.

## Transport and safety

- [ ] External clock patched: takes over; unpatch returns to internal.
- [ ] Run stop holds loop position; resume continues in place.
- [ ] Reset returns to Step 1 Bar 1 at the next step.
- [ ] Capture trigger and Transform trigger fire from patch
      (e.g. End-of-Pattern into Transform trigger auto-applies per cycle).

## Persistence and cross-machine

- [ ] Save patch with a captured loop, reload: buffer, CC lanes and
      all settings intact; presets load by name.
- [ ] Copy `.vcvplugin` to the second Mac: presets present; MIDI
      devices reselected once in menus if names/order differ.

## RackAccess walk

- [ ] Tab order matches panel bands top-to-bottom; every stop named
      specifically; status field reachable, current, and in
      step-within-bar wording throughout capture and playback.
