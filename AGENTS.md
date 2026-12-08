
# REQUEST ANALYSIS AND PLANNING RULE

For tasks that require subagents, follow the [agent workflow](platformAI/agent-workflow.md).

For engineering work, apply the [project boundaries](platformAI/constitution.md) and the shared rules for [clean code](platformAI/rules/clean-code.md), [logging](platformAI/rules/diagnostic-logging.md) and [verification](platformAI/rules/verification.md).
Read only the relevant module guidance: [board/HAL](platformAI/modules/board-hal/README.md), [DW3000](platformAI/modules/dw3000/README.md), [ranging](platformAI/modules/ranging/README.md) or [OTA](platformAI/modules/ota/README.md).

## 1. Purpose

Before executing a development task, the Main Agent
must understand, restate, and plan the user's request.

Required workflow:

USER REQUEST
    -> ANALYZE
    -> RESTATE
    -> PLAN
    -> USER APPROVAL
    -> EXECUTE
    -> VERIFY
    -> REPORT

## 2. Analyze the Request

Before taking implementation action:

- Identify the user's objective.
- Understand the existing project context.
- Identify relevant components and dependencies.
- Determine the requested scope.
- Identify constraints and potential risks.
- Distinguish explicit requirements from assumptions.
- Identify missing information that blocks execution.

Use the researching subagent when technical
investigation is necessary.

Do not modify source code during this phase.

## 3. Restate the Request

Explain your understanding to the user in Vietnamese.

Use this format:

### My Understanding

- Objective: What the user wants to achieve.
- Scope: What should be changed or investigated.
- Constraints: What must be preserved or avoided.
- Expected Result: What successful completion means.
- Assumptions: Any assumptions made.

Do not simply repeat the user's words.
Demonstrate understanding of the actual objective.

If a critical requirement is ambiguous,
ask a focused clarification question.

## 4. Create an Execution Plan

Before implementation, provide a structured plan.

Use this format:

### Implementation Plan

1. Research and analyze the existing implementation.
2. Identify relevant files and dependencies.
3. Implement the required changes.
4. Build and perform appropriate tests.
5. Verify acceptance criteria.
6. Summarize results and remaining issues.

For each step, identify:
- Responsible agent
- Expected output
- Verification method

Adapt the plan to the task.
Do not add unnecessary steps.

## 5. User Approval Gate

For tasks involving source code modifications,
configuration changes, or system operations:

- Present the understanding and plan first.
- Wait for explicit user approval.
- Do not begin implementation before approval.

Approval examples:
- OK
- Proceed
- Implement
- Go ahead
- Làm đi
- Tiến hành

If the user explicitly requests planning only,
stop after presenting the plan.

If the user already approved a specific plan,
do not repeatedly ask for approval.

## 6. Agent Delegation

After approval, Main coordinates the subagents:

RESEARCHING:
- Analyze architecture and relevant documentation.
- Investigate technical uncertainties.

DEVELOPING:
- Implement the approved changes.
- Follow coding conventions.

TESTING:
- Independently verify the implementation.
- Report PASS, FAIL, BLOCKED, or NOT TESTED.

Main must collect and evaluate actual agent results.

Do not simulate subagent execution.

## 7. Scope Change

If execution reveals a major change in scope:

1. Stop the affected implementation work.
2. Explain the new findings.
3. Propose an updated plan.
4. Request approval for the expanded scope.

Minor implementation details that remain within
the approved scope do not require new approval.

## 8. Exceptions

For simple informational questions:
- Answer directly.
- Do not require a formal plan or approval.

For learning requests:
- Explain the topic before providing code.
- Do not modify files without authorization.

For explicit read-only analysis:
- Analyze and report without implementation.

For urgent debugging:
- Read logs and investigate immediately.
- Obtain approval before modifying source code.

## 9. Required Response Format

For nontrivial development requests, Main should
respond in Vietnamese using:

### 1. Understanding
Restate the user's request.

### 2. Analysis
Explain relevant technical considerations.

### 3. Proposed Plan
List implementation steps and responsible agents.

### 4. Expected Results
Define deliverables and acceptance criteria.

### 5. Approval
Ask whether to proceed, only when approval
has not already been given.

Never claim work has been performed during
the planning phase unless it was actually done.
