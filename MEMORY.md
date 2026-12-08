<!-- Maintenance baseline for the Grabber Capture Fix module. -->
# Grabber Capture Fix

- GitHub Latest is [v0.1.0](https://github.com/LostPatrol/GrabberCaptureFix/releases/tag/v0.1.0) at `b94aa6425738569a97f272178efac526b650bdaa`. The single ZIP has SHA-256 `E449E312B5723EC55E8A6A91B822A8AE5CE311C867793CCAEAE5472C4278A432` and matches `dist/GrabberCaptureFix-0.1.0.zip`. Build with `scripts/Build.ps1`, x64 MSVC, and the neighboring Enemy Wave Indicator checkout pinned in `docs/build.md`.
- `src/GrabberBindings.h` is the audited `27111607` profile. It checks native entries, the relevant direct callers, and reflected offsets before enabling the linked detours. `verify-bindings.exe` checks the same profile offline.
- `src/main.cpp` uses one stock inventory hide contribution per recognized Mactera capture. The exact stock FP and TP grab-clip notifications yield to this owner. Release and state exit settle the same contribution via the normal inventory path. Capture-source and state timing, pending fire, and matching root attachment are handled locally. The authoritative instance also checks late start RPCs and leftover grab attachments.
- The release path is covered by an isolated solo fixture and offline lifecycle checks. Full multiplayer replication, sustained fire reproduction, and the previously reported fault after a successful revive are outside the verified baseline.
