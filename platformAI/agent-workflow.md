# Agent workflow

Main owns scope, coordination, integration and the final result.

## Routing

- Learning questions and small local edits: Main can work directly.
- Nontrivial multi-module engineering: use researcher, developer and tester roles
  where delegation is available and permitted.
- When the owner explicitly requests all three agents, delegate real distinct
  tasks to all three; report any runtime limitation.
- Never invent agent execution. Role documents alone do not launch subagents.

## Handoff

1. Research: identify affected files, invariants, evidence, unknowns and acceptance criteria.
2. Development: implement the approved scope and regression tests, preserving unrelated changes.
3. Verification: independently assess behavior and run only authorized checks.
4. Main: inspect the combined diff, resolve findings and report results and residual risks.

Read the corresponding role brief under agents/ before delegating. Each brief
must carry scope, owned paths, acceptance criteria and allowed commands.
The developer may verify or challenge research against actual code; report
material conflicts rather than following stale findings blindly.

Run dependent phases sequentially. Independent tasks may run concurrently only
with disjoint write ownership. Subagents inherit restrictions and cannot grant
each other additional permissions.

If verification fails, investigate the cause before changing code. Allow at most
three repair/retest cycles without reassessing the approach with the owner.
Report PASS, FAIL, BLOCKED or NOT TESTED with evidence; distinguish host, build
and physical-board checks. Mention executed and skipped roles briefly, not a
mandatory long report for every small task.
