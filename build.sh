#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# AE FM1, all of it, into site/: the firmware package, the installer, the emulator, the guide and the assistant.
#   ./build.sh                       a development build (app.h's APP_VERSION)
#   ./build.sh --release 0.11-beta   a release: that version, and an identity of its own, higher each time
#   FM1B_OPEN_TC  pi32v2-llvm's bin/ (default ~/.pi32v2-llvm/current/bin)
#   emcc          Emscripten, for the emulator; else clang with a WASI C library (tools/wasi/emcc)
#   node and npm  for the guide's tables and the assistant
set -e
cd "$(dirname "$0")"
SDK=cpu/wl82/tools/uboot.boot
PKG=app/build/ae-fm1.fwsc
unset AE_VERSION
if [ "${1:-}" = --release ]; then
    AE_VERSION="${2:?usage: ./build.sh --release X.Y[.Z][-suffix]}"
    export AE_VERSION                   # (the pages show it)
    PKG="app/build/ae-fm1-$AE_VERSION.fwsc"
elif [ $# -gt 0 ]; then
    echo "usage: ./build.sh [--release X.Y[.Z][-suffix]]"; exit 1
fi
[ -f base/bsp/chip/fm1_cpu1.h ] || echo "build.sh: fetching fm1-base"
tools/get_base.sh
TC="${FM1B_OPEN_TC:-$HOME/.pi32v2-llvm/current/bin}"
[ -x "$TC/clang" ] || { echo "build.sh: no pi32v2-llvm in $TC (https://github.com/jvitkauskas/pi32v2-llvm/releases; tools/pi32v2.lock has the version)"; exit 1; }
export FM1B_OPEN_TC="$TC"
python3 -c "import PIL" 2>/dev/null || { echo "build.sh: Python needs Pillow: python3 -m pip install pillow"; exit 1; }
if [ ! -f "${AC79_SDK:-/none}/$SDK" ] && [ ! -f "base/.toolchain/ac79-sdk/$SDK" ]; then
    base/tools/setup_toolchain.sh --only ac79-sdk
fi
mkdir -p site build/guide docs/img
python3 base/tools/build.py app --host "$@" >build/host.log 2>&1 || { tail -20 build/host.log; exit 1; }
app/build/host/ae-fm1_host app/tests/guide.txt build/guide >build/guide.log || { cat build/guide.log; exit 1; }
cp build/guide/screen-*.png docs/img/
rm -f app/build/ae-fm1*.fwsc app/build/emu/app.wasm      # (a build that fails must not leave the last one to be taken for it)
python3 base/tools/build.py app "$@" >build/device.log 2>&1 || { tail -30 build/device.log; exit 1; }
if grep -q "64-bit multiplies inlined beside loads" build/device.log; then
    echo "build.sh: a 64-bit multiply beside memory loads (build/device.log): on this chip it can leave a register a bit off"; exit 1
fi
[ -f "$PKG" ] || { echo "build.sh: no $PKG"; exit 1; }
command -v emcc >/dev/null 2>&1 || PATH="$PWD/tools/wasi:$PATH"
python3 base/tools/build.py app --web "$@" >build/web.log 2>&1 || { tail -20 build/web.log; echo "build.sh: the emulator needs Emscripten, or clang with a WASI C library"; exit 1; }
cp "$PKG" site/ae-fm1.fwsc
python3 tools/make_installer.py "$PKG"
python3 tools/make_emulator.py
node tools/make_facts.mjs app/build/emu/app.wasm build/facts.json
python3 tools/make_guide.py
tools/make_mcpb.sh
