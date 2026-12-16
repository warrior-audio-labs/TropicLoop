# Tropic Loop

Accessible note-event recorder, looper and transformer for VCV
Rack (Warrior Audio Labs). Tropic Loop captures sequencer
CV/gate and MIDI performances as note events (never audio)
into an 8-bar loop buffer, then replays and transforms them:
Live / Capture / Loop modes with overdub, the DSQ/MSQ-style
transform set applied to the captured buffer, two assignable
CC CV outputs, and a MIDI output stream. Built RackAccess-first
for blind VoiceOver users: standard widgets, clear spoken
names, real-world units, focused-cell editing.

Design documents (`TropicLoop_Design_Spec.md`,
`TropicLoop_Implementation_Plan.md`,
`TropicLoop_Acceptance_Checklist.md`) ship in this repository.

## Building

    make dist

Requires the VCV Rack SDK 2 (`RACK_DIR`, default `~/Rack-SDK`).
GPL-3.0-or-later; see LICENSE.
