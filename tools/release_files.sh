#!/bin/bash
# SPDX-License-Identifier: MPL-2.0
# On GitHub's Ubuntu runner: what the build needs, the build, and everything a release has, in rel/. The release (built and
# signed by The Firmware Hub's shared builder, .github/workflows/release.yml) and every push's tests run this same file.
#   tools/release_files.sh [VERSION]          (none: a development build)
set -euo pipefail
cd "$(dirname "$0")/.."
sudo apt-get update -qq
sudo apt-get install -y -qq clang lld wasi-libc libclang-rt-18-dev-wasm32 libfribidi0
python3 -c "from PIL import features; assert features.check('raqm'), 'Pillow without raqm: the fonts would differ'"
tc=$(tools/setup_open_tc.sh)                      # the compiler, pinned by its SHA-256 in tools/pi32v2.lock
export "$tc"
echo "$tc" >> "$GITHUB_ENV"                       # (for the tests, a step of their own)
(cd tests && npm install --no-save --ignore-scripts --no-audit --no-fund --silent playwright-core@1.63.0)
echo "CHROME=$(command -v google-chrome || command -v chromium)" >> "$GITHUB_ENV"

rm -rf site rel
if [ $# -gt 0 ]; then
    V="$1"; ./build.sh --release "$V"
    echo "AE_VERSION=$V" >> "$GITHUB_ENV"
else
    V=$(sed -n 's/^#define APP_VERSION "\(.*\)"/\1/p' app/app.h); ./build.sh
fi
for f in "site/AE FM1 Emulator.html" "site/AE FM1 Guide.html" "site/AE FM1 Installer.html" site/AE-FM1.mcpb site/ae-fm1.fwsc app/build/emu/app.wasm; do
    [ -s "$f" ] || { cat build/web.log; echo "not built: $f"; exit 1; }
done
python3 tools/make_site.py "$V"                   # (that the web page can be made of them)

L="rel/AE-FM1-$V/licences"
mkdir -p "$L"
cp site/* "rel/AE-FM1-$V/"
cp LICENSE "$L/LICENSE-ae-fm1.txt"
cp base/LICENSE "$L/LICENSE-fm1-base.txt"
cp base/NOTICE "$L/NOTICE-fm1-base.txt"
cp base/bsp/LICENSE "$L/LICENSE-felucca-bsp.txt"
cp base/LICENSES/Apache-2.0.txt "$L/Apache-2.0-AC79-SDK-files.txt"
{ echo "source: ${GITHUB_REPOSITORY:-} $(git rev-parse HEAD)"; tools/compiler_version.sh; } > "$L/built-with.txt"
(cd rel && zip -q -r "AE-FM1-$V.zip" "AE-FM1-$V" && rm -r "AE-FM1-$V")
cp "site/AE FM1 Installer.html" "rel/AE-FM1-$V-Installer.html"
cp site/AE-FM1.mcpb app/build/firmware.json rel/
cp site/ae-fm1.fwsc "rel/ae-fm1-$V.fwsc"
ls -l rel
