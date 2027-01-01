# How the port works

One source tree builds both games: Ocarina of Time 3D and Majora's Mask 3D. Almost everything comes from [TriAevum](https://github.com/coccofresco/TriAevum); this page covers what was added or changed for the PS5.

## The parts
| Part | Where it comes from |
|---|---|
| Game code | TriAevum's tools translate the game's ARM program to C++. We compile that C++ for the PS5 and link it into the app. Nothing is translated or compiled on the console. |
| Renderer | TriAevum's Vulkan renderer (through NVIDIA NRI), running on Mesa's RADV driver, linked statically. |
| Sound, controller, display | SDL 2 with PS5 drivers and a small Vulkan-only video driver (`ps5/sdl`). |
| Game data | Prepared on the player's PC by TriAevumForge from their own dump, then copied to the PS5 by Setup (`setup/`). |

## On the console
Everything except the app is in `/data/triaevum/oot3d` (Ocarina) or `/data/triaevum/mm3d` (Majora). The same folder on `/mnt/ext1`, `/mnt/ext0` or `/mnt/usb0` works too.

| Folder or file | Contents |
|---|---|
| `launch_profile.json` | How to start the game; written by Setup |
| `data/savedata` | Saves. Setup never touches them. Back this folder up. |
| `data/config` | Settings |
| `data/sources`, `data/titles`, `data/shader-seeds` | The prepared game |
| `data/cache`, `mesa-cache` | Made by the game; safe to delete, the next start is slower |
| `logs` | `console.log` and the log of the session before it |
| `reports` | Problem reports and kept crash logs |

## What the PS5 needed
- **Start-up** (`ps5/src/ps5_start.cpp`): finds the data folder, opens the log, checks that C++ exceptions work (the translated game depends on them) and sets the driver options. The console refuses to change the working folder, so every path is absolute.
- **Driver options**: `RADV_DEBUG=nonggc,zerovram` and `RADV_PERFTEST=cswave32,pswave32`, as in other working PS5 ports.
- **Floating point**: the translated code is built with strict rules and without fused multiply-add, so results match the original.
- **Leaving the game**: a normal process exit is refused, so the app asks the system to close it.
- **Picture rate**: the game runs at 30 pictures a second, as on the 3DS. The renderer makes one in-between picture for each, for 60 on screen.
- **Linking** (`ps5/link.py`): checks imports, converts and signs the program.

## Left out on purpose
- **iMMERSE MXAO** by Pascal Gilcher: the author's permission covers TriAevum only.
- **SingleScreen files** by M-1: they come with TriAevum's official package, which Setup downloads from TriAevum's own release page.
- **Tall grass**: TriAevum's interactive grass took 14 to 15 ms of GPU time per picture at its High setting, out of the 16.7 ms available. It is off in both games.
