# DK2 1.13 local port

Development build 0.4.1-dev is compiled and passes native tests plus offline loader initialization against the installed 1.13 EXE/PDB and the saved 1.12 copy. Rendering and timer behavior still need an in-game test on 1.13.

Used the handover projection helper and heading fallback, while preserving the local trigger, wave size and repeat labels and their settings. The live PDB confirms that GameServer inherits GameCommon's 12,000-slot entity pool. Validated trigger, waypoint, camera and ImGui layouts against the local PDB. The 1.13 UpdateCamera RVA is 0x1920e0 on this installation. Direct disassembly checks confirm the menu receiver, draw-list indexing and line/polyline argument layouts. The 1.13 font uses CalcTextSizeA and RenderChar because RenderText has no callable ImFont symbol in the local PDB. Loaded map identity and the MAP_LOADED event replace filename reads for the native renderer.

The earlier handover follows for historical reference.

# DK2 1.13 port handover

Status: preparation only, NOT a runnable 1.13 port. Main and published artifacts unchanged. Base: f2c102dbbf81260cabe9c1246573278b63b652cf (0.3.1-dev). This branch deliberately rejects non-112 builds and retains gameVersion 112 in the manifest and mod.xml until the native audit is complete.

## Established facts
- DK2 1.13 + Modloader 2.0.1/2.0.2 use API 3; matching PDB was restored by the game update on November 28.
- See QOL Tweaks main at 9b8eec8afcc8b65db0b2106fb751806b47ee4ff3, selected_trooper_name/native_plugin.c and modloader_ports/cursor_hotkeys.c. The user confirmed the relevant existing QOL functionality in game.
- QOL 1.13 verified candidate facts: GameClient::m_viewport 0x107584 (112: 0x10755c); GameClient::m_camera 0x107294; Camera::m_matView 48; Camera::m_matProjection 180 (112:176); GameCommon::m_entityPool 744; client pool capacity 12000; g_pGameClient RVA 0x1038c40; GameClient::UpdateCamera RVA 0x187c20. Recheck against the exact local EXE/PDB before relying on them. The 12000 client capacity does not prove the server capacity.
- QOL found that the named 1.13 map-to-screen conversion is not equivalent to the old pixel conversion. Use the world-camera matrix projection approach, verify viewport origin, scaling and Y inversion on the actual reinforcement overlay.
- ImGui::Separator replaces SeparatorEx in 1.13; fallback in shared heading prepared.
- Native code only reads game data and submits drawing. Retain marker grouping, conservative unknown countdown handling, settings identity and coexistence checks.

## Prepared changes
- Replace duplicated type RVAs with initialized symbol identities, retaining 112 exact-RVA checks.
- Parameterize entity pool offset and capacity with 112 defaults; bound traversal to allocated capacity.
- Add pure world-camera projection helper and fixture tests; not connected to 112 rendering or activated for 113.
- Add synthetic high-index pool fixture, and check that 113 initialization is rejected without installing hooks or registering settings.
- No tests or DLL compilation performed remotely.

## Local PDB audit (mandatory before enabling 113)
Use matching developer SDK symtest --find / --type and disassembly; validate real field names and types rather than guessing. See upstream docs/for-agents/symbols.md and cookbook.md. Resolve globals by symbol name when available, preserving the address-of-global vs dereference distinction. Preserve old 112 branches where practical.

| Area | 112 assumptions to verify/replace |
|---|---|
| active_map (overlay.c) | client global RVA 0xff0ea8; GameClient state offset 0x7e208, value 8; map ptr at +0x28 and map path ptr +0 |
| server globals | server slot RVA 0xff2838; time +8; map +0x28; verify g_pGameServer, GameCommon::m_gameTime, entity pool offset/type/size and actual server capacity |
| entity identity | entity GetType vtable slot +8; template GetType slot +0; Trigger_Server, Waypoints_Server, Human_Template GetType symbols and ABI |
| discovery targets | entity target list pointer +0x58, count +0x60; target IDs 32-bit; origin +0x6c |
| spawn fields | trigger templates +0x120 (6 pointers), quantities +0x150 (6 ints), human template faction/type +0x100, hostile value 1 |
| route geometry | route point pointer +0x168, count +0x170; detail pointer +0x180, count +0x188; detail radius +8; verify point and detail element layouts |
| live_source | entity ID +0x10, position +0x6c; trigger flags +0x118, repeat +0x174, limit +0x178, enabled +0x18c, scheduled +0x1b8, repeat deadline +0x1bc, finished +0x200, fired +0x204; verify semantics and time units from Trigger_Server code |
| menu gate | GUI slot RVA 0xfe71a8; GameGUI::IsAnyMenuOpened signature and behaviour; consider SDK IsGameMenuOpen only after confirming equivalent pause behaviour |
| ImGui | Render, GetViewportDrawList, ImDrawList::AddPolyline, AddLine, ImFont::RenderText: confirm symbols and signatures/ABI; context slot RVA 0xff2d48, frame +0x3da8, rendered +0x3db0, viewport count +0x4028, pointer +0x4030, viewport position/size +4, draw list shared data +0x38, font +8; check fields/structs via PDB and disassembly |
| projection | verify 1.13 matrix offsets above and MarkerProjection viewport layout; integrate marker_project_world into marker_screen with bottom-origin pixels converted to ImGui coordinates; verify actual viewport/scaling and clipping |

Prefer validated runtime symbol resolution to deriving unrelated addresses from a single function. Use explicit version profiles for fields lacking reliable names. Reject unsupported builds before hook installation. Do not copy client capacity into server profile without verifying it. No speculative field reads or native calls on 113.

## Finish, build, deploy
1. Inspect local status; preserve existing local work; fetch this branch and review diff.
2. Complete layout audit and 113 profile; retain 112 behavior and add tests for the audited 113 layouts, especially live countdowns and frame/menu gating.
3. Enable 113 only when all required bindings and layouts are confirmed. Update native manifest version and mod.xml gameVersion to 113 (or project-standard dual-version packaging), README and development version consistently. Never publish from this prep branch.
4. Use existing build.ps1 with Zig; run native tests and offline symtest (-GameFolder and -Symtest). Address warnings as errors.
5. Deploy via existing Work project maintenance/deploy.ps1 -Module ReinforcementOverlay. Keep DLL filename and Rake5000.Settings.ReinforcementOverlay interface unchanged. Ensure Gameplay Tweaks is the version without embedded overlay.
6. In-game test known reinforcement mission: initial markers, grouped markers, countdown and repeat waves, completed sources, unavailable timers, tactical pause vs Escape, zoom/pan, resolution changes, restart same map, leaving mission, settings persistence. Check for duplicate overlays and crashes. Compare with last confirmed 112 build.
7. Only mark port complete after in-game confirmation. Report actual version, commit and results.

