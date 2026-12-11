# Project AI guidance

This directory is the canonical source for project AI guidance. It covers the
whole ESP32/DW3000 project, not only OTA.

## Tiers

| Tier | Purpose | Source |
|---|---|---|
| 0 | Entry and routing | [AGENTS.md](../AGENTS.md), [CLAUDE.md](../CLAUDE.md) |
| 1 | Authority, approval and scope | [constitution.md](constitution.md) |
| 2 | Shared engineering constraints | rules below |
| 3 | Domain-specific invariants | module guides below |

Module guidance may add constraints, not relax shared boundaries. A conflict
requires clarification, not silently choosing the more convenient rule.
These are repository tiers, not the instruction hierarchy of the AI runtime.

## Workflow and roles

[agent-workflow.md](agent-workflow.md) defines orchestration, not another tier.
Role briefs are [researcher](agents/researcher.md),
[developer](agents/developer.md) and [tester](agents/tester.md).
They describe responsibilities; they do not create tools or running subagents.

## Rules: what must hold

- [Clean code](rules/clean-code.md)
- [Diagnostic logging](rules/diagnostic-logging.md)
- [Verification evidence](rules/verification.md)
- [Build and execution](rules/build.md)
- [Git and worktree safety](rules/git.md)
- [Security](rules/security.md)

## Skills: how to perform a task

Read only the matching skill, not every skill on every request.
- C/C++ implementation or refactor: [clean-code-cpp](skills/clean-code-cpp/SKILL.md).
- Failure investigation and instrumentation: [diagnose-embedded](skills/diagnose-embedded/SKILL.md).
- Test design and evidence review: [verify-change](skills/verify-change/SKILL.md).

## Module routing

| Affected area | Read |
|---|---|
| Board pins, SPI/GPIO platform access | [board-hal](modules/board-hal/README.md) |
| DW3000 registers and radio sequencing | [dw3000](modules/dw3000/README.md) |
| Exchange timing, ToF, measurement validity | [ranging](modules/ranging/README.md) |
| Download, boot swap, journals, Pi UART | [ota](modules/ota/README.md) |

For app, codec, logging or build-tool changes, start with shared rules and inspect
the actual ownership; load a domain guide only when that boundary is affected.

## Adapters and maintenance

The root CLAUDE.md is a thin adapter. Other agents follow AGENTS.md and explicitly
read the relevant skill by path. This change does not install global skills,
register custom runtime agents or promise automatic discovery of this directory.
No generated skill copies are maintained, so there is no sync/delete script yet.
Add a tool-specific adapter only when its actual integration requires one.

Run the standard-library-only validator after changing this system:

    python platformAI/scripts/check_ai.py
    python platformAI/scripts/test_check_ai.py

The validator checks local Markdown links, required entry points and role/skill
metadata. It does not execute firmware, verify policy semantics or enforce a sandbox.
