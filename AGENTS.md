# Tropic Loop — project notes

- Design spec: `TropicLoop_Design_Spec.md` (owner co-designed 2026-12-12).
- Implementation plan: `TropicLoop_Implementation_Plan.md`.
- Acceptance checklist: `TropicLoop_Acceptance_Checklist.md`.
- Read all three before build work.
- **Not an audio module**: notes/CCs only, never audio in/out.
- Follows the main workspace rules in
  `/Users/studiomac/Documents/open code projects/VCV Rack accessible modules/AGENTS.md`
  and `Designing for Rec Access.md` there.
- Brand **Warrior Audio Labs**; slug `TropicLoop` (no spaces).
- Transform engine adapted from this suite's own DSQ/MSQ Transform
  System; Quant8 scale engine reused as a frozen copy.
- Build only on owner go-ahead; package plain-named
  `TropicLoop-mac-arm64.vcvplugin`, clean-install with SHA-256 check.
- Update `MemoryWrites.md` at every milestone.
