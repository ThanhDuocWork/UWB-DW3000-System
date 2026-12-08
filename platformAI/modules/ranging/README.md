# Ranging

Start with components/ranging, tests/ranging_math_test.cpp and tests/ranging_protocol_test.cpp. Distinguish frame decoding, exchange state and distance calculation.

Keep timestamp domains and units explicit. For rejected measurements, inspect sequence, intervals, time of flight and validity before changing calibration. Host vectors verify math; a distance claim needs an actual exchange between the intended Tag and Anchor.
