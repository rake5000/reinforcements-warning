# Reinforcements Warning compatibility regression requirements

Authoritative baseline: recovered local 0.4.1-dev, commit 51d9fd2ca0eefb44177aae03904ce1c9d3a347e8. The earlier preparation branch is superseded as behavioral source. The recovered handover reports successful native tests and 112/113 offline initialization, not completed in-game testing. Preserve the recovered features without adding gameplay behavior.

## Discovery and lifecycle
- Read loaded mission directly from local server entities, no static map whitelist or Python scanner. Identify positive hostile template counts, reverse links from any entity, matching waypoint IDs, deduplicate a source within each marker and bound all traversal to actual pool capacity. 112 uses 8000, 113/114 use the PDB-established 12000. Reject out-of-range target IDs and invalid/nonfinite geometry.
- Preserve grouping at identical coordinates and radius, or within 1.5 m for point markers. Normalize default 1.2 m radius and near-0.1 Y as in recovered source. Native diamonds remain diamonds even for nondefault radius; do not restore historical Win32 rings.
- Loaded client map pointer identity, not filename; reset on changed/departed map and MAP_LOADED including same-map restart. Retry when server/map unavailable. Keep unknown/mismatched source conservative rather than fabricate an exact countdown.

## Live waves and labels
- Match trigger identity, entity ID and original X/Z tolerance before interpreting state. Preserve scheduled first wave, repeat deadline, finished latch, enabled/disabled, finite repeat limits and fired counters; only remove conclusively exhausted nonreferenced, non-exempt sources.
- Preserve milliseconds until display, earliest exact pending deadline within a group (not earliest rounded second), ceiling seconds and one-day bound. Wave size and repeat text must come from the same selected source, not sum grouped sources.
- Preserve unscheduled labels Pending, On combat, On rescue, On entry, On start, On signal, Multiple triggers, including referenced disabled source and mixed-status rules. Unknown sources do not invent countdowns, sizes or repeat intervals.
- Preserve configured positive hostile wave counts, singular/plural, UTF-8 middle-dot separator, separate repeat line (One wave or Repeats every ...s), no arbitrary count for mixed unscheduled sources. Countdown and wave size independently toggle; status text remains available when unscheduled.

## Rendering and settings
- Read-only game state; draw before ImGui::Render consumes background list; once per eligible frame, clip off-screen markers, keep red diamond/exclamation and shadowed labels. 112 uses legacy map projection and RenderText; modern path uses audited world-camera matrix projection, full viewport Y inversion, CalcTextSizeA/RenderChar with UTF-8 conversion and measured glyph advances. Preserve pan, zoom, resolution and nonzero viewport origin.
- Preserve Escape-menu suppression and tactical-pause visibility. Preserve settings.ini Overlay keys Enabled=true, ShowCountdown=true, ShowWaveSize=true, ShowRepeat=false, immediate updates, persistence and reset. Keep all four options in loader and shared QOL settings; Rake5000.Settings.ReinforcementOverlay identity unchanged.
- Reject legacy addon64 and Gameplay Tweaks with embedded overlay. Preserve mod identity, filename and Workshop ID; do not edit shared deployment scripts.

## Acceptance
- Exact archived image/PDB identities, named symbols, field layouts, server capacity and vtables; compare audited 113 and 114 native implementation and ABI. Reject unsupported/mismatched layouts before registration or hooks. Compile exact source with Zig 0.16.0 and all regression tests, verify Modloader 2.0.2 symtest on 112, 113 and 114 separately. Package only when 114 and the retained compatibility paths pass and native comparison is accepted; include exact source SHA and DLL SHA256.
- In-game test on known reinforcement mission: initial and grouped markers, all applicable status labels, first/repeat wave timers, selected-wave size/repeat consistency, disabled/completed sources, unknown timers, every toggle and reset/persistence, tactical pause vs Escape, viewport/camera changes, same-map restart and departure, no duplicate overlay alongside compatible Gameplay Tweaks, no crashes. In-game verification is still required.
