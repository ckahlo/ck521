#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
#
# Fetches fiat-crypto v0.1.6 with the submodules needed without Bedrock2 and
# builds its Coq library up to the command-line pipeline (src/CLI.vo).
# Run toolchain.sh first. About 13 minutes on eight cores; up to 5 GB of memory.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; W="${CK521_COQ_WORK:-$HERE/work}"; P="$W/prefix"; L="$W/fiat-build.log"
export PATH="$P/bin:$PATH" OCAMLPATH="$P/lib/ocaml/site-lib:$P/lib"
J=${J:-$(nproc 2>/dev/null || echo 2)}
stage() { echo "=== $(date +%H:%M:%S) $*" | tee -a "$L"; }
ulimit -s unlimited 2>/dev/null || true
cd "$W"
if [ ! -d fiat-crypto/.git ]; then
  stage "clone fiat-crypto v0.1.6"
  git clone -q --depth 1 --branch v0.1.6 https://github.com/mit-plv/fiat-crypto.git fiat-crypto >> "$L" 2>&1 || exit 1
fi
cd fiat-crypto
git rev-parse HEAD | tee -a "$L"
if [ ! -f rupicola/bedrock2/deps/coqutil/Makefile ]; then
  stage "submodules"
  ( git submodule update --init --depth 1 coqprime rewriter etc/coq-scripts rupicola &&
    cd rupicola && git submodule update --init --depth 1 bedrock2 &&
    cd bedrock2 && git submodule update --init --depth 1 deps/coqutil ) >> "$L" 2>&1 || { echo "FAILED submodules" | tee -a "$L"; exit 1; }
fi
git submodule status --recursive 2>/dev/null | grep -v '^-' | tee -a "$L"
for target in deps src/PushButtonSynthesis/WordByWordMontgomery.vo src/CLI.vo; do
  stage "make $target -j$J"
  make SKIP_BEDROCK2=1 -j"$J" "$target" >> "$L" 2>&1 || { echo "FAILED $target" | tee -a "$L"; tail -40 "$L"; exit 1; }
done
stage "FIAT LIBRARY DONE"
