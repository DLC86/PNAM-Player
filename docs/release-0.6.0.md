# PNAM Player 0.6.0 — draft preview

Experimental shared A2 inference backend with planar histories and time-lane SIMD.
- AVX2/FMA, AVX, SSE2 and AArch64 NEON; portable scalar fallback.
- Direct residual writes, vectorized head and padded vector tails.
- Existing HyperA2/FiLMA2 weight smoothing and Full/Lite behavior retained.
- Constant-input prewarm and mirrored circular histories.
- Set NAM_DISABLE_A2_PLANAR=1 before launching the host to compare against the previous backend.

Core: 19df4d0067407d2ab6664fab169b8db00a841122. The implementation adapts MIT-licensed techniques from TONE3000 nam-a2-engine.

This is an unpublished validation draft. No performance gain is asserted before same-model benchmarks and CI parity tests are complete.
