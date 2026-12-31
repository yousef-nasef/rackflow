# RackFlow — VST3 Effect Rack Plugin

A Dark Modern serial VST3 Effect Rack plugin (and Standalone app) designed for FL Studio and other VST3 hosts on Windows. Put unlimited VST3 effects inside a single mixer slot with instant search, per-slot Gain/Mix/Mute/Solo/Bypass, latency-compensated Dry/Wet blending, drag-and-drop reordering, and full chain presets.

## Features
- **Unlimited Serial VST3 Rack**: Chain as many VST3 effects as your CPU allows inside one FL Studio mixer slot.
- **Fast Plugin Scanner & Search Browser**:
  - Scans standard Windows VST3 directories plus any custom folders you add.
  - Non-blocking COM-safe scan with live progress bar, Cancel button, and dead-man's pedal crash protection.
  - Instant search by Name, Manufacturer, or Category, plus Favorites and FX-only filtering.
  - Double-click, press `+`, or drag-and-drop straight into any slot position (also supports dropping `.vst3` files from Explorer).
  - Self-hosting protection prevents loading `RackFlow.vst3` inside itself.
- **Per-Slot Studio Controls**:
  - Power/Bypass (`BYP`)
  - Input Gain (`IN`: `-24 dB` to `+24 dB`)
  - Phase-aligned Dry/Wet (`MIX`: `0%` to `100%` with automatic per-slot latency delay compensation)
  - Output Gain (`OUT`: `-24 dB` to `+24 dB`)
  - Mute (`M`) and Solo (`S` — temporarily bypasses non-soloed slots in the serial chain)
  - Pre & Post stereo peak meters
  - Native plugin UI window button (with `GenericAudioProcessorEditor` fallback)
- **Master Controls & Presets**:
  - Automatable Master `BYP`, `IN`, `MIX`, `OUT` + stereo I/O meters + total latency display.
  - Full DAW project state recall (`getStateInformation` / `setStateInformation`) with missing-plugin placeholders.
  - Chain preset manager (`.rfchain` files in `%APPDATA%\RackFlow\Presets`).

## Build
```powershell
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --target RackFlow_VST3 RackFlow_Standalone RackFlowSelfTest -j
```

## Install in FL Studio
Run `install_vst3.bat` (or copy `dist\RackFlow.vst3` to `%LOCALAPPDATA%\Programs\Common\VST3\RackFlow.vst3`), then in FL Studio: **Options -> Manage Plugins -> Find plugins**.
