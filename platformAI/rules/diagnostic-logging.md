# Diagnostic logging

- Log the operation and the evidence: state, return code, expected vs actual values and units where relevant.
- Use errors for failed operations, warnings for recoverable anomalies, and informational logs for normal transitions. An expected refusal is not a transport failure.
- Keep human-readable diagnostics off binary protocol ports. Do not log secrets.
- Avoid unconditional dumps or per-iteration logs in polling and ranging paths. Gate temporary probes and verbose dumps behind an explicit, default-off option.
- Distinguish requested, accepted by driver, observed on wire and acknowledged by peer. Do not report one as proof of the next.
