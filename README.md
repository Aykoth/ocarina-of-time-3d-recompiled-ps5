# Zelda: Ocarina of Time 3D Recompiled for PS5

An unofficial PS5 port of Ocarina of Time 3D, based on [TriAevum](https://github.com/coccofresco/TriAevum) by coccofresco (its PC version of this game is called Echoes of Time).

**No game files are included.** You need your own American or European copy of the game, dumped and decrypted by you.

> Version 0.9.0. It has been tried on one PS5 with the American version: the start of the game, and parts of a finished save. It has not been played from start to end. Keep a copy of your saves.

## What it does
- The recompiled game runs natively on the PS5, in 1080p, on one screen. Master Quest is included, as in the original.
- DualSense controls, with matching button pictures in the game and its menus.
- The right stick moves the camera.
- Fixes made for this port: wrong pictures when changing menu pages, unfinished fades around the file screen, and flickering water.
- "Return to title screen" and optional cheats in the R3 menu. Cheats are off unless you turn them on.
- Works with the two optional packs TriAevumForge can add on your PC: HD menus and HUD, and a new Link model. They are not in our files.

## Controls
| Button | Action |
|---|---|
| Left stick | Move |
| Right stick | Camera |
| Cross | Action: talk, open, roll, dive (the screen shows which) |
| Circle | Sword; put away or cancel |
| L1 | Target |
| R1 | Shield |
| Square, Triangle, R2, L2 | The four item slots |
| D-pad up | Look around |
| D-pad down | Ocarina |
| D-pad left / right | As an adult: Iron Boots and Hover Boots |
| Options | Items, map and gear |
| R3 | Menu (settings, cheats, report a problem, return to title) |
| L3 + R3 | Graphics settings |

## What you need
- A PS5 that can run homebrew, with an FTP server.
- A Windows PC.
- Your own decrypted American or European Ocarina of Time 3D dump (.3ds or .cci).
- About 2 GB free on the PS5 for the game files, plus about 350 MB for the app.

## Install
1. Download `Ocarina-of-Time-3D-Recompiled-PS5-v0.9.0.zip`, extract it and copy the `PPSA83151` folder to `/data/homebrew` on the PS5.
2. On your PC, run `Ocarina-of-Time-3D-Recompiled-PS5-Setup-v0.9.0.exe`. Windows may say the publisher is unknown, because the program is not signed. Compare its SHA-256 with `SHA256SUMS.txt`.
3. In the Setup window, download the official TriAevum package, extract it and run TriAevumForge. Choose your dump, and the optional packs if you want them, and wait until it says the game is ready.
4. Back in Setup, choose that folder, enter your PS5's address and press **Send to the PS5**. Keep the game closed meanwhile.
5. Start the game.

Setup only reads your TriAevum folder. It never replaces saves or settings that are already on the PS5. If it is interrupted, run it again: finished files are kept.

## Report a problem
Something looked wrong? Within a minute, press R3 and choose **Game > Report a problem**. The last minute of play is saved to a file in `/data/triaevum/oot3d/reports` on the PS5. If the game froze or closed by itself, start it again and a `crash-...txt` file is there.

Copy the newest file from the PS5 and attach it in [Issues](https://github.com/Aykoth/ocarina-of-time-3d-recompiled-ps5/issues/new/choose), with a few words about what you saw. A photo or short video helps too. The file holds the game's log and settings, the buttons pressed, your items and where Link was. It has no name, account or network address.

## Documentation
Fixes, build steps, build history and how the port works: [docs](docs/README.md).

## Known limits
- The European version is accepted by TriAevum and uses the same game code, but it has not been tried on a PS5 yet. Japanese and other versions do not work.
- TriAevum's tall grass is switched off, because it makes the game slow on the PS5.
- iMMERSE MXAO, an effect in TriAevum's PC version, is not included: its author's permission covers TriAevum only.
- Setup prepares the files on Windows only.

## Credits
**Based on TriAevum (Echoes of Time) by coccofresco**: https://github.com/coccofresco/TriAevum
With contributions to TriAevum by 999sian, Pablo Souza, OTPR26 (Ocarina ReTuned) and WINDROID-EMU.
**PS5 port:** Aykoth, with AI-assisted development (Claude).
**Original game:** Nintendo and Grezzo.

Interface and game improvements:
- SingleScreen / TopScreen: M-1 (rlgcarrot), with free-camera work by RobertoNessy and tristangnl, and HD textures by HenrikoMagnifico. The SingleScreen HD font is not in our files; it comes with TriAevum's official package.
- Ocarina Reframed (design of the file screen): OTPR26
- Optional, not in our files: OoT3D Vanilla UI/HUD by chubbycubby, with HenrikoMagnifico and M-1; Vanilla+ Link Remodel and HD Item Models by HugAMuffin, tested by Fado, M-1 and seiunsky_1084, made with Jameriquiah's CMB-Exporter. Both are CC BY-NC-ND 4.0.

Technology:
- Azahar and Citra contributors; nihstro
- Ship of Harkinian (HarbourMasters) and libultraship (kenix3)
- NVIDIA NRI; AMD FidelityFX; Intel XeGTAO; Godot Engine contact shadows; SMAA (Jorge Jimenez, Jose I. Echevarria and co-authors)
- Dusklight (TwilitRealm) and Aurora (Luke Street): controller design
- SDL and SDL_GameControllerDB; Zstandard (Meta); shaderc (Google); nlohmann/json (Niels Lohmann); Dear ImGui (Omar Cornut); Fira Sans (Mozilla, Telefonica)

PS5 tools:
- ps5-payload-sdk: John Törnblom and contributors
- PS5 kit: Cloudiny, built from PS5_Longshot, PS5_Vulkan and PS5_Mesa
- Mesa RADV: the Mesa contributors
- SDL for PS5: the ps5-payload-dev contributors


## Source and licence
GPL-3.0-or-later for the port; every component keeps its own licence (`LICENSES` and `THIRD_PARTY_NOTICES.md`). The source here leaves out the parts this project may not pass on: the iMMERSE module and the SingleScreen files. Build steps are in `scripts/build-release-oot3d.sh`; the translated game code comes from TriAevum's own release package.

This is a free fan project, not affiliated with or endorsed by Nintendo, Grezzo, Sony or TriAevum. Made with AI assistance.
