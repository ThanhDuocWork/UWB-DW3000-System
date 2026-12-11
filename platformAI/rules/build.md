# Build and execution

- Read-only inspection is allowed within the requested task.
- Run relevant host tests or documentation checks when the owner requests
  implementation with verification; honor narrower instructions not to run them.
- Firmware builds require the owner's request. Flashing, erasing, provisioning
  persistent data and installing dependencies require explicit authorization.
- Before any firmware build, identify project directory, ESP-IDF environment,
  target, role, variant and build directory. Do not silently reuse a different
  configuration or clean/delete build directories.
- Check each command's exit status before using artifacts or issuing later steps.
  A build failure must stop a flash sequence.
- Keep verification labels from verification.md. Never call a host-only result
  a successful firmware build or a board test.
