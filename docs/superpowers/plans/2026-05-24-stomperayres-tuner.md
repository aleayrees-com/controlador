# StomperAYRES Tuner Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Add a functional guitar tuner mode to the StomperAYRES Foot Display and add a firmware MIDI command that can mute Ableton while the tuner is active.

**Architecture:** The display reads real guitar audio from the notebook audio interface using Web Audio and computes note/cents in browser JavaScript. The Arduino remains a MIDI controller and only emits a dedicated tuner toggle command. Ableton must map that command to a Utility/Rack mute before the guitar plugin chain.

**Tech Stack:** Single-file HTML/CSS/JS display, small browser-compatible `tuner-core.js`, Node built-in test runner for pure pitch/note logic, Arduino `.h` firmware files.

---

### Task 1: Tuner Core

**Files:**
- Create: `tuner-core.js`
- Create: `tests/tuner-core.test.mjs`

- [ ] Write tests for note detection, cents calculation, and autocorrelation pitch detection.
- [ ] Run `node --test tests/tuner-core.test.mjs` and verify the tests fail because `tuner-core.js` does not exist.
- [ ] Implement `tuner-core.js` with browser globals plus CommonJS export support.
- [ ] Run `node --test tests/tuner-core.test.mjs` and verify tests pass.

### Task 2: Display Tuner Mode

**Files:**
- Create: `StomperAYRES_Foot_Display_TUNER_PREVIEW_v1.html`
- Modify by copy-and-surgical-edit from: `OpenMIDIStomper_Foot_Display_SINGLE_v1_3.html`

- [ ] Create the preview HTML from the current display.
- [ ] Add a `Tuner` topbar button, audio input selector, tuner overlay, mute indicator, and `tuner-core.js` script.
- [ ] Add Web Audio input capture using `getUserMedia` with echo cancellation, noise suppression, and auto gain disabled.
- [ ] Add MIDI handling for `CC66 CH1` to toggle tuner mode.
- [ ] Keep existing MIDI display behavior intact.

### Task 3: Firmware Tuner Toggle

**Files:**
- Modify: `OpenMIDIStomper_Ale_Performance_v2_3_3Actions/_openMIDIStomper_v2/PerformanceConfig.h`
- Modify: `OpenMIDIStomper_Ale_Performance_v2_3_3Actions/_openMIDIStomper_v2/PerformanceEngine.h`
- Modify: `OpenMIDIStomper_Ale_Performance_v2_3_3Actions/_openMIDIStomper_v2/README_ALE_PERFORMANCE_V2_3_3ACTIONS.md`

- [ ] Add `TUNER_MODE_TARGET = CC66 CH1`.
- [ ] Add Foot 8 double-click detection so a short single click still toggles Preset Mode and double click toggles tuner/mute.
- [ ] Send `CC66 CH1 127` when tuner mode turns on and `CC66 CH1 0` when it turns off.
- [ ] Ensure Panic/Clean turns tuner mode off and sends `CC66 CH1 0`.
- [ ] Document Ableton mute mapping.

### Task 4: Verification

**Files:**
- Read only verification of changed files.

- [ ] Run Node tests.
- [ ] Run syntax checks around the new JS.
- [ ] Open the preview HTML in browser automation and confirm the tuner UI renders.
- [ ] Inspect firmware diff for accidental changes outside tuner behavior.
