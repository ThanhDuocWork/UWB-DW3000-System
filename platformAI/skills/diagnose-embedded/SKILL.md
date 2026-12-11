---
name: diagnose-embedded
description: Investigate ESP32/DW3000, UART or OTA failures from logs and code before proposing a fix.
---

# diagnose-embedded

Read repository-relative platformAI/rules/diagnostic-logging.md and the relevant
module guide. Do not treat an assumed diagnosis as a confirmed root cause.

1. Identify running artifact, role, boot state, wiring and exact stimulus.
2. Locate the first failing boundary, not merely the last error message.
3. Separate software acceptance, peripheral transmission, wire evidence and peer response.
4. Propose the smallest observation that distinguishes competing explanations.
   Instrumentation requires edit approval; keep probes default-off and away
   from binary UART traffic and timing-critical loops.
5. Reproduce before/after when authorized. Report confirmed facts, remaining
   hypotheses and whether temporary diagnostics remain enabled.
