# StomperAYRES JUCE Native Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a native JUCE/C++ replacement for the Electron StomperAYRES Foot Display with lower RAM/GPU usage.

**Architecture:** Keep the Electron app intact and create `StomperAYRES_JUCE/` as a separate CMake/JUCE app. Core behavior lives in small testable C++ units, while JUCE handles native UI, MIDI input, audio input for tuner, and UDP bridge.

**Tech Stack:** JUCE 8.0.12, C++20, CMake, Ninja, MSVC Build Tools 2026.

---

### Task 1: Core Contracts And Tests

**Files:**
- Create: `StomperAYRES_JUCE/CMakeLists.txt`
- Create: `StomperAYRES_JUCE/src/AppConfig.h`
- Create: `StomperAYRES_JUCE/src/AppConfig.cpp`
- Create: `StomperAYRES_JUCE/src/TapTempo.h`
- Create: `StomperAYRES_JUCE/src/TapTempo.cpp`
- Create: `StomperAYRES_JUCE/src/AbletonBridgePacket.h`
- Create: `StomperAYRES_JUCE/src/AbletonBridgePacket.cpp`
- Create: `StomperAYRES_JUCE/src/TunerCore.h`
- Create: `StomperAYRES_JUCE/src/TunerCore.cpp`
- Create: `StomperAYRES_JUCE/tests/TestMain.cpp`

- [ ] Write tests for foot map, tap BPM, Ableton UDP packet parsing, and tuner note/pitch detection.
- [ ] Run the test target and confirm it fails until implementation exists.
- [ ] Implement the smallest core classes that pass.

### Task 2: Native JUCE App Shell

**Files:**
- Create: `StomperAYRES_JUCE/src/Main.cpp`
- Create: `StomperAYRES_JUCE/src/MainComponent.h`
- Create: `StomperAYRES_JUCE/src/MainComponent.cpp`

- [ ] Add a native window titled `StomperAYRES Foot Display`.
- [ ] Paint the 4x2 foot layout with order `5 6 7 8 / 1 2 3 4`.
- [ ] Render topbar, BPM, MIDI status, Ableton status, tuner/reset/fullscreen controls.

### Task 3: Native Integrations

**Files:**
- Modify: `StomperAYRES_JUCE/src/MainComponent.h`
- Modify: `StomperAYRES_JUCE/src/MainComponent.cpp`

- [ ] Add JUCE MIDI input auto-connect using preferred name `StomperAYRES`.
- [ ] Add UDP listener on `127.0.0.1:49152`.
- [ ] Add JUCE audio input and tuner state updates.
- [ ] Make tap tempo continue pulsing after manual tap.

### Task 4: Build And Ship

**Files:**
- Create: `StomperAYRES_JUCE/build-release.bat`

- [ ] Build with VS Build Tools CMake/Ninja.
- [ ] Run core tests.
- [ ] Locate the generated `.exe`.
- [ ] Report expected resource savings versus Electron.
