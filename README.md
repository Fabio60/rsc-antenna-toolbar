# RSC Antenna Toolbar v0.1 DEMO
Standalone Qt6/C++ prototype, no AetherSDR code or hardware network calls. Layout and palette are preliminary, not verified against upstream. A/B, RX/TX, lock, simulated PTT inhibit, station selection, pin and single radio. All antenna names are demo data. No actual interlock validation.

Local Mac build: install Xcode command line tools and Homebrew, then `brew install qt cmake`, `cmake -S . -B build -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"`, `cmake --build build`, `open build/RSCToolbar.app`.

GitHub: upload all files including hidden .github directory to a new repository. Actions workflow builds a DMG for runner architecture only; unsigned, not notarized. Build not yet tested. LIVE integration and window attachment are not implemented.
