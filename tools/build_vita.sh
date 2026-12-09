#!/bin/sh
# Builds the Vita edition inside the vitasdk Docker image (used by CI):
#   docker run --rm -v "$PWD":/src -w /src vitasdk/vitasdk:latest sh tools/build_vita.sh
set -e
command -v apk >/dev/null 2>&1 && apk add --no-cache git make bash curl python3 >/dev/null 2>&1 || true
command -v apt-get >/dev/null 2>&1 && (apt-get update >/dev/null && apt-get install -y git make curl python3 >/dev/null) || true
export PATH="$VITASDK/bin:$PATH"
# vitaGL's runtime shader compiler and math helpers
vdpm vitashark || true
vdpm mathneon || true
vdpm SceShaccCgExt || true
vdpm taihen || true
vdpm zlib || true   # unpacking an update VPK sent from an iPhone (VitaDrop)
# vitaGL itself, built from source so we get the current version
if [ ! -f "$VITASDK/arm-vita-eabi/lib/libvitaGL.a" ] || [ "$VITAGL_FROM_SOURCE" = "1" ]; then
  rm -rf /tmp/vitaGL
  git clone --depth 1 https://github.com/Rinnegatamante/vitaGL.git /tmp/vitaGL
  # HAVE_SHADER_CACHE: compiled shaders are kept in ux0:data/shader_cache, so only the
  # very first start compiles them on the Vita
  # NO_SPLASHSCREEN: our own loading screen is the first thing you see
  make -C /tmp/vitaGL -j4 NO_DEBUG=1 HAVE_SHADER_CACHE=1 NO_SPLASHSCREEN=1
  make -C /tmp/vitaGL install
fi
python3 tools/make_vita_shaders.py
make -f Makefile.vita -j4
ls -l polypolice.vpk
