---
name: verify-change
description: Design and report focused host, build and board verification for project changes.
---

# verify-change

Read repository-relative platformAI/rules/verification.md and
platformAI/rules/build.md. Check authorization before running commands.

1. Define starting state, stimulus, expected output and preserved state.
2. Choose the cheapest meaningful layer: pure host logic, mocked I/O,
   target build, then physical board evidence when required.
3. Cover the changed boundary and its failure path, including interrupted
   persistent operations when relevant. Do not replace assertions with source-text matching.
4. Record artifact/configuration and actual command results. Stop dependent
   steps when a prerequisite fails.
5. Report HOST PASS, BUILD PASS, BOARD PASS, FAIL or NOT TESTED separately.
   Label user-supplied evidence and mock limitations explicitly.
