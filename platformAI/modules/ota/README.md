# Firmware update

Start with OTA/firmware_update, OTA/boot_swap, OTA/partitions.boot_swap.csv and OTA/tests. Check the agreed Pi/MCU contract version before changing wire behavior.

- Confirm project, role, variant and partition layout before proposing a flash command. Do not erase a journal as a shortcut around a failed preflight.
- Separate download, image verification, swap request, trial boot and confirmation. Evidence at one step is not proof of the next.
- On Anchor, UART0 carries console diagnostics and UART2 carries Pi protocol frames. Disable PI_UART_DIAG when verifying request/response: unsolicited probe frames can mimic a valid reply.
- For board tests record starting state, command, response and resulting state. Do not infer peer reception from an MCU driver write.
