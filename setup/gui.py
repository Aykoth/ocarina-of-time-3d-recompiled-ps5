"""The window of the PS5 Setup."""
import sys, urllib.request
from pathlib import Path
from PyQt6.QtCore import QThread, QUrl, pyqtSignal
from PyQt6.QtGui import QDesktopServices, QIcon
from PyQt6.QtWidgets import (QApplication, QComboBox, QFileDialog, QHBoxLayout, QLabel, QLineEdit, QPlainTextEdit,
                             QProgressBar, QPushButton, QVBoxLayout, QWidget)
import core, download
from game import GAME

STYLE = """
QWidget { background: #171226; color: #ece8f5; font-size: 14px; }
QLineEdit, QComboBox, QPlainTextEdit { background: #110d1d; border: 1px solid #443a5e; border-radius: 6px; padding: 8px; }
QPushButton { background: #2a2142; border: 1px solid #54477a; border-radius: 6px; padding: 9px 14px; }
QPushButton:hover { border-color: #b59af0; }
QPushButton:disabled { color: #7d7592; }
QPushButton#send { background: #5b3fa0; font-weight: bold; }
QProgressBar { border: 1px solid #443a5e; border-radius: 5px; text-align: center; }
QProgressBar::chunk { background: #7a57c9; }
"""


class Work(QThread):
    say = pyqtSignal(str); progress = pyqtSignal(int); ended = pyqtSignal(str)

    def __init__(self, action):
        super().__init__(); self.action = action; self.stopping = False

    def run(self):
        def progress(done, total): self.progress.emit(int(1000 * done / total) if total else 0)
        try:
            self.action(self.say.emit, progress, lambda: self.stopping); self.ended.emit("")
        except core.Problem as problem:
            self.ended.emit(str(problem))
        except Exception as error:
            self.ended.emit(f"Unexpected problem: {type(error).__name__}: {error}")


class Setup(QWidget):
    def __init__(self):
        super().__init__()
        self.setWindowTitle(GAME["NAME"] + " PS5 Setup"); self.resize(720, 720); self.setStyleSheet(STYLE)
        self.work = None
        box = QVBoxLayout(self); box.setSpacing(10); box.setContentsMargins(20, 20, 20, 20)
        def text(t):
            label = QLabel(t); label.setWordWrap(True); box.addWidget(label)
        text(f"<b style='font-size:20px'>{GAME['NAME']} PS5 Setup</b><br>Sends your own game files to your PS5. "
             "No game files are included.")
        text("<b>1. Get the official TriAevum</b><br>Downloaded from TriAevum's own release page, with the parts other "
             "authors allowed it to include. Extract it, run TriAevumForge, choose your own " + GAME["DUMP"] +
             " and let it prepare the game." + GAME["EXTRA"])
        row = QHBoxLayout(); box.addLayout(row)
        self.get = QPushButton(f"Download TriAevum for Windows ({GAME['PACKAGE'][1] // 1000000} MB)"); self.get.clicked.connect(self.download)
        page = QPushButton("Open its release page"); page.clicked.connect(lambda: QDesktopServices.openUrl(QUrl(core.RELEASE_PAGE)))
        row.addWidget(self.get, 2); row.addWidget(page, 1)
        text("<b>2. Choose the prepared folder</b><br>The folder that holds TriAevumForge. It is only read.")
        row = QHBoxLayout(); box.addLayout(row)
        self.folder = QLineEdit(); browse = QPushButton("Browse..."); browse.clicked.connect(self.browse)
        row.addWidget(self.folder, 1); row.addWidget(browse)
        text("<b>3. Your PS5</b><br>Install the app first, start an FTP server on the PS5 and close the game. "
             "Your saves and settings are kept.")
        row = QHBoxLayout(); box.addLayout(row)
        self.host = QLineEdit(); self.host.setPlaceholderText("PS5 address, for example 192.0.2.10")
        self.port = QLineEdit("2121"); self.port.setMaximumWidth(90)
        self.drive = QComboBox()
        for label, value in (("Internal storage", "/data"), ("M.2 drive", "/mnt/ext1"), ("Extended storage", "/mnt/ext0"), ("USB drive", "/mnt/usb0")):
            self.drive.addItem(label, value)
        row.addWidget(self.host, 1); row.addWidget(self.port); row.addWidget(self.drive)
        self.go = QPushButton("Send to the PS5"); self.go.setObjectName("send"); self.go.clicked.connect(self.send); box.addWidget(self.go)
        self.bar = QProgressBar(); self.bar.setRange(0, 1000); box.addWidget(self.bar)
        self.log = QPlainTextEdit(); self.log.setReadOnly(True); box.addWidget(self.log, 1)

    def browse(self):
        folder = QFileDialog.getExistingDirectory(self, f"The prepared {GAME['TITLE']} folder")
        if folder: self.folder.setText(folder)

    def start(self, action, done):
        if self.work: return
        self.get.setEnabled(False); self.go.setEnabled(False); self.bar.setValue(0)
        self.work = Work(action)
        self.work.say.connect(self.log.appendPlainText); self.work.progress.connect(self.bar.setValue)
        def ended(problem):
            self.work.wait(); self.work = None; self.get.setEnabled(True); self.go.setEnabled(True)
            self.log.appendPlainText(problem or done)
        self.work.ended.connect(ended); self.work.start()

    def download(self):
        folder = QFileDialog.getExistingDirectory(self, "Where to save the download")
        if not folder: return
        self.log.appendPlainText("Downloading the official TriAevum package...")
        self.start(lambda say, progress, stop: say("Saved: " + str(download.fetch("windows", folder, progress, stop))),
                   "Checked. Extract it and run TriAevumForge.")

    def send(self):
        folder, host, port, drive = self.folder.text().strip(), self.host.text().strip(), self.port.text().strip(), self.drive.currentData()
        if not folder or not host or not port.isdigit():
            self.log.appendPlainText("Choose the folder and enter your PS5's address first."); return
        self.start(lambda say, progress, stop: core.send(folder, host, int(port), drive, say, progress, stop), "Done.")

    def closeEvent(self, event):
        if self.work: self.work.stopping = True; self.work.wait(15000)
        event.accept()


def resource(name):
    return str(Path(getattr(sys, "_MEIPASS", Path(__file__).resolve().parent)) / name)


def selfcheck(window, folder):
    """Used by the build: proves that the packaged program opens, draws its window and can reach the release page."""
    lines = [f"title {window.windowTitle()}"]
    window.grab().save(str(Path(folder) / "window.png"))
    request = urllib.request.Request(download.BASE + download.PACKAGES["windows"][0], headers={"User-Agent": "ps5-setup"}, method="HEAD")
    with urllib.request.urlopen(request, timeout=60) as r: lines.append(f"package {r.status} {r.headers['Content-Length']}")
    (Path(folder) / "selfcheck.txt").write_text("\n".join(lines + ["OK"]))


if __name__ == "__main__":
    app = QApplication(sys.argv); app.setWindowIcon(QIcon(resource("icon.png"))); window = Setup(); window.show()
    if sys.argv[1:2] == ["--selfcheck"]: app.processEvents(); selfcheck(window, sys.argv[2]); sys.exit(0)
    sys.exit(app.exec())
