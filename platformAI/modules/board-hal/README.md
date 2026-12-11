# Board and HAL

Start with components/board and components/platform_hal. Own pin mapping, bus setup and hardware access here; keep protocol policy out of the HAL.

Check GPIO numbers against the board revision, not just header positions. Check direction, shared ground and pin conflicts. Verify SPI mode and clock against the active configuration. A successful driver call alone is not board evidence: identify the expected signal or readback.
