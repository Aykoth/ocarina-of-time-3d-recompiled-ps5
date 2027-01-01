# PyInstaller recipe of the Windows program: one file, no console.
import os, shutil, sys
sys.path.insert(0, os.getcwd())
import game
open("game.txt", "w").write(game.NAME)
if game.NAME == "ocarina": shutil.copy("icon-ocarina.png", "icon.png"); shutil.copy("icon-ocarina.ico", "icon.ico")
a = Analysis(["gui.py"], pathex=["."], datas=[("icon.png", "."), ("game.txt", ".")], hiddenimports=["core", "download", "game"], excludes=["tkinter"])
exe = EXE(PYZ(a.pure), a.scripts, a.binaries, a.datas, [], name=f"{game.GAME['APP']}-v{game.GAME['VERSION']}", icon="icon.ico", console=False, upx=False)
