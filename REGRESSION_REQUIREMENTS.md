# Reinforcements Warning compatibility regression requirements

Status: 1.14 port in progress. Baseline is the GitHub preparation commit 124dbd7d8df913d27a42057bd18de0671b40bd34, seven commits ahead of main. It is not a runnable 1.13 port. A possibly newer local-only implementation remains unverified. Keep the 112 restriction until the native audit is complete.

## Discovery and grouping
- Use live local-server entity discovery, not a static map whitelist or the historical external scanner. Find spawn triggers with positive quantities of hostile human templates; distinguish trigger, waypoint and template identities. Resolve valid waypoint target IDs within the actual allocated server entity pool, including high indices. Client capacity is not proof of server capacity.
- Preserve reverse links from any entity, source deduplication by ID within a group, equal-radius grouping at identical positions and grouping of point markers within 1.5 m. Normalize waypoint Y=0.1 to zero and default 1.2 m radius to point-marker semantics. Reject nonfinite or negative geometry; bound source and marker arrays and target-list traversal.
- Preserve the native diamond/exclamation marker for both point and nondefault-radius entries (the old non-native Win32 overlay had rings, but the current native fixture explicitly checks the same diamond for both). Do not reintroduce the old scanner or rings merely because historic files contain them.
- Unresolved trigger routes must not fabricate locations. Retry discovery on unavailable server/map state; reset discovery on mission departure, change, and MAP_LOADED including same-map restarts.

## Live source semantics
- Match pool ID, trigger identity, entity ID and original X/Z within the existing tolerance before interpreting state. Unknown/unreadable/mismatched sources remain potential markers, not fabricated timers.
- Show a nonnegative countdown only from a supported enabled scheduled time or established repeat deadline; round milliseconds upward to seconds and preserve the existing one-day bound. Group labels show the earliest available pending timer. An unavailable timer displays no label.
- Preserve first-wave, repeat, finished latch, finite limit, disabled and fired-state behavior. A nonreferenced, non-exempt source that fired and is conclusively exhausted may disappear; referenced or uncertain sources remain conservative. Check semantics from the native code before translating fields.

## Rendering and lifecycle
- Overlay is read-only with respect to game mechanics. Draw in the ImGui viewport background list before render consumes it, once per eligible frame; never submit on an already-rendered frame. Respect display enablement and Escape-menu gating while preserving tactical-pause visibility.
- Preserve marker shape, colors, shadow and countdown text, clipping, one projection per icon, correct camera pan/zoom, viewport origin, Y inversion, resolution and scaling. Reject invalid/behind-camera projections where applicable.
- Clear stale markers on leaving or restarting a mission. Preserve settings.ini Overlay/Enabled default, immediate changes, reset and persistence, header and bool option, and Rake5000.Settings.ReinforcementOverlay interface.
- Retain coexistence rejection for legacy addon64 and Gameplay Tweaks with embedded overlay. Preserve DLL filename, mod identity and Workshop ID. Do not modify Gameplay Tweaks.

## Native validation and release gates
- Verify exact game EXE/PDB identities, required symbols, field layouts/types, vtable contracts, time semantics, ABI and render lifecycle. Resolve named symbols where reliable and use explicit build-specific guards. Reject unsupported builds before registering settings or installing hooks. Never infer unrelated offsets by a shared relocation delta.
- Existing native tests cover synthetic discovery, grouping, reverse links, high-index bounds, projection, clipping, settings, same-map reset, first/repeat timers, completion, unknown state and menu gating. Extend to 1.14 layout fixtures and guard failures without side effects. Preserve legacy fixtures; report older-version outcomes separately.
- Build exact source SHA with Zig 0.16.0 and run all native tests. Verify actual 1.14 guards, Modloader 2.0.2 offline initialization and exact ready marker. Package only the exact validated DLL with source SHA and SHA-256 after all gates pass.
- In-game (user): known reinforcement mission, initial/hostile/grouped markers, available and unknown countdowns, repeat/completed/disabled sources, tactical pause vs Escape, zoom/pan, resolution changes, restart same map, leave/reenter, toggle/reset/persistence, coexistence with Gameplay Tweaks without embedded overlay, no duplicate markers or crashes. Offline success is not gameplay success.
