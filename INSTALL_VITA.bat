@echo off
cd /d "%~dp0"
where python >nul 2>nul || (echo Python 3 is not installed. Get it from python.org and tick "Add Python to PATH" during setup. & pause & exit /b 1)
python install_vita.py %*
