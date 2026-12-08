# Verification

Define a starting state, stimulus and observable pass condition before testing. For state-changing work also check the failure path and resulting state.

| Claim | Minimum evidence |
|---|---|
| HOST PASS | Named host test and passing result for the changed logic. |
| BUILD PASS | Successful build of the intended project, target, role and variant. |
| BOARD PASS | Identified board and firmware, actual stimulus, observed result and matching acceptance criterion. |
| NOT TESTED / BLOCKED | State what was not run and why. Do not infer a pass from another level. |

Record which evidence came from the owner vs a local run. Never flash or destructively prepare hardware just to complete a checklist without authorization.
