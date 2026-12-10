#!/bin/sh
# Regenerates src/generated/NyxFaustSynth.h. FAUST_LIB_PATH overrides the installed standard libraries.
set -eu
cd "$(dirname "$0")/.."
faust --version | head -1 | grep -q '2.88.0' || { echo "Faust 2.88.0 is required" >&2; exit 1; }
faust ${FAUST_LIB_PATH:+-I "$FAUST_LIB_PATH"} -lang cpp -cn NyxFaustSynth src/instruments/NyxSynth.dsp -o src/generated/NyxFaustSynth.h
# Compiler-emitted trailing whitespace, for clean diffs
sed -i.bak -e 's/[[:space:]]*$//' src/generated/NyxFaustSynth.h && rm src/generated/NyxFaustSynth.h.bak
