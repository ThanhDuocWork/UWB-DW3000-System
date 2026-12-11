# DW3000 driver

Start with components/drivers/dw3000. Keep register access and chip sequencing here; keep distance calculation in ranging.

When diagnosing RX, distinguish SPI identity, radio initialization, receiver enable, preamble detection and valid frame reception. Use register evidence from the same run. Preserve 40-bit timestamp semantics across wraparound; do not substitute console timestamps for radio timestamps.
