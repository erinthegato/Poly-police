@echo off
title Poly Police - PS3 install
cd /d "%~dp0"

if not exist "install_ps3.py" goto missing
if not exist "install_vita.py" goto missing
goto python
:missing
echo.
echo   [FAIL] install_ps3.py and install_vita.py must both be in this folder:
echo          %~dp0
echo.
pause
exit /b 1

:python
set "PY="
py -3 -c "import sys" >nul 2>nul && set "PY=py -3"
if not defined PY python -c "import sys; sys.exit(0 if sys.version_info[0] == 3 else 1)" >nul 2>nul && set "PY=python"
if not defined PY (
  echo.
  echo   [FAIL] Python 3 is not installed.
  echo          Get it from python.org. During setup, tick "Add Python to PATH".
  echo.
  pause
  exit /b 1
)

%PY% install_ps3.py --no-pause %*
echo.
pause
