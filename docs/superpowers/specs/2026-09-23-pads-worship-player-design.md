# Pads Worship Player Design

## Status

Proposed. This specification captures the agreed user-facing behavior and a recommended implementation direction. Product code must wait until the user reviews and approves this document.

## Intent

Build a small, offline Windows audio player for worship pad MP3s. Friends should be able to use it without Ableton or the original StomperAYRES pedalboard app. The provided Kontakt screenshot is a visual reference for the controls, not a requirement to reproduce Kontakt or copy its labels.

## Evidence and Current Assets

The curated library at `C:\Users\Administrator\Music\DRONES_160kbps` contains 144 MP3 files across 12 pad families, with 12 tone files per family. The optimized library occupies approximately 1.81 GB. The unmodified originals remain in `C:\Users\Administrator\Music\DRONES`.

The repository already has a C++20/JUCE Windows application and build toolchain, but it has no pad playback or four-channel mixer flow. The new player must have its own app target, entry point, UI, and distribution folder; it must not add pad controls to the existing foot-display screen.

The repository currently ignores everything except the native JUCE foot-display project and its shipped executable. The player source must therefore live in a clearly separate `PadsWorshipPlayer` project directory, and the repository allowlist and top-level README must be updated deliberately so the new product remains separate but versioned.

## Product Rules

1. Provide four independent pad channels. Each channel selects one pad family, has its own play/stop control, and has its own volume fader.
2. Allow all four channels to play at once. Starting or stopping one channel must not stop or reset the other three.
3. Provide one global chromatic tone selector. It selects the matching pre-rendered MP3 for every channel; do not pitch-shift audio in real time.
4. On play, each MP3 starts at 0 seconds so its quiet opening fade-in is heard once.
5. At 10 seconds, the player enters the loop region. It plays from 10 seconds to the end, then returns to 10 seconds repeatedly until that channel is stopped. The opening 0-10 seconds must not play again on each loop.
6. A global tone change applies to every channel together. Recommended behavior: switch currently playing channels to the selected tone at the next safe loop point, with a short transition to avoid clicks. Stopped channels use the new tone the next time they start.
7. The app must work offline and find its audio library from its own distribution folder.

## Tone Mapping

Standard file names map to these chromatic notes: `A`, `A#` (`Asus`), `B`, `C`, `C#` (`Csus`), `D`, `D#` (`Dsus`), `E`, `F`, `F#` (`Fsus`), `G`, and `G#` (`Gsus`). `Shimmer Drone` has descriptive filenames; its twelve assets must be mapped by the note suffix in the filename rather than filename order.

## Approaches Considered

### A. Separate JUCE native player target (recommended)

Add an independent player target using the repository's existing JUCE dependency and Windows build setup. A streaming audio source can mix four MP3s, apply channel faders, and implement a per-source loop point at 10 seconds without loading all 144 files into memory. Keep the app code small and distribute the curated media as a sibling `Pads` folder inside a portable archive.

### B. Electron player

Reuse the existing Electron dependency and UI tooling. This is convenient for web-style controls, but the audio loop point and low-gap switching need a native or carefully managed audio engine, and the packaged runtime adds size without solving playback by itself.

### C. Browser-only HTML player

This keeps application code tiny and is easy to open, but local-file restrictions and precise multi-channel looping from an offset make reliable use and sharing less predictable.

The recommended path is A because this is a live audio mixer with four simultaneous streams and a non-zero loop start.

## Audio and Distribution

Use the 160 kbps-curated MP3 copies. Keep the executable and audio assets as separate files in one portable folder, then distribute that folder as a ZIP. The executable can be small; the full archive will still be about 1.81 GB because it includes all curated audio. MP3 compression means ZIP is not expected to reduce the audio payload much further.

The audio engine must stream only the four selected MP3s and mix them to the Windows output device. Channel gain is applied independently before summing. The global tone selector resolves each active family to the corresponding tone file.

## Acceptance Criteria

- The standalone player launches without Ableton or a network connection.
- The library scan exposes the 12 pad families and the twelve chromatic tones for each family.
- Four channels can play simultaneously with independent play/stop and volume controls.
- Every channel plays seconds 0-10 once, loops seconds 10-to-end, and stops only when explicitly stopped or the app closes.
- The global key change affects all four channels as one operation and never restarts the quiet opening fade-in.
- Looping has no intentional pause at the wrap point. Real assets must be auditioned at the 10-second and end-to-10-second boundaries; add a short crossfade only if the source material clicks at that boundary.
- The portable archive includes the executable and all 144 curated MP3s, preserves the family folders, and can be moved to another Windows machine.

## Open Assumptions for Review

- The four faders correspond to four independently selectable pad families.
- Ten seconds is the correct loop-start point for every MP3 in the curated library.
- The initial global tone defaults to `C`; the user can change it before playback.
- Changing tone while playing switches all active channels at their next loop boundary; this timing should be confirmed before implementation.
- The project belongs in a separate `PadsWorshipPlayer` directory within this workspace repository, with its own app target and release bundle.

## Out of Scope

MIDI control, Ableton integration, live pitch-shifting, recording, user-added libraries, online downloads, and changing or deleting the original MP3s.
