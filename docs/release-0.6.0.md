# PNAM Player 0.6.0 — draft preview

Experimental shared A2 inference backend with planar histories and time-lane SIMD.
- AVX2/FMA, AVX, SSE2 and AArch64 NEON; portable scalar fallback.
- Direct residual writes, vectorized head and padded vector tails.
- Existing HyperA2/FiLMA2 weight smoothing and Full/Lite behavior retained.
- Constant-input prewarm and mirrored circular histories.
- Set NAM_DISABLE_A2_PLANAR=1 before launching the host to compare against the previous backend.

Core: e1378ef45458aba1f1df73357fee8df2be9e198f. The implementation adapts MIT-licensed techniques from TONE3000 nam-a2-engine.

This is an unpublished validation draft. No performance gain is asserted before same-model benchmarks and CI parity tests are complete.

## ARM-specific kernels

- Raspberry Pi 4 / Cortex-A72: dedicated NEON lane-FMA convolution and smaller time tiles (tuning candidate).
- Raspberry Pi 5 / Cortex-A76: pipelined eight-frame A2 Full assembly tap loop, including the delta convolution during weight ramps; Lite retains generic NEON.
- Homogeneous Linux ARM CPU detection at model construction; generic NEON fallback for unknown or heterogeneous CPUs and unsupported assembly compilers use intrinsics.
- NAM_A2_PLANAR_ISA=neon, a72 or a76 selects a diagnostic schedule on AArch64.

Physical-board performance and callback latency are not yet established. These drafts are for validation, not a claim of a measured speedup.

- Incremental planar history mirroring: copy only modified real samples, eliminating redundant full-mirror copies (especially small callbacks with large preallocated buffers).
