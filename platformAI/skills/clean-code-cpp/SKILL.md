---
name: clean-code-cpp
description: Implement or refactor embedded C/C++ in this ESP32/DW3000 project while preserving contracts.
---

# clean-code-cpp

Read repository-relative platformAI/rules/clean-code.md and the affected module
guide before editing. Keep the rule as the naming authority; do not duplicate it.

1. Identify behavior that must remain stable: public API, frame bytes, timestamp
   units, register ordering, ownership and failure state.
2. Inspect callers before extraction or renaming. Separate pure calculations
   from I/O where it makes tests and error handling clearer.
3. Check automatic buffer sizes against the task stack and frame/header limits.
   Preserve error propagation and cleanup on every affected return path.
4. Add independent boundary/failure expectations; avoid tests derived solely
   from the implementation's constants.
5. Review the diff for accidental behavioral changes and unrelated formatting.
   Report which contracts were preserved and what was not tested.
