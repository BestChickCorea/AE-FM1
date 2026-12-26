#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Every test that runs without an FM-1, on what ./build.sh made. Exit 0: all passed.
#   CHROME             the browser for the pages' tests (default: Playwright's own)
#   PLAYWRIGHT_FROM    where playwright or playwright-core is installed, if not in tests/
set -e
cd "$(dirname "$0")/.."
mkdir -p build
tests/engine/run.sh >build/engine.log 2>&1 || { grep -E 'FAIL|error' build/engine.log; exit 1; }
echo "engine: $(grep -E 'checks, 0 failed' build/engine.log | tr '\n' ' ')"
python3 tests/libc_check.py
for t in basic backup touch midi comfort; do
    mkdir -p "build/$t"
    app/build/host/ae-fm1_host "app/tests/$t.txt" "build/$t" >"build/$t.log" 2>&1 || { grep '^FAIL' "build/$t.log"; exit 1; }
    echo "simulator, $t: $(grep -c '^  ok' "build/$t.log") checks passed"
done
one() {                                  # a test's last line, or all of it if it failed
    node "$@" >build/one.log 2>&1 || { cat build/one.log; exit 1; }
    echo "$1: $(tail -1 build/one.log)"
}
one tests/quirks.mjs
one tests/monkey.mjs app/build/emu/app.wasm 100
one tools/ae-fm1-mcp/test_mcp.mjs
if [ -n "$PLAYWRIGHT_FROM" ] || [ -d tests/node_modules/playwright-core ]; then
    one tests/emulator.mjs
    one tests/installer.mjs
    one tests/guide.mjs
elif [ -n "$CI" ]; then
    echo "no playwright-core: the pages were not tested"; exit 1
else
    echo "skipped: the pages in Chrome (cd tests && npm install --no-save playwright-core)"
fi
