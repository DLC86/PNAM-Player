# PNAM Player 0.6.1

- Model oversampling: OFF, 2x, 4x, 8x, 16x, 32x, available in the main panel.
- Minimum Phase, Linear Phase Short and Linear Phase Long anti-alias filters from the same AudioDSPTools implementation as NAM On Steroids.
- Optional multicore processing (enabled by default) distributes independent native-rate phase models across persistent worker lanes. Serial mode uses the same phase histories.
- Applies to static and parametric models, including HyperA2, FiLMA2, Full/Lite and Favero PNAM v1; retains the control update cadence, linear weight smoothing and output volume extension.
- One setting for both realtime and offline rendering. Host latency compensation, saved-session defaults and async model reloads.
- Added serial/multicore parity, static/parametric parity, moving-control, filter-latency, fractional-rate and all-factor smoke tests.

The draft is experimental until native builds and tests pass. Multicore throughput and real-time deadline behavior require physical-host benchmarks.
