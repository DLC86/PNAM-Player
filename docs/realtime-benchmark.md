# Realtime benchmark (diagnostic branch only)

Settings: choose Planar or Legacy A2. Model is reloaded asynchronously, with
controls retained; wait until loaded, then Start. The selection applies to
new A2 model construction on the loader thread only. Non-A2 architectures
may ignore it. No hot switching of a live network or process-wide environment
changes. Close/reopen Settings without losing the recording. Stop and copy
the report. The buffer automatically stops at 262,144 callbacks (about 5.8
minutes at 48 kHz / 64 samples). At least 10,000 callbacks are needed for
P99.99; longer tests are preferable.

Record the same model, host, block size, sample rate, stereo/IR settings,
and repeat the same fixed-control and moving-control tests. Switch backend
between recordings. Callback timing includes all plugin processing after
initial buffer checks; neural DSP is the sum of the actual NAM process
calls; model engine includes resampling and conditioning/control/gain work.
Times include scheduling interruptions. Deadline misses measure plugin
callback time vs host block duration, not total DAW load or driver xruns.
The recorder has no audio-thread allocation, logging, sorting or locks of
its own; timestamps and atomic operations add some measurement overhead.
Diagnostic artifacts are separate from draft 0.6.0. No release upload.
