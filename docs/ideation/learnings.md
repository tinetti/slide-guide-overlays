# Ideation Learnings

Generalizable spec-gap and interview patterns captured from completed
ideation projects. Intake reads this file so recurring gaps inform future
questioning and spec generation. Each entry is dated and cites its
evidence; treat entries as hints, never as a substitute for gate evidence.

## 2026-12-27 — panel-stacks

- **Pattern**: Specs with speed or timing checks assumed the Sim PC draws at 60 frames/s, but a Remote Desktop session limits it to about 32.
  **Evidence**: Phase 2 notes, "Several windows — vsync fallback not used" and "Smoke tests — lineup and reference failed before this phase".
  **Spec/interview implication**: Say which display state a timing check needs, make smoke tests independent of the frame rate, and plan measurements at 60 Hz or more as a manual check at the PC.
