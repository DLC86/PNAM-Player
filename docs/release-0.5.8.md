# PNAM Player 0.5.8

- Fixed the macOS deployment target: universal VST3, AU and Standalone builds now target macOS 12 Monterey or later, instead of inadvertently requiring macOS 15.
- Replaced floating-point filename formatting that required macOS 13.3 with a portable, locale-independent float32 round-trip implementation. No audio processing changes.
- Added build-time checks for macOS API availability and both Mach-O architecture deployment targets.

The Windows and Linux packages are rebuilt with the new version. The macOS packages remain unsigned/notarized as described in the README.
