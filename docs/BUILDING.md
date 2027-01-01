# Building from source

Needed: Linux, Python 3, CMake, Ninja, LLVM tools, FFmpeg, `unsquashfs`, and a PS5 kit with static Mesa RADV (see `PS5-KIT-NOTICE.md`). One file needs almost 4 GB of memory, so the large step runs one job at a time. A full build takes more than an hour.

1. Download TriAevum's official Linux AppImage, version v0.8.0-beta.2 (Echoes of Time), from its release page.
2. Take the translated source out of it. This does not run the AppImage:
   ```
   bash scripts/extract-release.sh TriAevum.AppImage pkg title-src
   ```
3. Build. No dump is needed for this step:
   ```
   PS5_KIT=/opt/ps5-sdk bash scripts/build-release-oot3d.sh title-src
   ```
The app is then in `out/PPSA83151`, and `build/runtime/product/TriAevum.pie` is the file for reading crash addresses.

## Setup for Windows
On Windows, with Python, PyQt6 and PyInstaller: `setup\build-windows.cmd PYTHON.exe`. It runs the tests, builds the program and checks it.

## Other scripts
| Script | Use |
|---|---|
| `scripts/package.py` | Makes the app folder. Raise `contentVersion` there for every release. |
| `scripts/read-report.py` | Reads a player's problem report |
| `scripts/symbolize.py` | Turns crash addresses into function names |

`ps5-changes.patch` holds every change to TriAevum's existing files; new files are not in it.
