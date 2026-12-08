@echo off
title Poly Police - Vita install
cd /d "%~dp0"

if not exist "install_vita.py" (
  echo.
  echo   [FAIL] install_vita.py is not in this folder:
  echo          %~dp0
  echo          Put INSTALL_VITA.bat and install_vita.py in the same folder.
  echo.
  pause
  exit /b 1
)

rem Find a real Python 3: the "py" launcher first, then "python".
rem (Windows has a fake "python" that only opens the Microsoft Store.)
set "PY="
py -3 -c "import sys" >nul 2>nul && set "PY=py -3"
if not defined PY python -c "import sys; sys.exit(0 if sys.version_info[0] == 3 else 1)" >nul 2>nul && set "PY=python"
if not defined PY (
  echo.
  echo   [FAIL] Python 3 is not installed.
  echo          Get it from python.org. During setup, tick "Add Python to PATH".
  echo          Then double-click INSTALL_VITA.bat again.
  echo.
  pause
  exit /b 1
)

%PY% install_vita.py --no-pause %*
echo.
pause
