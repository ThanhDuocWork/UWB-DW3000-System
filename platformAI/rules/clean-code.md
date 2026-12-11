# Clean code

Apply to new and touched code, not as permission for a repository-wide refactor.

Reference: [wojteklu's summary of Clean Code](https://gist.github.com/wojteklu/73c6914cc446146b8b533c0988cf8d29). The examples below are project conventions for embedded C/C++.

## Variables

Use descriptive nouns for values and positive predicates for booleans. Prefer searchable names over unexplained abbreviations; established terms such as SPI, RX and CRC are fine. Keep enough context to distinguish values without repeating their scope.

| Avoid | Prefer | Why |
|---|---|---|
| `d`, `delay` | `timeout_ms`, `delay_ms` | Distinguish a deadline interval from a delay; state the unit. |
| `cnt` | `retry_count` | Say what was counted. |
| `read`, `data` | `sensor_value`, `temperature_celsius` | Name the measured quantity, not the operation. |
| `flag` | `is_connected` | Make a condition readable at the call site. |
| `sensor_sensor_value` | `sensor_value` | Do not repeat context. |

## Functions and module scope

- Name actions with a verb and an object. Use `read_device_id()` for hardware I/O versus `get_cached_id()` for stored state. Use `write_register()` or `set_rx_timeout()` to distinguish a write from setting a parameter.
- Examples: `init_uart()`, `enable_interrupt()`, `disable_interrupt()`, `handle_uart_frame()`, `process_rx_packet()`, `convert_dtu_to_seconds()`, `send_uart_frame()`, `receive_uart_frame()`, `release_buffer()`. Use `cleanup_` only when the name identifies what is cleaned up.
- Use `is_`, `has_` or `can_` for predicates, e.g. `has_valid_frame()`. A predicate should not acknowledge an interrupt or consume a frame.
- Public C symbols share a namespace: use `<module>_<verb>_<object>`, e.g. `dw3000_read_device_id()`, rather than exporting `read()` or `init()`. In C++, prefer `dw3000::read_device_id()` over `dw3000::dw3000_read_device_id()`. Preserve SDK names and existing public interfaces.

## Implementation and review

- Keep each function responsible for one outcome. Extract a helper when it names an operation, isolates a side effect or removes meaningful duplication, not merely to shorten a function.
- Prefer named constants and typed states for protocol values and register masks. Keep independently specified literal bytes in golden tests so the test does not copy implementation errors.
- Make bounds, object lifetimes and ownership visible. Check lengths before indexing; account for large automatic buffers on the actual FreeRTOS task stack.
- Handle I/O errors before using results or advancing state. Preserve the underlying error when returning a higher-level failure.
- Comment hardware ordering, wraparound and other non-obvious constraints. Avoid comments that merely restate assignments.
- Keep behavioral changes separate from unrelated formatting, renames and cleanup.

## Toolchain and structure

- Follow the configured C/C++ standard and existing formatter; do not force C++11,
  Allman braces or repository-wide formatting from another project.
- Prefer snake_case for new functions and variables, descriptive types and named
  constants consistent with the owning module. Preserve SDK, wire and public API names.
- Use explicit state machines. A clear switch is preferable to unnecessary
  polymorphism, allocation or indirection in embedded code.
- Function length is a readability signal, not a hard line-count rule.
- Do not remove license notices, hardware errata explanations or timing invariants.
