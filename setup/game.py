"""What differs between the two games. Each program is built for one of them (game.txt beside it; Majora without)."""
import os, sys
from pathlib import Path

_folder = Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent))
_file = _folder / "game.txt"
NAME = os.environ.get("PS5_SETUP_GAME") or (_file.read_text().strip() if _file.is_file() else "majora")
_RELEASES = "https://github.com/coccofresco/TriAevum/releases/"

_COMMON = ("resources", "data/titles", "data/sources", "data/shader-seeds", "data/cache/water", "data/cache/scene-lights")
GAMES = {
    "majora": dict(
        NAME="Majora's Mask 3D Recompiled", VERSION="0.9.2", APP="Majoras-Mask-3D-Recompiled-PS5-Setup", TITLE="Moonfall Curse",
        RECIPES=("mm3d-eur-local-6eec27b1",), LAUNCH="Moonfall_Curse.launch.json", FOLDER="triaevum/mm3d",
        CODE_SHA256="6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d",
        WANTED="European Majora's Mask 3D (CTR-P-AJRP)", DUMP="European Majora's Mask 3D dump (CTR-P-AJRP)",
        FOLDERS=_COMMON + ("data/prepared",), OPTIONAL_FOLDERS=(), KEEP=("data/config/game_language.json",), EXTRA="",
        TAG="moonfall-curse-v0.5.0-alpha.1", PACKAGE=("Moonfall_Curse-v0.5.0-alpha.1-Windows-x64.zip", 568369897,
                 "7bebaa57ef18284bc5700fd156c036957ab9c0871123b30e1c4606ecea3dd13f")),
    "ocarina": dict(
        NAME="Ocarina of Time 3D Recompiled", VERSION="0.9.0", APP="Ocarina-of-Time-3D-Recompiled-PS5-Setup", TITLE="Echoes of Time",
        RECIPES=("oot3d-usa-input-canonical-eur-ef210566", "oot3d-eur-catalogue-a584b067", "oot3d-eur-project-baseline-16a6b0aa"),
        LAUNCH="Echoes_of_Time.launch.json", FOLDER="triaevum/oot3d",
        # Both regions: TriAevum turns the USA game's code into the European one.
        CODE_SHA256="16a6b0aa4c4784680220a6f780f7f8a73cfb205557aa9f9f0e705179e0613220",
        WANTED="American or European Ocarina of Time 3D", DUMP="American or European Ocarina of Time 3D dump",
        FOLDERS=_COMMON + ("data/mods/topscreen",), OPTIONAL_FOLDERS=("data/interior-sun", "data/mods/ui-textures", "data/mods/romfs"),
        KEEP=("data/config/game_language.json", "data/config/topscreen_ui.json"),
        EXTRA=" TriAevumForge can also add two optional packs (HD menus, a new Link model); if you let it, they are sent too.",
        TAG="v0.8.0-beta.2", PACKAGE=("TriAevum-v0.8.0-beta.2-Windows-x64.zip", 545377549,
                 "2ea1761b4c00a597bd55bf87a836f831a929d99c940264647d52611b9bab1ddf")),
}
GAME = GAMES[NAME]
RELEASE_PAGE = _RELEASES + "tag/" + GAME["TAG"]
DOWNLOADS = _RELEASES + "download/" + GAME["TAG"] + "/"
