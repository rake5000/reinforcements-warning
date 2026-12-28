# Rake5000 Reinforcements Warning

Open **RW** in the mission pause menu to change the same settings available in Modloader.

A native Door Kickers 2 Modloader plugin that displays hostile reinforcement entry markers and available live countdowns. The plugin reads the loaded mission directly and requires no Python installation. Version 0.4.11 supports Door Kickers 2 1.16 and targets Modloader API 3; version 0.4.6 introduced 1.15 support. The DLL retains 1.12 and 1.13 compatibility paths and separate exact descriptors for both 1.14 builds (114-A and 114-B). The 0.4.3-dev baseline passed offline validation on all four archived EXE/PDB pairs, and the maintainer confirmed the 114-B installation works in game on 2026-12-02. The maintainer confirmed 0.4.4-dev works in game. Version 0.4.4 adds a trigger-label option and enables repeat details by default. See PORTING_114.md and REGRESSION_REQUIREMENTS.md. When used with Gameplay Tweaks, use a version without the old embedded overlay.

On Windows, run `./build.ps1` from PowerShell with Zig on PATH, or pass `-Zig` with the executable path. The script runs the native tests and produces `build/Rake5000ReinforcementOverlay.dll`. Pass `-GameFolder` and the path to the Modloader SDK's `symtest.exe` via `-Symtest` for offline loader validation. The bundled Modloader SDK header carries its MIT notice in enemy_autopause/sdk/LICENSE.

The local development workspace stages the DLL and `mod.xml` through `maintenance/deploy.ps1 -Module ReinforcementOverlay`. The plugin filename and settings identity match existing installs.

## Dedicated Spawner support (0.4.5)

DK2 114-B adds discovery of hostile dedicated Spawner targets, using the audited native object library and existing trigger state. Wave size includes one hostile per dedicated Spawner target. The configured rearm delay is not presented as an exact next-arrival countdown; countdown resumes when the trigger schedules its next activation. Earlier builds retain their existing discovery behavior. The maintainer confirmed the 0.4.5-dev local build, regression suite and all six targeted in-game acceptance checks on 114-B on 2026-12-14, including HOUSE PAINTERS and existing Waypoints-based reinforcements. The release changes only the manifest version and documentation; the final release build and separate older-build validation have not been rerun.

## DK2 1.15 support (0.4.6)

Adds the exact Steam build 27417332 descriptor (PE timestamp `0x6b212e63`, image size `0x155d000`) from [pinned static research](https://github.com/rake5000/dk2-symbol-checks/blob/78a6a0254010dd4c62761f8251c925eb8b65a8c9/handover/115/README.md#7-reinforcements-warning). The existing modern type/field checks, matrix projection, glyph renderer, Escape suppression and trigger lifecycle apply unchanged. Dedicated hostile Spawner discovery uses the 115 type and object-library addresses, with the same bounded read-only hash lookup; if its optional bindings or layout differ, ordinary discovery remains available. Settings and package identity are unchanged. The manifest now declares 115. The existing `Native Reinforcement Overlay ready` log is retained and is only emitted after successful initialization. The 0.4.6-dev candidate passed local build, regression and offline initialization checks on 1.15. The maintainer confirmed the in-game result.

## Native marker icon (0.4.10-dev)

Projects the original planar geometry, UV coordinates and metre dimensions of `token_diamond.khm` and `token_diamond_outline.khm` at the native briefing marker heights through the existing ImGui overlay. Uses the stock enemy token and `zone_objective.dds` textures with the original highlight tint. No mission entities or game asset copies are created. Countdown, wave size, trigger and repeat labels remain unchanged. The previous diamond remains available if the game texture or optional image bindings are unavailable.

## Camera-relative marker orientation (0.4.11)

Rotate the original planar marker and outline around their world-space center using the current view matrix's horizontal camera-right axis. This keeps the glyph upright when the camera rotates, including with Tactical Orbit Camera, while retaining native scale, perspective, textures and label placement. No dependency on TOC or change to marker discovery.

## Marker details

An unscheduled wave shows its trigger status, such as On combat, On entry, On rescue, or On signal. Mixed unscheduled sources share a Multiple triggers label. Once a wave is scheduled, the marker uses the earliest exact deadline and shows details from that same source.

Countdown, wave size, trigger labels and repeat behavior are enabled by default. Repeat behavior uses a separate second line. All four options are available on the Modloader page and in the shared QOL mission settings window. The wave size is the number of hostile units configured for a wave. Repeat text describes its configured interval or a single wave per activation.

## License

Rake5000 source, tests, build scripts and original mod files use [PolyForm Noncommercial 1.0.0](PolyForm-Noncommercial-1.0.0.txt). See [LICENSE](LICENSE) for the required copyright notice. The bundled DK2 Modloader SDK header retains its MIT license; third-party code and assets retain their respective licenses.
