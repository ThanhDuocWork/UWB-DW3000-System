# Project boundaries

Apply these rules to every module. Module guidance can add constraints, not relax them.

- For questions and reviews, explain findings without changing files. For implementation, follow the approval and scope rules in the root AGENTS.md.
- Within an approved change, make the smallest complete fix. Ask the owner before changing public interfaces, wire formats, pin assignments, partition layouts or unrelated modules outside that scope.
- Permission to edit source is not permission to flash hardware, erase persistent data, delete builds, commit or push. Respect explicit requests not to build or create documentation.
- Preserve user edits and local configuration. Never include credentials in logs, examples or commits.
- If source, hardware evidence and a specification disagree, identify the conflict and the affected decision. Do not silently pick a new contract.
