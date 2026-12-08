#!/bin/sh
# Poly Police one-click PS3 install (Mac/Linux). Needs Python 3 and install_vita.py beside it.
cd "$(dirname "$0")" || exit 1
command -v python3 >/dev/null 2>&1 || { echo "Python 3 is not installed. Get it from python.org."; exit 1; }
exec python3 install_ps3.py "$@"
