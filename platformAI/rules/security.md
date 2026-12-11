# Security boundaries

- Never include Wi-Fi passwords, tokens or signing keys in source examples, logs or commits.
- Validate external lengths, enum values and frame boundaries before allocation,
  indexing, copying or state changes. Reject invalid data without advancing state.
- CRC detects transmission errors, not authenticity. SHA-256 matching a supplied
  digest verifies consistency, not who authorized that digest.
- Do not describe plaintext HTTP or unsigned firmware as authenticated OTA.
  Security changes require a scoped design; do not silently add dependencies.
- Preserve persistent recovery data and authorization boundaries on all failure paths.
