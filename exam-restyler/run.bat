@echo off
rem Exam Restyler launcher (Windows). Double-click to run.
rem Creates .venv if missing, installs/updates packages when pyproject.toml changes,
rem installs Playwright Chromium once, then starts the server and opens the browser.
setlocal EnableExtensions
cd /d "%~dp0"
title Exam Restyler

set "VPY=.venv\Scripts\python.exe"
if exist "%VPY%" goto deps

echo [1/4] Looking for Python 3.11 or newer ...
set "PYEXE="
py -3.13 -c "import sys" >nul 2>&1 && set "PYEXE=py -3.13"
if not defined PYEXE py -3.12 -c "import sys" >nul 2>&1 && set "PYEXE=py -3.12"
if not defined PYEXE py -3.11 -c "import sys" >nul 2>&1 && set "PYEXE=py -3.11"
if not defined PYEXE python -c "import sys; sys.exit(0 if sys.version_info >= (3, 11) else 1)" >nul 2>&1 && set "PYEXE=python"
if not defined PYEXE goto nopython
echo       using %PYEXE%
%PYEXE% -m venv .venv
if errorlevel 1 goto venvfail

:deps
echo [2/4] Checking Python packages ...
"%VPY%" -c "import hashlib, pathlib; pathlib.Path('.venv/deps.new').write_text(hashlib.sha256(pathlib.Path('pyproject.toml').read_bytes()).hexdigest())"
if errorlevel 1 goto venvfail
fc /b ".venv\deps.new" ".venv\deps.stamp" >nul 2>&1
if not errorlevel 1 goto chromium
echo       installing packages (the first run can take several minutes) ...
"%VPY%" -m pip install --disable-pip-version-check -q --upgrade pip
"%VPY%" -m pip install --disable-pip-version-check -e .
if errorlevel 1 goto pipfail
echo       optional: HEIC photo support ...
"%VPY%" -m pip install --disable-pip-version-check -q pillow-heif >nul 2>&1
copy /y ".venv\deps.new" ".venv\deps.stamp" >nul
del ".venv\chromium.stamp" >nul 2>&1

:chromium
if exist ".venv\chromium.stamp" goto start
echo [3/4] Installing Playwright Chromium (about 150 MB, once) ...
"%VPY%" -m playwright install chromium
if errorlevel 1 goto chromefail
echo ok> ".venv\chromium.stamp"

:start
echo [4/4] Starting Exam Restyler: http://127.0.0.1:8765
"%VPY%" -m app %*
if errorlevel 1 pause
exit /b 0

:nopython
echo.
echo [ERROR] Python 3.11 or newer was not found.
echo         Install it from https://www.python.org/downloads/windows/
echo         (tick "Add python.exe to PATH" in the installer), then run this file again.
pause
exit /b 1

:venvfail
echo.
echo [ERROR] Could not create or use the virtual environment in .venv
echo         Delete the .venv folder and run this file again.
pause
exit /b 1

:pipfail
echo.
echo [ERROR] Package installation failed. Check the internet connection and run again.
pause
exit /b 1

:chromefail
echo.
echo [WARN] Playwright Chromium could not be installed.
echo        You can use Microsoft Edge instead: in config.toml set  browser_channel = "msedge"
echo        Starting anyway ...
goto start
