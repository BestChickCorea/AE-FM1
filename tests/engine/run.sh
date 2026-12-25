#!/bin/sh
# SPDX-License-Identifier: MPL-2.0
# Build and run the engine tests on this computer. No FM-1 and no toolchain needed.   tests/engine/run.sh
set -e
cd "$(dirname "$0")/../.."
OUT="${OUT:-build/engine}"
mkdir -p "$OUT"
INC="-Iapp/dsp -Ithird_party/fm1-base"
# the FM-1's rules: no double anywhere, no fused multiply-add, every warning an error
for f in lossy_dsp lossy_board lossy_fx ae_gen; do
    ${CC:-cc} -std=c99 -O2 -ffp-contract=off -Wall -Wextra -Werror -Wdouble-promotion -Wno-unused-function $INC \
        -c "app/dsp/$f.c" -o "$OUT/$f.o"
done
for t in test_engine test_gen render_wavs bench; do
    ${CC:-cc} -std=c99 -O2 -ffp-contract=off -Wall -Wextra -D_DEFAULT_SOURCE $INC -o "$OUT/$t" "tests/engine/$t.c" \
        "$OUT/lossy_dsp.o" "$OUT/lossy_board.o" "$OUT/lossy_fx.o" "$OUT/ae_gen.o" -lm
done
"$OUT/test_engine"
"$OUT/test_gen"
for n in 32 4; do
    ${CC:-cc} -std=c99 -O2 -ffp-contract=off -DLOSSY_STEP=${n}u $INC -o "$OUT/fine$n" tests/engine/fine.c app/dsp/lossy_dsp.c \
        app/dsp/lossy_board.c app/dsp/lossy_fx.c -lm
    "$OUT/fine$n" "$OUT/fine$n.raw"
done
"$OUT/fine32" "$OUT/fine32.raw" "$OUT/fine4.raw"
