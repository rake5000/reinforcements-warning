# Rake5000 Reinforcements Warning

A native Door Kickers 2 Modloader plugin that displays hostile reinforcement entry markers and available live countdowns. The plugin reads the loaded mission directly and requires no Python installation. It targets Door Kickers 2 game build 112 and Modloader API 3. When used with Gameplay Tweaks, use a version without the old embedded overlay.

On Windows, run `./build.ps1` from PowerShell with Zig on PATH, or pass `-Zig` with the executable path. The script runs the native tests and produces `build/Rake5000ReinforcementOverlay.dll`. Pass `-GameFolder` and the path to the Modloader SDK's `symtest.exe` via `-Symtest` for offline loader validation. The bundled Modloader SDK header carries its MIT notice in enemy_autopause/sdk/LICENSE.

The local development workspace stages the DLL and `mod.xml` through `maintenance/deploy.ps1 -Module ReinforcementOverlay`. The plugin filename and settings identity match existing installs.
