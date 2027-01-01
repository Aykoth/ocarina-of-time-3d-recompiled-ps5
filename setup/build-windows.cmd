@echo off
rem usage: build-windows.cmd PYTHON.exe [majora or ocarina]   (with PyInstaller and PyQt6)  Tests, builds dist\ and checks the program. All files stay here.
cd /d "%~dp0"
mkdir tmp 2>nul
if not "%~2"=="" set PS5_SETUP_GAME=%~2
set TEMP=%~dp0tmp
set TMP=%~dp0tmp
set PYINSTALLER_CONFIG_DIR=%~dp0tmp\pyi
set PYTHONDONTWRITEBYTECODE=1
"%~1" tests\test_setup.py > test.log 2>&1 || (echo FAILED tests & type test.log & goto end)
echo TESTS_OK
"%~1" -m PyInstaller --noconfirm --distpath dist --workpath work windows.spec > build.log 2>&1 || (echo FAILED build & goto end)
echo BUILT
for %%f in (dist\*.exe) do (start "" /wait "%%f" --selfcheck "%~dp0." & certutil -hashfile "%%f" SHA256 & echo %%~zf)
type selfcheck.txt
:end
echo.
echo FINISHED
